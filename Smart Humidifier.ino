// Version 1.8 
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "sam.h"
#include <stdint.h>

// --- BARE-METAL FAN PWM & TACHOMETER CONFIG ---
#define FAN_PWM_MAX        255u
#define FAN_PWM_PERIOD     2399u   // 48 MHz / (2399 + 1) = 20 kHz (Delta AFC0712DB-F00 spec)
#define FAN_PULSES_PER_REV 2u      // 4-pole motor = 2 tach pulses per revolution

volatile uint32_t tach_pulses = 0;
uint32_t fanRPM = 0;
uint32_t lastRPMUpdate = 0;

// --- OLED SCREEN SETUP ---
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET    -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// --- SENSOR & PIN SETUP ---
#define DHTPIN 0               // D0 (PA22) - DHT11 data line
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

const int potPin = A0;         // DAC0/A0 (PA02) - B10K Potentiometer wiper
const int tankTemp = 2;        // D2 (PA10) - DS18B20 Water Temperature Sensor (4.7k pull-up)
const int buttonPin = 3;       // D3 (PA11) - Tactile button (Active LOW to GND)
const int passiveBuzzer = 6;   // D6 (PA20) - Passive Buzzer
const int trigPin = 7;         // D7 (PA21) - HC-SR04 Trigger
// D8 (PA16 / EXTINT[0]) is hard-routed to Fan Blue Tachometer (with 3.3V pull-up) in fan_tach_init()
const int echoPin = 9;         // D9 (PA17) - HC-SR04 Echo (via voltage divider)
// A4 (PA05 / TCC0_WO1) is hard-routed to Fan Yellow PWM in fan_pwm_init()

// --- DS18B20 1-WIRE SETUP ---
OneWire oneWire(tankTemp);
DallasTemperature waterSensor(&oneWire);

// --- STATUS LED PINS (via 1k ohm resistors to GND) ---
const int greenLedPin = 4;     // D4 (PB10) - PWM fan actively running
const int redLedPin = 5;       // D5 (PB11) - Low water warning (HC-SR04)

// --- WATER LEVEL CONFIG ---
const float emptyTankDistanceCm    = 14.3; // Distance at 0% water (empty tank)
const float fullTankDistanceCm     = 3.0;  // Distance at 100% water (max fill line)
const float lowWaterThresholdCm    = 12.0; // Trigger low-water alert if distance > 12.0 cm
const float refillClearThresholdCm = 11.0; // Clear alert once refilled <= 11.0 cm (1 cm hysteresis)

// Stop Fan on Low Water:
//   false = allow fan & D4 green LED to keep running even when water is low
//   true  = automatically stop fan (PWM = 0) & turn off D4 green LED when water is low
const bool stopFanOnLowWater = false;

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

// Cached sensor readings & alert states
float currentHumidity = 0.0;
float currentTemperature = 0.0;
float currentWaterTemp = DEVICE_DISCONNECTED_C;
float currentDistanceCm = -1.0;
int currentFanPWM = 0;
bool lowWaterAlert = false;
bool prevLowWaterAlert = false;
unsigned long lastLowWaterBuzz = 0;
const unsigned long lowWaterBuzzInterval = 5000;  // Repeat buzz every 5 seconds

unsigned long lastSensorUpdate = 0;
const unsigned long sensorInterval = 1000;

// --- BARE-METAL PWM SETUP (20 kHz on A4 / PA05) ---
void fan_pwm_init(void) {
  PM->APBBMASK.reg |= PM_APBBMASK_PORT;
  PM->APBCMASK.reg |= PM_APBCMASK_TCC0;

  GCLK->CLKCTRL.reg =
      GCLK_CLKCTRL_ID_TCC0_TCC1 |
      GCLK_CLKCTRL_GEN_GCLK0 |
      GCLK_CLKCTRL_CLKEN;
  while (GCLK->STATUS.bit.SYNCBUSY);

  PORT->Group[0].DIRSET.reg = (1u << 5);
  PORT->Group[0].PMUX[2].reg =
      (PORT->Group[0].PMUX[2].reg & 0x0Fu) | (0x4u << 4);
  PORT->Group[0].PINCFG[5].bit.PMUXEN = 1;

  TCC0->CTRLA.reg = TCC_CTRLA_SWRST;
  while (TCC0->SYNCBUSY.bit.SWRST);

  TCC0->WAVE.reg = TCC_WAVE_WAVEGEN_NPWM;
  while (TCC0->SYNCBUSY.bit.WAVE);

  TCC0->PER.reg = FAN_PWM_PERIOD;
  while (TCC0->SYNCBUSY.bit.PER);

  TCC0->CC[1].reg = 0;
  while (TCC0->SYNCBUSY.reg & TCC_SYNCBUSY_CC1);

  TCC0->CTRLA.reg = TCC_CTRLA_PRESCALER_DIV1 | TCC_CTRLA_ENABLE;
  while (TCC0->SYNCBUSY.bit.ENABLE);
}

void fan_pwm_set(uint8_t pwm) {
  uint32_t compare;

  if (pwm == 0) {
    compare = 0;
  } else if (pwm == 255) {
    compare = FAN_PWM_PERIOD + 1u;
  } else {
    compare = ((uint32_t)pwm * (FAN_PWM_PERIOD + 1u)) / 255u;
  }

  TCC0->CC[1].reg = compare;
  while (TCC0->SYNCBUSY.reg & TCC_SYNCBUSY_CC1);
}

// --- BARE-METAL FAN TACHOMETER SETUP (D8 / PA16 / EIC EXTINT[0]) ---
void fan_tach_init(void) {
  PM->APBBMASK.reg |= PM_APBBMASK_PORT;
  PM->APBAMASK.reg |= PM_APBAMASK_EIC;

  GCLK->CLKCTRL.reg =
      GCLK_CLKCTRL_ID_EIC |
      GCLK_CLKCTRL_GEN_GCLK0 |
      GCLK_CLKCTRL_CLKEN;
  while (GCLK->STATUS.bit.SYNCBUSY);

  // Configure PA16 (D8) as input with internal pull-up (pair with external 10k pull-up to 3.3V)
  PORT->Group[0].OUTSET.reg = (1u << 16);
  PORT->Group[0].PINCFG[16].reg = PORT_PINCFG_INEN | PORT_PINCFG_PULLEN;

  // Multiplex PA16 to Peripheral Function A (EIC / EXTINT[0])
  PORT->Group[0].PMUX[8].bit.PMUXE = 0;
  PORT->Group[0].PINCFG[16].bit.PMUXEN = 1;

  // Reset and configure EIC for falling-edge detection on EXTINT0
  EIC->CTRL.reg = EIC_CTRL_SWRST;
  while (EIC->CTRL.bit.SWRST || EIC->STATUS.bit.SYNCBUSY);

  EIC->CONFIG[0].reg |= EIC_CONFIG_SENSE0_FALL;
  EIC->INTFLAG.reg = EIC_INTFLAG_EXTINT0;
  EIC->INTENSET.reg = EIC_INTENSET_EXTINT0;

  EIC->CTRL.reg = EIC_CTRL_ENABLE;
  while (EIC->STATUS.bit.SYNCBUSY);

  NVIC_EnableIRQ(EIC_IRQn);
}

void EIC_Handler(void) {
  if (EIC->INTFLAG.reg & EIC_INTFLAG_EXTINT0) {
    tach_pulses++;
    EIC->INTFLAG.reg = EIC_INTFLAG_EXTINT0;
  }
}

bool fan_rpm_update(void) {
  uint32_t now = millis();
  uint32_t elapsed = now - lastRPMUpdate;

  if (elapsed >= 1000u) {
    uint32_t pulses;

    noInterrupts();
    pulses = tach_pulses;
    tach_pulses = 0;
    interrupts();

    fanRPM = (pulses * 60000u) / (elapsed * FAN_PULSES_PER_REV);
    lastRPMUpdate = now;
    return true;
  }
  return false;
}

// --- HC-SR04 DISTANCE & PERCENTAGE HELPERS ---
float readUltrasonicCm() {
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);
  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);

  unsigned long duration = pulseIn(echoPin, HIGH, 25000UL);
  if (duration == 0) {
    return -1.0;
  }

  float distanceCm = (duration * 0.0343f) / 2.0f;
  if (distanceCm < 2.0f || distanceCm > 400.0f) {
    return -1.0;
  }
  return distanceCm;
}

int getWaterPercent(float distCm) {
  if (distCm < 0.0f) {
    return -1;
  }
  int emptyTenths = (int)round(emptyTankDistanceCm * 10.0f);
  int fullTenths  = (int)round(fullTankDistanceCm * 10.0f);
  int pct = map((int)round(distCm * 10.0f), emptyTenths, fullTenths, 0, 100);
  return constrain(pct, 0, 100);
}

void setup() {
  Serial.begin(9600);
  dht.begin();

  waterSensor.begin();
  waterSensor.setWaitForConversion(false);
  waterSensor.requestTemperatures();

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("SSD1306 allocation failed"));
    while (1);
  }

  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(passiveBuzzer, OUTPUT);
  pinMode(trigPin, OUTPUT);
  digitalWrite(trigPin, LOW);
  pinMode(echoPin, INPUT);

  fan_pwm_init();
  fan_tach_init();

  pinMode(greenLedPin, OUTPUT);
  pinMode(redLedPin, OUTPUT);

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

  digitalWrite(greenLedPin, HIGH); delay(200); digitalWrite(greenLedPin, LOW);
  digitalWrite(redLedPin, HIGH);   delay(200); digitalWrite(redLedPin, LOW);
  delay(900);

  lastRPMUpdate = millis();
}

void loop() {
  unsigned long now = millis();
  bool forceDisplayUpdate = false;
  bool sensorTick = false;

  if (fan_rpm_update()) {
    forceDisplayUpdate = true;
  }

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
      fanRPM = 0;
      fan_pwm_set(0);
      knobPendingChirp = false;

      digitalWrite(greenLedPin, LOW);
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
      lastRPMUpdate = now;
      noInterrupts();
      tach_pulses = 0;
      interrupts();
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
  }

  // 4. Periodic DHT11, DS18B20 & HC-SR04 Read (every 1s)
  if (now - lastSensorUpdate >= sensorInterval) {
    lastSensorUpdate = now;
    sensorTick = true;

    float h = dht.readHumidity();
    float t = dht.readTemperature();
    if (!isnan(h) && !isnan(t)) {
      currentHumidity = h;
      currentTemperature = t;
    }

    float wt = waterSensor.getTempCByIndex(0);
    if (wt != DEVICE_DISCONNECTED_C && wt > -50.0 && wt < 125.0) {
      currentWaterTemp = wt;
    } else {
      currentWaterTemp = DEVICE_DISCONNECTED_C;
    }
    waterSensor.requestTemperatures();

    // Read HC-SR04 Ultrasonic Distance with 1 cm refill hysteresis
    currentDistanceCm = readUltrasonicCm();
    if (currentDistanceCm > 0.0) {
      if (currentDistanceCm > lowWaterThresholdCm) {
        lowWaterAlert = true;
      } else if (currentDistanceCm <= refillClearThresholdCm) {
        lowWaterAlert = false;
      }
    }

    // Buzz immediately on OK -> LOW, then repeat every 5 seconds
    if (lowWaterAlert) {
      if (!prevLowWaterAlert || (now - lastLowWaterBuzz >= lowWaterBuzzInterval)) {
        tone(passiveBuzzer, 2500, 150);
        lastLowWaterBuzz = now;
      }
    }
    prevLowWaterAlert = lowWaterAlert;

    forceDisplayUpdate = true;
  }

  // 5. Update Fan PWM, Status LEDs, OLED & 1 Hz USB Dashboard Stream
  if (forceDisplayUpdate) {
    currentFanPWM = 0;
    bool allowFan = !(stopFanOnLowWater && lowWaterAlert);

    if (allowFan && currentHumidity > 0.0 && currentHumidity < lastTargetHumidity) {
      currentFanPWM = map(lastTargetHumidity - currentHumidity, 0, 40, 100, 255);
      currentFanPWM = constrain(currentFanPWM, 0, 255);
    }
    fan_pwm_set(currentFanPWM);

    bool fanRunning = (currentFanPWM > 0);
    digitalWrite(greenLedPin, fanRunning ? HIGH : LOW);
    digitalWrite(redLedPin, lowWaterAlert ? HIGH : LOW);

    renderOLED();

    if (sensorTick) {
      int waterPct = getWaterPercent(currentDistanceCm);
      Serial.print(F("{\"hum\":"));    Serial.print(currentHumidity, 1);
      Serial.print(F(",\"temp\":"));   Serial.print(currentTemperature, 1);
      Serial.print(F(",\"target\":")); Serial.print(lastTargetHumidity);
      Serial.print(F(",\"wTemp\":"));  Serial.print(currentWaterTemp, 1);
      Serial.print(F(",\"dist\":"));   Serial.print(currentDistanceCm, 1);
      Serial.print(F(",\"wPct\":"));   Serial.print(waterPct);
      Serial.print(F(",\"low\":"));    Serial.print(lowWaterAlert ? 1 : 0);
      Serial.print(F(",\"pwm\":"));    Serial.print(currentFanPWM);
      Serial.print(F(",\"rpm\":"));    Serial.print(fanRPM);
      Serial.println(F("}"));
    }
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
    int waterPct = getWaterPercent(currentDistanceCm);

    display.println(F("TANK SENSORS    [2/3]"));
    display.println(F("---------------------"));
    display.print(F("Water Lvl: "));
    if (waterPct < 0) {
      display.println(F("-- %"));
    } else {
      display.print(waterPct);
      display.print(F("% "));
      display.println(lowWaterAlert ? F("[LOW]") : F("[OK]"));
    }

    display.print(F("Dist:      "));
    if (currentDistanceCm < 0) {
      display.println(F("--.- cm"));
    } else {
      display.print(currentDistanceCm, 1);
      display.println(F(" cm"));
    }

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

    display.print(F("Fan RPM:   "));
    display.println(fanRPM);

    display.print(F("Knob ADC:  "));
    display.println(lastPotValue);

    display.print(F("Uptime:    "));
    display.print(millis() / 1000);
    display.println(F(" s"));

    display.println(F("Hold D3 1.5s: Standby"));
  }

  display.display();
}
