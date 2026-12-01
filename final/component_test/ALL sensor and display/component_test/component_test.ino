#include <WiFi.h>
#include <FirebaseESP32.h>
#include <Wire.h>
#include "MAX30105.h"
#include "heartRate.h"
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Pushsafer.h> 

// ---- Wi-Fi And Firebase Details ----
#define WIFI_SSID "Pathum"
#define WIFI_PASSWORD "Pathum12345"
#define FIREBASE_HOST "https://aihealthmonitor-fce51-default-rtdb.firebaseio.com/" 
#define FIREBASE_AUTH "3TgusH9iQDYV88GCejCpRJhK3bStRm2m8eMKAEaP"

// --- Pushsafer Details ---
#define PUSHSAFER_KEY "TQg0SLgteLeoDPIS0saZ" 
WiFiClient client;
Pushsafer pushsafer(PUSHSAFER_KEY, client);

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

MAX30105 particleSensor;
OneWire oneWire(4); 
DallasTemperature sensors(&oneWire);

FirebaseData firebaseData;
FirebaseConfig config;
FirebaseAuth auth;

const byte RATE_SIZE = 4;
byte rates[RATE_SIZE];
byte rateSpot = 0;
long lastBeat = 0;
int beatAvg = 0;
float currentTemp = 0;
long lastFirebaseSend = 0;
long lastOLEDUpdate = 0;
bool alertSent = false; 

// Test Mode 
bool testMode = false;

void typeWriter(const char* text) {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(15, 25);
  for (int i = 0; i < strlen(text); i++) {
    display.print(text[i]);
    display.display();
    delay(100); 
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(8, 9); 

  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("SSD1306 allocation failed"));
    for(;;);
  }

 //rotate display
  display.setRotation(2); 
  // -----------------------------------------------------------

  typeWriter("AI HEALTH MONITOR");
  delay(1000);

  display.clearDisplay();
  display.setCursor(0, 20);
  display.setTextSize(1);
  display.print("WiFi Connecting...");
  display.display();

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  config.host = FIREBASE_HOST;
  config.signer.tokens.legacy_token = FIREBASE_AUTH;
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);

  if (particleSensor.begin(Wire, I2C_SPEED_FAST)) {
    particleSensor.setup(0x0B, 1, 2, 400, 411, 4096); 
  }
  sensors.begin();
  Serial.println("\nSystem Ready.");
}

void loop() {
  long irValue = particleSensor.getIR();

  // --- Serial Command Logic ---
  if (Serial.available() > 0) {
    char cmd = Serial.read();
    if (cmd == 'a') {
      testMode = true;
      beatAvg = 115; 
      Serial.println("TEST BPM TRIGGERED (115)!");
    }
    else if (cmd == 'b') {
      testMode = true;
      currentTemp = 39.5; 
      Serial.println("TEST TEMP TRIGGERED (39.5C)!");
    }
    else if (cmd == 'r') {
      testMode = false;
      Serial.println("TEST MODE OFF - SENSORS ACTIVE");
    }
  }

  if (!testMode) {
    if (irValue < 15000) {
      beatAvg = 0;
      for (byte x = 0; x < RATE_SIZE; x++) rates[x] = 0;
    } else {
      if (checkForBeat(irValue) == true) {
        long delta = millis() - lastBeat;
        lastBeat = millis();
        float bpm = 60 / (delta / 1000.0);
        if (bpm < 125 && bpm > 40) {
          rates[rateSpot++] = (byte)bpm;
          rateSpot %= RATE_SIZE;
          beatAvg = 0;
          for (byte x = 0 ; x < RATE_SIZE ; x++) beatAvg += rates[x];
          beatAvg /= RATE_SIZE;
        }
      }
    }
    
    if (millis() - lastFirebaseSend > 5000) {
       sensors.requestTemperatures();
       currentTemp = sensors.getTempCByIndex(0);
    }
  }

  // --- Pushsafer Notification ---
  if (beatAvg > 100 && !alertSent) {
    struct PushSaferInput input;
    input.message = "Critical Heart Rate Detected: " + String(beatAvg) + " BPM!";
    input.title = "HEALTH ALERT!";
    input.sound = "34";
    input.priority = "2";
    if (pushsafer.sendEvent(input)) {
      Serial.println("Notification Sent!");
      alertSent = true; 
    }
  } 
  if (beatAvg < 90) { alertSent = false; } 

  // --- OLED Display Update ---
  if (millis() - lastOLEDUpdate > 500) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(15, 0);
    display.print("AI HEALTH MONITOR");
    display.drawFastHLine(0, 10, 128, WHITE);

    if (beatAvg > 100 || currentTemp > 38) {
       display.setCursor(30, 12);
       display.print("!! WARNING !!");
    }

    display.setTextSize(2);
    display.setCursor(5, 25);
    display.print("BPM: ");
    if (beatAvg > 0) display.print(beatAvg); else display.print("--");

    display.setCursor(5, 48);
    display.print("TMP: ");
    display.print(currentTemp, 1);
    display.display();
    lastOLEDUpdate = millis();
  }

  // --- Firebase Update ---
  if (millis() - lastFirebaseSend > 5000) {
    if (Firebase.ready()) {
      Firebase.setInt(firebaseData, "/HealthData/BPM", beatAvg);
      Firebase.setFloat(firebaseData, "/HealthData/Temp", currentTemp);
    }
    lastFirebaseSend = millis();
  }
}