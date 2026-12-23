# Smart Evaporative Humidifier

Closed-loop evaporative humidifier on an **Arduino MKR WiFi 1010** (`SAMD21`), firmware **`v1.6.2`**.  
Cyber Physical Systems (`TX00FL84-3002`) — Metropolia University of Applied Sciences · Submitted Dec 18, 2026

## Overview

Draws water into a wick filter and uses a PWM-controlled fan to evaporate moisture without heavy mist or mineral residue. All sensing, control, safety checks, and telemetry run offline—no Wi-Fi or cloud required.

## Key Features

- **Bare-metal fan control:** `TCC0` generates silent **20 kHz PWM**; `EIC` falling-edge interrupts count tachometer pulses without polling.
- **Closed-loop regulation:** Proportional fan speed from `B10K` setpoint (`30–70% RH`) vs. `DHT11` reading, constrained to `0–255` to prevent wraparound.
- **Safety & filtering:** `HC-SR04` stops the fan above `12.0 cm` (`stopFanOnLowWater = true`) with a `1.0 cm` hysteresis band; deadband filters potentiometer jitter.
- **Interfaces:** 3-page `SSD1306` OLED, push button (short press = page, `1.5 s` hold = Standby), status LEDs, passive piezo buzzer, and `9600`-baud USB Web Serial JSON telemetry (`1 Hz`).
- **Software Sleep mode:** Suspends OLED, LEDs, environmental sensors, and USB transmission after `30 s` without fan activity.

## Pinout

| Pin | Component | Notes |
| :--- | :--- | :--- |
| `D0` | `DHT11` | Air temp & humidity (`1 Hz`) |
| `D2` | `DS18B20` | Water temp (`4.7 kΩ` pull-up) |
| `D3` | Push button | `INPUT_PULLUP`, active-LOW |
| `D4` / `D5` | Green / Red LED | Running / Low-water alert |
| `D6` | Passive piezo buzzer | `tone()` alerts |
| `D7` / `D9` | `HC-SR04` Trig / Echo | `1 kΩ / 2 kΩ` divider on Echo (`5 V → ~3.33 V`) |
| `D8` | Fan tach (Blue) | `EIC EXTINT[0]`, `10 kΩ` pull-up |
| `D11` / `D12` | `SSD1306` OLED | I2C (`0x3C`, `128×64`) |
| `A0` | `B10K` potentiometer | Target `30–70% RH` |
| `A4` | Fan PWM (Yellow) | `TCC0_WO1`, `20 kHz` |
| `USB` | Web Serial dashboard | `9600`-baud JSON (`1 Hz`) |

## Power

Shared ground across a **`5 V` power bank** (MCU + `HC-SR04`), **`3.3 V` onboard LDO** (logic & sensors), and **`9 V` battery** (undervolts the `12 V` Delta `AFC0712DB-F00` fan).

Measured across a `1 Ω` shunt on the `5 V` rail (no fan): **Idle `41.57 mA` (`207.9 mW`) → Sleep `24.07 mA` (`120.4 mW`)** — a **42%** reduction.

## Future Improvements

Hardware CPU sleep, unused peripheral clock gating, interrupt-driven wake-up, and sensor power gating.

## Authors

- **Amir Jasim** (`2537224`)
- **Terho Sinisalo** (`2522940`)
