#include <WiFi.h>
#include <FirebaseESP32.h>
#include <Wire.h>
#include "MAX30105.h"
#include "heartRate.h"
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <WiFiClientSecure.h>

//  Wi-Fi And Firebase Details 
#define WIFI_SSID "Pathum"
#define WIFI_PASSWORD "Pathum12345"
#define FIREBASE_HOST "https://aihealthmonitor-fce51-default-rtdb.firebaseio.com/" 
#define FIREBASE_AUTH "3TgusH9iQDYV88GCejCpRJhK3bStRm2m8eMKAEaP"

// --- Alert Details ---
const char* botToken = "8500965715:AAE2Y_fr2aaZ_kb_1hyoID3vdkDvSY-EaV0";
const char* chatID = "7604220265"; 
String devid = "vB3CA68FAF9CB16F"; 

// --- Screen Details 
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// Heart Bitmap
const unsigned char heart_bmp [] PROGMEM = {
  0x00, 0x66, 0xff, 0xff, 0xff, 0x7e, 0x3c, 0x18
};

MAX30105 particleSensor;
OneWire oneWire(4); 
DallasTemperature sensors(&oneWire);

FirebaseData firebaseData;
FirebaseConfig config;
FirebaseAuth auth;

//bpm calculation+firebase time+oledupdate 
const byte RATE_SIZE = 4;
byte rates[RATE_SIZE];
byte rateSpot = 0;
long lastBeat = 0;
int beatAvg = 0;
float currentTemp = 0;
long lastFirebaseSend = 0;
long lastOLEDUpdate = 0;

//control alert+ testmode + heart image
bool bpmAlertSent = false; 
bool tempAlertSent = false;
bool testMode = false;
bool heartState = false;

// --- Telegram Function ---
void sendTelegramMessage(String message) {
  WiFiClientSecure client;
  client.setInsecure(); 
  if (client.connect("api.telegram.org", 443)) {
    message.replace(" ", "%20");
    String url = "/bot" + String(botToken) + "/sendMessage?chat_id=" + String(chatID) + "&text=" + message;
    client.print(String("GET ") + url + " HTTP/1.1\r\n" + "Host: api.telegram.org\r\n" + "Connection: close\r\n\r\n");
    client.stop();
  }
}

//  Email Alert Function (PushingBox) 
void sendEmailAlert(String type) {
  WiFiClient client;
  if (client.connect("api.pushingbox.com", 80)) {
    String url = "/pushingbox?devid=" + devid;
    
    client.print(String("GET ") + url + " HTTP/1.1\r\n" +
                 "Host: api.pushingbox.com\r\n" +
                 "User-Agent: Mozilla/5.0\r\n" + 
                 "Connection: close\r\n\r\n");
    
    delay(1000); // Server  process time
    client.stop();
    Serial.println("Email Triggered for: " + type);
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(8, 9); 

  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    for(;;);
  }
  display.setRotation(2);

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(15, 25);
  display.print("WiFi Connecting...");
  display.display();

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
 
  display.clearDisplay();
  display.setCursor(35, 30);
  display.print("Connected!");
  display.display();
  delay(1000);

  config.host = FIREBASE_HOST;
  config.signer.tokens.legacy_token = FIREBASE_AUTH;
  Firebase.begin(&config, &auth);
  
  if (particleSensor.begin(Wire, I2C_SPEED_FAST)) {
    particleSensor.setup(0x0B, 1, 2, 400, 411, 4096); 
  }
  sensors.begin();
  
  Serial.println("\n--- SYSTEM READY ---");
}

void loop() {
  long irValue = particleSensor.getIR();
  
//test mode
  if (Serial.available() > 0) {
    char cmd = Serial.read();
    if (cmd == 'a') {
      testMode = true;
      beatAvg = 105; 
      Serial.println("TESTING: HIGH BPM");
    }
    else if (cmd == 'b') {
      testMode = true;
      currentTemp = 39.5;
      Serial.println("TESTING: HIGH TEMP");
    }
    else if (cmd == 'r') {
      testMode = false;
      beatAvg = 0;
      currentTemp = 36.5;
      bpmAlertSent = false;
      tempAlertSent = false;
      Serial.println("SYSTEM RESET DONE");
    }
  }

  if (!testMode) {
    if (irValue > 15000) {
      if (checkForBeat(irValue) == true) {
        heartState = !heartState;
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
    } else { beatAvg = 0; }
    
    if (millis() - lastFirebaseSend > 5000) {
       sensors.requestTemperatures();
       currentTemp = sensors.getTempCByIndex(0);
    }
  }

  // --- Alerts Logic (BPM) ---
  if (beatAvg > 100 && !bpmAlertSent) {
    String msg = "🚨 High Heart Rate Detected! BPM: " + String(beatAvg);
    sendTelegramMessage(msg); 
    sendEmailAlert("BPM"); 
    bpmAlertSent = true; 
  } 

  // --- Alerts Logic (Temperature) ---
  if (currentTemp > 38.0 && !tempAlertSent) {
    String msg = "⚠️ High Body Temperature Detected! Temp: " + String(currentTemp, 1) + "C";
    sendTelegramMessage(msg);
    delay(2000); 
    sendEmailAlert("TEMP"); 
    tempAlertSent = true; 
  }

  // OLED Update
  if (millis() - lastOLEDUpdate > 400) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(15, 0);
    display.print("AI HEALTH MONITOR");
    display.drawFastHLine(0, 10, 128, WHITE);
    display.setTextSize(2);
    display.setCursor(5, 25);
    display.print("BPM: "); display.print(beatAvg > 0 ? String(beatAvg) : "--");

    if (beatAvg > 0) {
      if (heartState) {
        display.drawBitmap(105, 25, heart_bmp, 8, 8, WHITE); 
      } else {
        display.fillCircle(109, 29, 5, WHITE); 
      }
    }
    display.setCursor(5, 48);
    display.print("TMP: "); display.print(currentTemp, 1);
    display.display();
    lastOLEDUpdate = millis();
  }

  if (millis() - lastFirebaseSend > 5000) {
    if (Firebase.ready()) {
      Firebase.setInt(firebaseData, "/HealthData/BPM", beatAvg);
      Firebase.setFloat(firebaseData, "/HealthData/Temp", currentTemp);
    }
    lastFirebaseSend = millis();
  }
}