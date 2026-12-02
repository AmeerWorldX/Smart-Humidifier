// Version 0.6 working fan pwm control & buzzer
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>

// --- OLED SCREEN SETUP ---
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET    -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// --- SENSOR & PIN SETUP ---
#define DHTPIN 0            // D0 (PA22) - DHT11 data line
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

const int potPin = A0;         // A0 (PA02) - B10K Potentiometer wiper
const int buttonPin = 4;       // D4 (PB10) - Tactile button (Active LOW to GND)
const int passiveBuzzer = 7;   // D7 (PA21) - Buzzer
const int fanPin = A4;         // A4 (PA05) - Fan PWM control

bool lastButtonState = HIGH;

// Paced & smoothed potentiometer variables
float smoothedPot = 0.0;
int lastPotValue = 0;
int lastTargetHumidity = -1;
unsigned long lastPotSample = 0;
const unsigned long potSampleInterval = 50; // Sample knob every 50 ms for smooth glide

// Knob settle-timer variables
unsigned long lastKnobMoveTime = 0;
const unsigned long knobSettleDelay = 1000; // Wait 1.0 s after turning stops before beeping
bool knobPendingChirp = false;

// Cached sensor readings
float currentHumidity = 0.0;
float currentTemperature = 0.0;

unsigned long lastSensorUpdate = 0;
const unsigned long sensorInterval = 1000; // Read DHT11 once per second

void setup() {
  Serial.begin(9600);
  dht.begin();

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("SSD1306 allocation failed"));
    while (1);
  }

  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(passiveBuzzer, OUTPUT);
  pinMode(fanPin, OUTPUT);

  // Initialize baseline smoothed knob reading so it doesn't chirp on boot
  int initialRead = analogRead(potPin);
  smoothedPot = initialRead;
  lastPotValue = initialRead;
  lastTargetHumidity = constrain(map(initialRead, 0, 1015, 30, 70), 30, 70);

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println(F("Smart Humidifier"));
  display.println(F("System Ready..."));
  display.display();
  delay(1500);
}

void loop() {
  unsigned long now = millis();
  bool forceDisplayUpdate = false;

  // 1. Instant Button Check (Active LOW)
  bool currentButtonState = digitalRead(buttonPin);
  if (currentButtonState == LOW && lastButtonState == HIGH) {
    tone(passiveBuzzer, 2000, 100);
    Serial.println(F("Button pressed!"));
  }
  lastButtonState = currentButtonState;

  // 2. Paced & Smoothed B10K Knob Check
  if (now - lastPotSample >= potSampleInterval) {
    lastPotSample = now;

    int rawPot = analogRead(potPin);
    smoothedPot = (0.25 * rawPot) + (0.75 * smoothedPot); // Smooths rapid jumps
    int potValue = (int)round(smoothedPot);
    // Faster B10K (Unused)
    //int targetHumidity = constrain(map(potValue, 0, 1015, 30, 70), 30, 70);
    int targetHumidity = constrain(map(potValue, 0, 1015, 15, 35) * 2, 30, 70);


    if (targetHumidity != lastTargetHumidity && abs(potValue - lastPotValue) >= 22) {
      lastTargetHumidity = targetHumidity;
      lastPotValue = potValue;
      lastKnobMoveTime = now;
      knobPendingChirp = true;
      forceDisplayUpdate = true;
    }
  }

  // 3. Fire ONE chirp once the knob has stayed still for 1 second
  if (knobPendingChirp && (now - lastKnobMoveTime >= knobSettleDelay)) {
    knobPendingChirp = false;
    tone(passiveBuzzer, 5000, 100);
    Serial.print(F("Humidity set to: "));
    Serial.println(lastTargetHumidity);
  }

  // 4. Periodic DHT11 Read
  if (now - lastSensorUpdate >= sensorInterval) {
    lastSensorUpdate = now;

    float h = dht.readHumidity();
    float t = dht.readTemperature();
    if (!isnan(h) && !isnan(t)) {
      currentHumidity = h;
      currentTemperature = t;
    }
    forceDisplayUpdate = true;
  }

  // 5. Update Fan PWM & OLED Display
  if (forceDisplayUpdate) {
    int fanSpeedPWM = 0;
    if (currentHumidity > 0.0 && currentHumidity < lastTargetHumidity) {
      fanSpeedPWM = map(lastTargetHumidity - currentHumidity, 0, 40, 100, 255);
      fanSpeedPWM = constrain(fanSpeedPWM, 0, 255);
    }

    analogWrite(fanPin, fanSpeedPWM);

    display.clearDisplay();
    display.setCursor(0, 0);
    display.setTextSize(1);

    display.print(F("Temp: "));
    display.print(currentTemperature, 1);
    display.println(F(" C"));

    display.print(F("Hum:  "));
    display.print(currentHumidity, 1);
    display.println(F(" %"));

    display.println(F("--------------------"));

    display.print(F("Humidity set at "));
    display.print(lastTargetHumidity);
    display.println(F(" %"));

    display.print(F("Fan PWM: "));
    display.println(fanSpeedPWM);

    display.display();
  }
}
