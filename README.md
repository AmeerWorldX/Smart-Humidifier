# Smart Evaporative Humidifier (Cyber-Physical Systems Project)

An IoT-ready, closed-loop evaporative humidifier built on the **Arduino MKR WiFi 1010** (SAMD21). The system automatically regulates indoor relative humidity by driving a 4-wire brushless DC fan via bare-metal **20 kHz hardware PWM**, tracks live fan speed via **hardware external interrupts**, monitors water reservoir depth and temperature to prevent dry-running, and provides a 3-page local OLED HMI.

- **Repository:** [github.com/AmeerWorldX/Smart-Humidifier](https://github.com/AmeerWorldX/Smart-Humidifier)
- **Firmware Status:** `v1.6` (Closed-loop humidity control, bare-metal fan PWM & tachometer, ultrasonic dry-run cutoff, and 3-screen local HMI operational)
---

## Key Features

- **Closed-Loop Humidity Control:** Continuously compares ambient room humidity (**DHT11**) against a user-adjustable target (`30%–70%`) set via a **B10K potentiometer** (with exponential moving-average smoothing and a 1-second settle chirp) and scales fan speed proportionally (`PWM 100–255`).
- **Bare-Metal 20 kHz Fan PWM (`TCC0/WO[1]`):** Directly configures the SAMD21 `PM`, `GCLK`, `PORT`, and `TCC0` peripheral registers (`48 MHz GCLK0`, `DIV1` prescaler, `PER = 2399`) to generate a **20 kHz** PWM signal on `A4` (`PA05`), eliminating audible motor switching noise on the **Delta AFC0712DB-F00** fan.
- **Bare-Metal Tachometer RPM Capture (`EIC EXTINT[0]`):** Uses SAMD21 External Interrupt Controller registers on `D8` (`PA16`) with falling-edge detection (`2 pulses/rev` for the 4-pole motor) to calculate live fan RPM every second without blocking the main loop.
- **Reservoir Level Monitoring & Dry-Run Cutoff:** An **HC-SR04** ultrasonic sensor mounted `16 cm` above the bottom of the `20 cm` tank detects low water when the surface distance exceeds `12.0 cm` (< `4.0 cm` remaining) and clears once refilled to `<= 11.0 cm` (`1.0 cm` hysteresis). When triggered, `stopFanOnLowWater` forces fan PWM to `0` (`0%` duty cycle), lights the red warning LED, and sounds a 5-second repeating buzzer alarm.
- **Non-Blocking Water Temperature Sensing:** Reads reservoir temperature via a waterproof **DS18B20** probe using asynchronous 1-Wire conversions (`setWaitForConversion(false)`).
- **3-Page Local OLED HMI & Standby Mode:**
  - **Screen `[1/3]` (Main Control):** Live room humidity (`%`), room temperature (`°C`), and target humidity setpoint (`%`).
  - **Screen `[2/3]` (Tank Sensors):** Live ultrasonic distance (`cm`), `[OK]` / `[LOW]` reservoir status, and water temperature (`°C`).
  - **Screen `[3/3]` (System Diagnostics):** Live fan PWM duty (`0–255`), live tachometer speed (`RPM`), raw potentiometer ADC value, and system uptime (`s`).
  - **Tactile Controls (`D3`):** Short press cycles through screens; 1.5-second long press toggles low-power **Standby Mode** (halts fan, turns off OLED and LEDs, and mutes alarms).

---

## Hardware & Pinout (Arduino MKR WiFi 1010)

| Component | Signal / Pin | MKR WiFi 1010 Pin | SAMD21 Port | Notes / Conditioning Circuit |
| :--- | :--- | :--- | :--- | :--- |
| **Delta AFC0712DB-F00 Fan** | PWM Control (Yellow) | `A4` | `PA05` (`TCC0/WO[1]`) | Bare-metal `20 kHz` Normal PWM (`3.3V` logic) |
| **Delta AFC0712DB-F00 Fan** | Tachometer (Blue) | `D8` | `PA16` (`EXTINT[0]`) | Open-collector output with `10 kΩ` pull-up to `3.3V` |
| **Delta AFC0712DB-F00 Fan** | Power (`+12V` / `GND`) | External `12V` | — | Common `GND` tied to MKR WiFi 1010 `GND` |
| **DHT11 Sensor** | Data | `D0` | `PA22` | Powered from `3.3V` rail |
| **DS18B20 Probe** | 1-Wire Data | `D2` | `PA10` | `4.7 kΩ` pull-up resistor to `3.3V` |
| **Tactile Push Button** | Mode / Standby | `D3` | `PA11` | Active `LOW` to `GND` (`INPUT_PULLUP`, `40 ms` debounce) |
| **Green Status LED** | Fan Running | `D4` | `PB10` | `330 Ω` current-limiting resistor to `GND` |
| **Red Warning LED** | Low Water Alert | `D5` | `PB11` | `330 Ω` current-limiting resistor to `GND` |
| **Passive Buzzer** | Audio Alerts | `D6` | `PA20` | `tone()` UI feedback & `5 s` low-water alarm |
| **HC-SR04 Ultrasonic** | `Trig` / `Echo` | `D7` / `D9` | `PA21` / `PA17` | Powered at `5V`; `Echo` stepped down via `1 kΩ / 2 kΩ` divider (`3.33V`) |
| **B10K Potentiometer** | Humidity Setpoint | `A0` (`DAC0`) | `PA02` | Wired across `3.3V` and `GND` |
| **0.96" SSD1306 OLED** | `SDA` / `SCL` | `D11` / `D12` | `PA08` / `PA09` | I2C address `0x3C`, powered at `3.3V` |

---

## Repository Structure

```text
Smart-Humidifier/
├── Smart_Humidifier_CPS/
│   └── Smart_Humidifier_CPS.ino   # Main firmware (v1.6: bare-metal PWM/EIC, sensors, OLED HMI)
└── README.md                      # System architecture, pinout, and build documentation
