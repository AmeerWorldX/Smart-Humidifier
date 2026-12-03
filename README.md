# Smart IoT Evaporative Humidifier
A modular evaporative humidifier built around the **Arduino MKR WiFi 1010** (3.3V architecture). The system regulates room humidity using closed-loop PWM fan control, local OLED telemetry, tactile/rotary user controls, tank water monitoring, and Blynk IoT cloud connectivity (soon to be added)

---

## Project Status

- [x] **Core Control Loop (v1.3):** Non-blocking `millis()` state machine with smoothed B10K setpoint adjustment (`30%–70%`) and automatic proportional PWM fan control
- [x] **Local UI & Audio Feedback:** 3-page SSD1306 OLED interface, debounced short-press screen cycling, 1.5s long-press Standby mode, and passive buzzer confirmation chirps
- [x] **Environmental & Water Temperature Sensing:** Live room temperature/humidity (`DHT11`) and waterproof tank temperature (`DS18B20` 1-Wire)
- [x] **Hardware Status Indicators:** Dedicated Green (`D4`) and Red (`D5`) status LEDs
- [ ] **Ultrasonic Water Level Sensing (`HC-SR04`):** Distance-to-percentage tank calculation and automated low-water warning *(pins TBD)*
- [ ] **Cloud Telemetry & Remote Control:** Wi-Fi integration with Blynk IoT dashboard

---

## Hardware Pinout (Arduino MKR WiFi 1010)

| Component | Pin / Signal | MKR WiFi 1010 Pin | Notes |
| :--- | :--- | :--- | :--- |
| **SSD1306 OLED (128×64)** | `SDA` / `SCL` | `D11 (SDA)` / `D12 (SCL)` | I2C address `0x3C`, powered by `3.3V` (`VCC`) |
| **DHT11 Sensor** | `Data` | `D0` (`PA22`) | Room temperature & relative humidity (`3.3V`) |
| **DS18B20 Probe** | `Data` (Yellow) | `D2` (`PA10`) | 1-Wire bus pulled up to `3.3V` via `5 kΩ` (`2 × 10 kΩ` parallel) or `4.7 kΩ` |
| **Tactile Push Button** | `Signal` | `D3` (`PA11`) | Active `LOW` to `GND` using internal `INPUT_PULLUP` |
| **Green Status LED** | `Anode (+)` | `D4` (`PB10`) | Via `1 kΩ` resistor to `GND` — indicates active PWM fan |
| **Red Status LED** | `Anode (+)` | `D5` (`PB11`) | Via `1 kΩ` resistor to `GND` — indicates low water alert |
| **Passive Buzzer** | `Signal (+)` | `D6` (`PA20`) | Driven via `tone()` for UI & settle-timer feedback |
| **B10K Potentiometer** | `Wiper` (Middle) | `DAC0 / A0` (`PA02`) | Outer pins wired to `3.3V` and `GND` |
| **4-Wire PWM Fan** | `PWM` (Yellow/Blue) | `A4 / D19` (`PA05`) | Fan `VCC` powered from `5V` supply with shared `GND` |
| **HC-SR04 Ultrasonic** | `Trig` / `Echo` | `TBD` / `TBD` | Powered from `5V`; `Echo` stepped down to `3.33V` via `1 kΩ / 2 kΩ` divider |

---

## Circuit & 3.3V Logic Protection Notes

Because the Arduino MKR WiFi 1010 uses a **3.3V** SAMD21 microcontroller without 5V-tolerant GPIO pins, mixed-voltage peripherals are isolated as follows:

- **DS18B20 Pull-Up Network:** Powered from the `3.3V` (`VCC`) rail with a `5 kΩ` equivalent pull-up (`2 × 10 kΩ` resistors in parallel, or a single `4.7 kΩ` resistor) between `3.3V` and `D2`.
- **HC-SR04 Level Shifting (Upcoming):** The ultrasonic module requires `5V` on `VCC` to ping reliably. `Trig` receives `3.3V` logic directly from the MKR 1010, while the `5V` `Echo` output passes through a **1 kΩ / 2 kΩ resistor voltage divider** (`5V → 3.33V`) before reaching the digital input pin.

---

## Controls & OLED Interface
- **Turn B10K Knob:** Adjusts target humidity between **30%** and **70%**. Emits a single confirmation chirp 1 second after the knob settles.
- **Short Press (`D3`):** Cycles through the 3 OLED display pages:
  1. **Humidifier `[1/3]`:** Live room humidity, room temperature, and target humidity setpoint.
  2. **Tank Sensors `[2/3]`:** Water level percentage, distance reading, and tank water temperature (`°C`).
  3. **System Info `[3/3]`:** Live fan PWM duty (`0–255`), raw/smoothed potentiometer ADC value, and system uptime.
- **Long Press (`D3` for 1.5s):** Toggles **Standby Mode** (stops PWM fan, turns off status LEDs, and powers down the OLED panel).

---
## Required Libraries
Install the following libraries via the Arduino IDE Library Manager:
- `Adafruit GFX Library`
- `Adafruit SSD1306`
- `DHT sensor library` (by Adafruit)
- `OneWire` (by Paul Stoffregen)
- `DallasTemperature` (by Miles Burton)
---

## Documentation (to be updated later) 
- Full hardware pinout diagram and component wiring notes are available in [`docs/Smart_Humidifier_Design.pdf`](docs/Smart_Humidifier_Design.pdf).
