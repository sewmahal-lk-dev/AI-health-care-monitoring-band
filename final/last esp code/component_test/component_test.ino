#include <WiFi.h>
#include <FirebaseESP32.h>
#include <Wire.h>
#include "MAX30105.h"
#include "heartRate.h"
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Pushsafer.h> // නව පුස්තකාලය

// --- Wi-Fi And Firebase Details
#define WIFI_SSID "Pathum"
#define WIFI_PASSWORD "Pathum12345"
#define FIREBASE_HOST "https://aihealthmonitor-fce51-default-rtdb.firebaseio.com/" 
#define FIREBASE_AUTH "3TgusH9iQDYV88GCejCpRJhK3bStRm2m8eMKAEaP"

// --- Pushsafer Details
#define PUSHSAFER_KEY "BL2cTe5hkme9Ty5hvL69" // ඔයාගේ Key එක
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
bool alertSent = false; // එකම alert එක දිගටම යෑම වැළැක්වීමට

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
    for(;;);
  }

  typeWriter("AI HEALTH MONITOR");
  delay(1000);

  display.clearDisplay();
  display.setCursor(0, 20);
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
  Serial.println("\nSystem Ready. Type 'a' to trigger fake alert.");
}

void loop() {
  long irValue = particleSensor.getIR();

  // --- 1. Fake Alert Trigger (Presentation එක සඳහා) ---
  if (Serial.available() > 0) {
    char cmd = Serial.read();
    if (cmd == 'a') {
      beatAvg = 115; // කෘතිමව BPM එක වැඩි කිරීම
      Serial.println("TEST ALERT TRIGGERED!");
    }
  }

  if (irValue < 15000 && beatAvg < 100) { // BPM එක 100ට අඩු නම් පමණක් Reset කරන්න
    beatAvg = 0;
    for (byte x = 0; x < RATE_SIZE; x++) rates[x] = 0;
  } else if (irValue >= 15000) {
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

  // --- 2. Notification Logic ---
  if (beatAvg > 100 && !alertSent) {
    struct PushSaferInput input;
    input.message = "Critical Heart Rate Detected: " + String(beatAvg) + " BPM!";
    input.title = "HEALTH ALERT!";
    input.sound = "36";
    input.vibration = "1";
    input.icon = "1";
    
    if (pushsafer.sendEvent(input)) {
      Serial.println("Notification Sent Successfully!");
      alertSent = true; // Alert එක යැවූ බව සටහන් කරගන්න
    }
  } 
  
  if (beatAvg < 90) { alertSent = false; } // BPM එක සාමාන්‍ය වුණාම Alert එක Reset කරන්න

  if (millis() - lastOLEDUpdate > 500) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(15, 0);
    display.setTextColor(WHITE);
    display.print("AI HEALTH MONITOR");
    display.drawFastHLine(0, 10, 128, WHITE);

    if (beatAvg > 100) { // Alert එකක් වෙලාවට OLED එකේ පෙන්වන්න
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

  if (millis() - lastFirebaseSend > 5000) {
    sensors.requestTemperatures();
    currentTemp = sensors.getTempCByIndex(0);
    
    if (Firebase.ready()) {
      Firebase.setInt(firebaseData, "/HealthData/BPM", beatAvg);
      Firebase.setFloat(firebaseData, "/HealthData/Temp", currentTemp);
    }
    lastFirebaseSend = millis();
  }
}