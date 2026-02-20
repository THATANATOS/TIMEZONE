#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include <WiFi.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <time.h>

#define TFT_CS    5
#define TFT_RST   4
#define TFT_DC    2
#define BUTTON_PIN 15  // Button to enable Bluetooth

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

// BLE UUIDs
#define SERVICE_UUID           "12345678-1234-1234-1234-123456789012"
#define NOTIFICATION_CHAR_UUID "12345678-1234-1234-1234-123456789013"
#define CONTROL_CHAR_UUID      "12345678-1234-1234-1234-123456789014"

// BLE Variables
BLEServer* pServer = NULL;
BLECharacteristic* pNotificationChar = NULL;
bool bluetoothEnabled = false;
bool deviceConnected = false;
bool oldDeviceConnected = false;

// Notification buffer
struct Notification {
  char app[12];
  char message[40];
};

Notification currentNotif = {"", ""};
bool hasNewNotification = false;
unsigned long notificationDisplayTime = 0;
const unsigned long NOTIFICATION_DURATION = 4000;

// WiFi credentials
const char* ssid = "";
const char* password = "";

// Philippines timezone
const char* ntpServer = "pool.ntp.org";
const long gmtOffset_sec = 8 * 3600;  // GMT+8
const int daylightOffset_sec = 0;

// Color palette
#define BG_COLOR     0x0020      // Dark blue/black
#define TIME_COLOR   0x07FF      // Cyan
#define DATE_COLOR   0xFFE0      // Yellow
#define DAY_COLOR    0xF81F      // Magenta
#define AMPM_COLOR   0x07E0      // Green
#define LABEL_COLOR  0x7BEF      // Light gray
#define NOTIF_COLOR  0xFFE0      // Yellow for notifications
#define MESSENGER_COLOR  0x07FF  // Cyan for Messenger
#define MAPS_COLOR      0x07E0   // Green for Maps
#define MUSIC_COLOR     0xF81F   // Magenta for Music

// Store strings in flash memory (PROGMEM) to save RAM
const char day0[] PROGMEM = "SUNDAY";
const char day1[] PROGMEM = "MONDAY";
const char day2[] PROGMEM = "TUESDAY";
const char day3[] PROGMEM = "WEDNESDAY";
const char day4[] PROGMEM = "THURSDAY";
const char day5[] PROGMEM = "FRIDAY";
const char day6[] PROGMEM = "SATURDAY";

const char* const days[] PROGMEM = {day0, day1, day2, day3, day4, day5, day6};

const char mon0[] PROGMEM = "JANUARY";
const char mon1[] PROGMEM = "FEBRUARY";
const char mon2[] PROGMEM = "MARCH";
const char mon3[] PROGMEM = "APRIL";
const char mon4[] PROGMEM = "MAY";
const char mon5[] PROGMEM = "JUNE";
const char mon6[] PROGMEM = "JULY";
const char mon7[] PROGMEM = "AUGUST";
const char mon8[] PROGMEM = "SEPTEMBER";
const char mon9[] PROGMEM = "OCTOBER";
const char mon10[] PROGMEM = "NOVEMBER";
const char mon11[] PROGMEM = "DECEMBER";

const char* const months[] PROGMEM = {mon0, mon1, mon2, mon3, mon4, mon5, mon6, mon7, mon8, mon9, mon10, mon11};

// Previous time values
int lastHour = -1;
int lastMinute = -1;
int lastSecond = -1;
int lastDay = -1;

// ===== BLE CALLBACK CLASSES =====
class MyServerCallbacks: public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) {
    deviceConnected = true;
  };

  void onDisconnect(BLEServer* pServer) {
    deviceConnected = false;
  }
};

class NotificationCallbacks: public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *pCharacteristic) {
    uint8_t* data = pCharacteristic->getData();
    size_t length = pCharacteristic->getLength();
    
    if (length > 0 && length < 80) {
      char buffer[80];
      memcpy(buffer, data, length);
      buffer[length] = '\0';
      
      String dataStr(buffer);
      int colonPos = dataStr.indexOf(':');
      
      if (colonPos > 0) {
        String app = dataStr.substring(0, colonPos);
        String msg = dataStr.substring(colonPos + 1);
        
        app.toCharArray(currentNotif.app, 15);
        msg.toCharArray(currentNotif.message, 40);
        hasNewNotification = true;
        notificationDisplayTime = millis();
      }
    }
  }
};

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  
  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);
  tft.fillScreen(BG_COLOR);
  
  showLoadingScreen();
  
  WiFi.begin(ssid, password);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    attempts++;
  }
  
  if(WiFi.status() == WL_CONNECTED) {
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
    delay(2000);
    tft.fillScreen(BG_COLOR);
    drawStaticElements();
  } else {
    tft.fillScreen(ST77XX_RED);
    tft.setCursor(20, 60);
    tft.setTextColor(ST77XX_WHITE);
    tft.setTextSize(1);
    tft.println("WiFi Failed!");
    while(1);
  }
}

void loop() {
  if (digitalRead(BUTTON_PIN) == LOW) {
    delay(50);
    if (digitalRead(BUTTON_PIN) == LOW) {
      bluetoothEnabled = !bluetoothEnabled;
      
      if (bluetoothEnabled) {
        initBluetooth();
        showBluetoothStatus(true);
      } else {
        BLEDevice::deinit(true);
        bluetoothEnabled = false;
        tft.fillScreen(BG_COLOR);
        drawStaticElements();
      }
      
      while (digitalRead(BUTTON_PIN) == LOW) delay(10);
      delay(500);
    }
  }
  
  if (bluetoothEnabled) {
    if (!deviceConnected && oldDeviceConnected) {
      delay(500);
      pServer->startAdvertising();
      oldDeviceConnected = deviceConnected;
    }
    if (deviceConnected && !oldDeviceConnected) {
      oldDeviceConnected = deviceConnected;
    }
  }
  
  struct tm timeinfo;
  if(!getLocalTime(&timeinfo)){
    delay(1000);
    return;
  }
  
  int hour = timeinfo.tm_hour;
  int minute = timeinfo.tm_min;
  int second = timeinfo.tm_sec;
  
  int hour12 = hour % 12;
  if (hour12 == 0) hour12 = 12;
  bool isPM = hour >= 12;
  
  if (hour12 != lastHour || minute != lastMinute || second != lastSecond) {
    displayTime(hour12, minute, second, isPM);
    lastHour = hour12;
    lastMinute = minute;
    lastSecond = second;
  }
  
  if (timeinfo.tm_mday != lastDay) {
    displayDate(timeinfo);
    lastDay = timeinfo.tm_mday;
  }
  
  if (hasNewNotification) {
    if (millis() - notificationDisplayTime < NOTIFICATION_DURATION) {
      displayNotification(currentNotif);
    } else {
      hasNewNotification = false;
      displayTime(hour12, minute, second, isPM);
      displayDate(timeinfo);
    }
  }
  
  delay(100);
}

void showLoadingScreen() {
  tft.fillScreen(BG_COLOR);
  tft.setTextColor(TIME_COLOR);
  tft.setTextSize(3);
  tft.setCursor(45, 35);
  tft.print("CLOCK");
  
  tft.setTextColor(LABEL_COLOR);
  tft.setTextSize(2);
  for (int i = 0; i < 3; i++) {
    tft.fillRect(0, 65, 160, 15, BG_COLOR);
    tft.setCursor(50, 65);
    for (int j = 0; j <= i; j++) tft.print(".");
    delay(400);
  }
  
  tft.fillRect(0, 85, 160, 40, BG_COLOR);
  tft.setTextSize(1);
  tft.setTextColor(LABEL_COLOR);
  tft.setCursor(45, 95);
  tft.print("Connecting");
}

void initBluetooth() {
  BLEDevice::init("CHRONOS");
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new MyServerCallbacks());
  
  BLEService *pService = pServer->createService(SERVICE_UUID);
  
  pNotificationChar = pService->createCharacteristic(
    NOTIFICATION_CHAR_UUID,
    BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_WRITE
  );
  pNotificationChar->addDescriptor(new BLE2902());
  pNotificationChar->setCallbacks(new NotificationCallbacks());
  
  pService->start();
  
  BLEAdvertising *pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);
  pAdvertising->setMinPreferred(0x06);
  pAdvertising->setMaxPreferred(0x12);
  BLEDevice::startAdvertising();
}

void showBluetoothStatus(bool enabled) {
  tft.fillScreen(BG_COLOR);
  tft.setTextSize(2);
  tft.setTextColor(TIME_COLOR);
  tft.setCursor(30, 40);
  tft.print("BLUETOOTH");
  
  tft.setTextSize(2);
  tft.setTextColor(enabled ? MAPS_COLOR : 0x7800);
  tft.setCursor(35, 65);
  tft.print(enabled ? "ON" : "OFF");
  
  if (enabled) {
    tft.setTextSize(1);
    tft.setTextColor(LABEL_COLOR);
    tft.setCursor(20, 95);
    tft.print("Connect CHRONOS");
  }
}

void displayNotification(Notification notif) {
  tft.fillRect(0, 82, 160, 46, BG_COLOR);
  
  uint16_t appColor = LABEL_COLOR;
  if (strcmp(notif.app, "Messenger") == 0) appColor = MESSENGER_COLOR;
  else if (strcmp(notif.app, "Maps") == 0) appColor = MAPS_COLOR;
  else if (strcmp(notif.app, "Music") == 0) appColor = MUSIC_COLOR;
  
  tft.fillRect(0, 80, 160, 10, appColor);
  tft.setTextSize(1);
  tft.setTextColor(BG_COLOR);
  tft.setCursor(5, 82);
  tft.print(notif.app);
  
  tft.setTextSize(1);
  tft.setTextColor(NOTIF_COLOR);
  String msg(notif.message);
  int lineY = 98;
  int idx = 0;
  
  while (idx < msg.length() && lineY < 125) {
    int end = min(idx + 18, (int)msg.length());
    tft.setCursor(5, lineY);
    tft.print(msg.substring(idx, end));
    idx = end;
    lineY += 8;
  }
}

void drawStaticElements() {
  tft.fillScreen(BG_COLOR);
  if (bluetoothEnabled && deviceConnected) {
    tft.fillCircle(155, 5, 3, MAPS_COLOR);
  } else if (bluetoothEnabled) {
    tft.fillCircle(155, 5, 3, LABEL_COLOR);
  }
}

void displayTime(int hour, int minute, int second, bool isPM) {
  tft.fillRect(0, 20, 160, 35, BG_COLOR);
  char timeStr[15];
  sprintf(timeStr, "%02d:%02d:%02d %s", hour, minute, second, isPM ? "PM" : "AM");
  
  tft.setTextSize(2);
  tft.setTextColor(TIME_COLOR);
  
  int16_t x1, y1;
  uint16_t w, h;
  tft.getTextBounds(timeStr, 0, 0, &x1, &y1, &w, &h);
  int timeX = (160 - w) / 2;
  
  tft.setCursor(timeX, 25);
  tft.print(timeStr);
}

void displayDate(struct tm timeinfo) {
  tft.fillRect(0, 55, 160, 60, BG_COLOR);
  
  char dayBuf[12], monthBuf[10];
  strcpy_P(dayBuf, (char*)pgm_read_word(&(days[timeinfo.tm_wday])));
  strcpy_P(monthBuf, (char*)pgm_read_word(&(months[timeinfo.tm_mon])));
  
  tft.setTextSize(1);
  tft.setTextColor(DAY_COLOR);
  int dayWidth = strlen(dayBuf) * 6;
  int dayX = (160 - dayWidth) / 2;
  tft.setCursor(dayX, 60);
  tft.println(dayBuf);
  
  char dateStr[24];
  sprintf(dateStr, "%s %02d, %d", monthBuf, timeinfo.tm_mday, timeinfo.tm_year + 1900);
  
  tft.setTextSize(1);
  tft.setTextColor(DATE_COLOR);
  int dateWidth = strlen(dateStr) * 6;
  int dateX = (160 - dateWidth) / 2;
  tft.setCursor(dateX, 75);
  tft.print(dateStr);
}