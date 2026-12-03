// Version 0.88 - Working tank water temperture sensor
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>
#include <OneWire.h>
#include <DallasTemperature.h>

// --- OLED SCREEN SETUP ---
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET    -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// --- SENSOR & PIN SETUP ---
#define DHTPIN 0               // D0 (PA22) - DHT11 data line
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

const int potPin = A0;         // A0 (PA02) - B10K Potentiometer wiper
const int buttonPin = 4;       // D4 (PB10) - Tactile button (Active LOW to GND)
const int passiveBuzzer = 7;   // D7 (PA21) - Buzzer
const int fanPin = A4;         // A4 (PA05) - Fan PWM control
const int tankTemp = 2;        // D2 (PA10) - DS18B20 Water Temperature Sensor

// --- DS18B20 1-WIRE SETUP ---
OneWire oneWire(tankTemp);
DallasTemperature waterSensor(&oneWire);

// --- STATUS LED PINS (via 220-330 ohm resistors to GND) ---
const int greenLedPin = 1;     // D1 (PA23) - PWM fan actively running
const int blueLedPin = 3;      // D3 (PA11) - Target humidity reached
const int redLedPin = 5;       // D5 (PB11) - Low water warning (HC-SR04 next)

// --- UI SCREEN & STANDBY STATE ---
int currentScreen = 0;
const int totalScreens = 3;
bool isStandby = false;

// Button debounce & short/long press tracking
bool lastRawButtonState = HIGH;
bool debouncedButtonState = HIGH;
unsigned long lastDebounceTime = 0;
const unsigned long debounceDelay = 40;
unsigned long buttonPressStart = 0;
bool longPressHandled = false;

// Paced & smoothed potentiometer variables
float smoothedPot = 0.0;
int lastPotValue = 0;
int lastTargetHumidity = -1;
unsigned long lastPotSample = 0;
const unsigned long potSampleInterval = 50;

// Knob settle-timer variables
unsigned long lastKnobMoveTime = 0;
const unsigned long knobSettleDelay = 1000;
bool knobPendingChirp = false;

// Cached sensor readings
float currentHumidity = 0.0;
float currentTemperature = 0.0;
float currentWaterTemp = DEVICE_DISCONNECTED_C;
int currentFanPWM = 0;
bool lowWaterAlert = false;    // Will be driven by HC-SR04 next

unsigned long lastSensorUpdate = 0;
const unsigned long sensorInterval = 1000;

void setup() {
  Serial.begin(9600);
  dht.begin();

  // Start DS18B20 in non-blocking mode and trigger first conversion
  waterSensor.begin();
  waterSensor.setWaitForConversion(false);
  waterSensor.requestTemperatures();

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("SSD1306 allocation failed"));
    while (1);
  }

  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(passiveBuzzer, OUTPUT);
  pinMode(fanPin, OUTPUT);

  pinMode(greenLedPin, OUTPUT);
  pinMode(blueLedPin, OUTPUT);
  pinMode(redLedPin, OUTPUT);

  // Initialize baseline knob reading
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

  // Sequential LED self-test on boot
  digitalWrite(greenLedPin, HIGH); delay(200); digitalWrite(greenLedPin, LOW);
  digitalWrite(blueLedPin, HIGH);  delay(200); digitalWrite(blueLedPin, LOW);
  digitalWrite(redLedPin, HIGH);   delay(200); digitalWrite(redLedPin, LOW);
  delay(900);
}

void loop() {
  unsigned long now = millis();
  bool forceDisplayUpdate = false;

  // 1. Debounced Button Check (Short Press = Next Screen | Hold 1.5s = Standby)
  bool reading = digitalRead(buttonPin);
  if (reading != lastRawButtonState) {
    lastDebounceTime = now;
  }

  if ((now - lastDebounceTime) > debounceDelay) {
    if (reading != debouncedButtonState) {
      debouncedButtonState = reading;

      if (debouncedButtonState == LOW) {
        buttonPressStart = now;
        longPressHandled = false;
      } else if (!longPressHandled) {
        if (isStandby) {
          isStandby = false;
          display.ssd1306_command(SSD1306_DISPLAYON);
          tone(passiveBuzzer, 2500, 100);
          forceDisplayUpdate = true;
        } else {
          currentScreen = (currentScreen + 1) % totalScreens;
          tone(passiveBuzzer, 2000, 80);
          forceDisplayUpdate = true;
        }
      }
    }
  }
  lastRawButtonState = reading;

  // Check for 1.5s Long Press to toggle Standby Mode
  if (debouncedButtonState == LOW && !longPressHandled && (now - buttonPressStart >= 1500)) {
    longPressHandled = true;
    isStandby = !isStandby;

    if (isStandby) {
      currentFanPWM = 0;
      analogWrite(fanPin, 0);
      knobPendingChirp = false;

      // Turn off all status LEDs in Standby
      digitalWrite(greenLedPin, LOW);
      digitalWrite(blueLedPin, LOW);
      digitalWrite(redLedPin, LOW);

      tone(passiveBuzzer, 1200, 150);

      display.clearDisplay();
      display.setTextSize(1);
      display.setCursor(18, 28);
      display.println(F("STANDBY MODE..."));
      display.display();
      delay(700);
      display.ssd1306_command(SSD1306_DISPLAYOFF);
    } else {
      display.ssd1306_command(SSD1306_DISPLAYON);
      tone(passiveBuzzer, 2500, 150);
      forceDisplayUpdate = true;
    }
  }

  // If in Standby Mode, keep knob baseline synced silently and skip active control
  if (isStandby) {
    smoothedPot = analogRead(potPin);
    lastPotValue = (int)round(smoothedPot);
    lastTargetHumidity = constrain(map(lastPotValue, 0, 1015, 30, 70), 30, 70);
    return;
  }

  // 2. Paced & Smoothed B10K Knob Check
  if (now - lastPotSample >= potSampleInterval) {
    lastPotSample = now;

    int rawPot = analogRead(potPin);
    smoothedPot = (0.25 * rawPot) + (0.75 * smoothedPot);
    int potValue = (int)round(smoothedPot);
    int targetHumidity = constrain(map(potValue, 0, 1015, 30, 70), 30, 70);

    if (targetHumidity != lastTargetHumidity && abs(potValue - lastPotValue) >= 22) {
      lastTargetHumidity = targetHumidity;
      lastPotValue = potValue;
      lastKnobMoveTime = now;
      knobPendingChirp = true;
      forceDisplayUpdate = true;
    }
  }

  // 3. Fire ONE chirp once the knob stops moving for 1 second
  if (knobPendingChirp && (now - lastKnobMoveTime >= knobSettleDelay)) {
    knobPendingChirp = false;
    tone(passiveBuzzer, 5000, 100);
    Serial.print(F("Humidity set to: "));
    Serial.println(lastTargetHumidity);
  }

  // 4. Periodic DHT11 & DS18B20 Read
  if (now - lastSensorUpdate >= sensorInterval) {
    lastSensorUpdate = now;

    // Read Room Temp & Humidity
    float h = dht.readHumidity();
    float t = dht.readTemperature();
    if (!isnan(h) && !isnan(t)) {
      currentHumidity = h;
      currentTemperature = t;
    }

    // Read Water Temp from DS18B20, then trigger next background conversion
    float wt = waterSensor.getTempCByIndex(0);
    if (wt != DEVICE_DISCONNECTED_C && wt > -50.0 && wt < 125.0) {
      currentWaterTemp = wt;
    } else {
      currentWaterTemp = DEVICE_DISCONNECTED_C;
    }
    waterSensor.requestTemperatures();

    forceDisplayUpdate = true;
  }

  // 5. Update Fan PWM, Status LEDs & Active OLED Page
  if (forceDisplayUpdate) {
    currentFanPWM = 0;
    if (currentHumidity > 0.0 && currentHumidity < lastTargetHumidity) {
      currentFanPWM = map(lastTargetHumidity - currentHumidity, 0, 40, 100, 255);
      currentFanPWM = constrain(currentFanPWM, 0, 255);
    }
    analogWrite(fanPin, currentFanPWM);

    // Update Status LEDs
    bool fanRunning = (currentFanPWM > 0);
    bool targetReached = (currentHumidity > 0.0 && currentHumidity >= lastTargetHumidity);

    digitalWrite(greenLedPin, fanRunning ? HIGH : LOW);
    digitalWrite(blueLedPin, targetReached ? HIGH : LOW);
    digitalWrite(redLedPin, lowWaterAlert ? HIGH : LOW);

    renderOLED();
  }
}

void renderOLED() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);

  if (currentScreen == 0) {
    // --- PAGE 1: MAIN HUMIDITY CONTROL ---
    display.println(F("HUMIDIFIER      [1/3]"));
    display.println(F("---------------------"));
    display.print(F("Room Hum: "));
    display.print(currentHumidity, 1);
    display.println(F(" %"));

    display.print(F("Room Temp: "));
    display.print(currentTemperature, 1);
    display.println(F(" C"));

    display.println(F("---------------------"));
    display.print(F("Set Humidity: "));
    display.print(lastTargetHumidity);
    display.println(F(" %"));

  } else if (currentScreen == 1) {
    // --- PAGE 2: TANK SENSORS ---
    display.println(F("TANK SENSORS    [2/3]"));
    display.println(F("---------------------"));
    display.println(F("Water Lvl: Pending"));

    display.print(F("Water Tmp: "));
    if (currentWaterTemp == DEVICE_DISCONNECTED_C) {
      display.println(F("--.- C"));
    } else {
      display.print(currentWaterTemp, 1);
      display.println(F(" C"));
    }

  } else if (currentScreen == 2) {
    // --- PAGE 3: SYSTEM & HARDWARE DEBUG ---
    display.println(F("SYSTEM INFO     [3/3]"));
    display.println(F("---------------------"));
    display.print(F("Fan PWM:   "));
    display.print(currentFanPWM);
    display.println(F(" / 255"));

    display.print(F("Knob ADC:  "));
    display.println(lastPotValue);

    display.print(F("Uptime:    "));
    display.print(millis() / 1000);
    display.println(F(" s"));

    display.println(F("Hold D4 1.5s: Standby"));
  }

  display.display();
}
