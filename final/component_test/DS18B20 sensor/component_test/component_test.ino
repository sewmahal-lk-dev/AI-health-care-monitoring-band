#include <Wire.h>
#include "MAX30105.h"
#include "heartRate.h"
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

MAX30105 particleSensor;
OneWire oneWire(4); 
DallasTemperature sensors(&oneWire);

const byte RATE_SIZE = 4;
byte rates[RATE_SIZE];
byte rateSpot = 0;
long lastBeat = 0;
float beatsPerMinute = 0;
int beatAvg = 0;
float currentTemp = 0;
long lastUpdate = 0;

// ලස්සන ලොකු හදවතක් (Heart Icon)
const unsigned char heart_bmp [] PROGMEM = {
  0x03, 0xc0, 0xf0, 0x06, 0x60, 0x18, 0x0c, 0x30, 0x08, 0x10, 0x08, 0x10, 0x08, 0x10, 0x04, 0x20,
  0x02, 0x40, 0x01, 0x80, 0x00, 0x00
};

// "AI HEALTH MONITOR" අකුරු එකින් එක ටයිප් වෙන animation එක
void typeWriter(const char* text) {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(10, 25);
  for (int i = 0; i < strlen(text); i++) {
    display.print(text[i]);
    display.display();
    delay(100); 
  }
  delay(1000);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(8, 9); 

  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    for(;;);
  }

  // ආරම්භයේදී animation එක පෙන්වීම
  typeWriter("AI HEALTH MONITOR");
  
  particleSensor.begin(Wire, I2C_SPEED_STANDARD);
  particleSensor.setup();
  particleSensor.setPulseAmplitudeRed(0x0A);
  sensors.begin();
}

void loop() {
  long irValue = particleSensor.getIR();

  if (checkForBeat(irValue) == true) {
    long delta = millis() - lastBeat;
    lastBeat = millis();
    beatsPerMinute = 60 / (delta / 1000.0);

    if (beatsPerMinute < 255 && beatsPerMinute > 20) {
      rates[rateSpot++] = (byte)beatsPerMinute;
      rateSpot %= RATE_SIZE;
      beatAvg = 0;
      for (byte x = 0 ; x < RATE_SIZE ; x++) beatAvg += rates[x];
      beatAvg /= RATE_SIZE;
    }
  }

  if (millis() - lastUpdate > 1000) {
    sensors.requestTemperatures();
    currentTemp = sensors.getTempCByIndex(0);
    lastUpdate = millis();
    updateOLED(irValue);
  }
}

void updateOLED(long irValue) {
  display.clearDisplay();
  
  // Header එක - "AI HEALTH MONITOR"
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(15, 0);
  display.print("AI HEALTH MONITOR");
  display.drawFastHLine(0, 10, 128, WHITE);

  // BPM කොටස - වම් පැත්තේ හදවත
  display.drawBitmap(5, 20, heart_bmp, 16, 11, WHITE);
  display.setTextSize(2);
  display.setCursor(30, 18);
  display.print("BPM:");
  if (irValue > 30000) display.print(beatAvg);
  else display.print("--");

  // Temperature කොටස - ඉරි ගසා වෙන් කිරීම
  display.drawFastHLine(0, 40, 128, WHITE);
  display.setTextSize(2);
  display.setCursor(10, 48);
  display.print("TEMP:");
  display.print(currentTemp, 1);
  display.setTextSize(1);
  display.print(" C");

  display.display();
}