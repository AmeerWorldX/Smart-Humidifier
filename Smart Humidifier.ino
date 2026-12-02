// Version 0.5 - Working fan & B10K Knob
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
#define DHTPIN 0       // Digital pin connected to DHT11 data line
#define DHTTYPE DHT11  
DHT dht(DHTPIN, DHTTYPE);

const int potPin = A0;      // B10K Potentiometer wiper connected to A0
const int buttonPin = 4;    // Tactile button connected to Pin ~4
const int activeBuzzer = 6; // Active buzzer pin
const int passiveBuzzer = 7;// Passive buzzer pin
const int fanPin = A4;      // Fan PWM pin (Matches your A4 wiring)

void setup() {
  Serial.begin(9600);
  // REMOVED "while (!Serial);" so code runs standalone immediately

  // Initialize sensors
  dht.begin();
  
  // Initialize OLED display at address 0x3C
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("SSD1306 allocation failed"));
    while(1); // Halts if screen isn't found
  }
  
  // Initialize pins
  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(activeBuzzer, OUTPUT);
  pinMode(passiveBuzzer, OUTPUT);
  pinMode(fanPin, OUTPUT);

  // Boot screen test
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
  // 1. Read Sensors & Inputs
  float humidity = dht.readHumidity();
  float temperature = dht.readTemperature();
  int potValue = analogRead(potPin);                     // Reads 0 to 1023
  
  // Map potentiometer range to a target humidity setpoint (30% - 70%)
  int targetHumidity = map(potValue, 0, 1023, 30, 70);

  // Simple reactive control logic: turn fan up if current humidity is below target
  int fanSpeedPWM = 0;
  if (!isnan(humidity) && humidity < targetHumidity) {
    fanSpeedPWM = map(targetHumidity - humidity, 0, 40, 100, 255);
    if (fanSpeedPWM > 255) fanSpeedPWM = 255;
  }

  bool buttonPressed = (digitalRead(buttonPin) == LOW);  // Active LOW with pullup

  // Handle sensor read failures
  if (isnan(humidity) || isnan(temperature)) {
    humidity = 0.0;
    temperature = 0.0;
  }

  // 2. Actuation PWM Fan control
  analogWrite(fanPin, fanSpeedPWM); 

  if (buttonPressed) {
    tone(passiveBuzzer, 2000, 100); // Click chirp on button press
  }

  // 3. Update OLED Display
  display.clearDisplay();
  display.setCursor(0, 0);
  
  // Display Current Environment
  display.setTextSize(1);
  display.print(F("Temp: ")); 
  display.print(temperature); 
  printlnOrPrint(F(" C"));
  
  display.print(F("Hum:  ")); 
  display.print(humidity); 
  display.println(F(" %"));

  display.println(F("--------------------"));

  // Display Potentiometer Setpoint Response
  display.print(F("Humidity set at "));
  display.print(targetHumidity);
  display.println(F(" %"));

  display.print(F("Fan PWM: "));
  display.println(fanSpeedPWM);

  display.display();

  // 4. Serial Monitor Debug
  Serial.print("Cur Hum: "); Serial.print(humidity);
  Serial.print(" | Target Hum: "); Serial.print(targetHumidity);
  Serial.print(" | Fan PWM: "); Serial.println(fanSpeedPWM);

  delay(500);
}

// Helper to keep print clean
void printlnOrPrint(const __FlashStringHelper* txt) {
  display.println(txt);
}
