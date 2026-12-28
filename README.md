# ESP32---Vitals_Guard
Dual-Node ESP32 Biometric &amp; Posture Fatigue Sentinel (ESP-NOW, Sensor Fusion FSM, SSD1306 OLED HUD, Offline Web Dashboard)
# VitalsGuard — Dual-Node Biometric & Posture Fatigue Sentinel

A distributed dual-ESP32 embedded monitoring system combining **biometric pulse sensing** and **ultrasonic posture tracking** over **ESP-NOW**, paired with an **SSD1306 OLED HUD** and a **self-hosted offline web dashboard**.

## Architecture
- **Node 1 (`node1_sensor/`) — Wearable Heart Rate Transmitter:** Samples a 3-pin analog Pulse Sensor (`GPIO 34`) at ~200 Hz with an 8-sample moving-average filter, adaptive baseline beat detection, HRV variation estimate, and Signal Quality Index (SQI) check. Streams compact binary packets over **ESP-NOW** (Channel 1) at 4 Hz.
- **Node 2 (`node2_hub/`) — Base Station Hub & Edge Gateway:** Receives ESP-NOW telemetry, measures head/torso distance with an HC-SR04 ultrasonic sensor, runs a sensor-fusion Finite State Machine (FSM), updates an SSD1306 OLED HUD, drives multi-tone buzzer alerts, and hosts a live web dashboard on `http://192.168.4.1`.

## Live Output & Demo

### Web Dashboard (`http://192.168.4.1`)
![VitalsGuard Web Dashboard](images/dashboard.png)

### Hardware Setup & Live OLED HUD
| Full Dual-ESP32 Setup | Local OLED HUD |
| :---: | :---: |
| ![Dual-ESP32 Hardware Setup](images/hardware_setup.jpg) | ![OLED HUD Live Output](images/oled_hud.jpg) |

### Verified Output Checklist
- **ESP-NOW Telemetry Link:** Dashboard pill displays green `ESP-NOW: LIVE` with an incrementing packet counter (`PKT #`)
- **10-Second Auto-Calibration:** Boot progress bar completes on the OLED and locks in resting baseline BPM and seating distance
- **Sensor-Fusion States:** Transitions across `FOCUSED`, `SLOUCHING`, `STRESS`, `FATIGUE!`, `SENSOR OFF`, and `LINK LOST`
- **Touchless Gesture Control:** Holding a hand `< 12 cm` from the HC-SR04 for ~1.6 s toggles mute or restarts calibration
```text
[Pulse Sensor] -> GPIO 34 -> [ESP32 #1: Node 1]
                                   |
                          ESP-NOW (Wi-Fi Ch 1)
                                   v
                            [ESP32 #2: Node 2]
                           /        |         \
                      HC-SR04     OLED      Buzzer
                   (GPIO 5, 18) (21, 22)   (GPIO 23)
                                   |
                       SoftAP: VitalsGuard-Hub
                          [http://192.168.4.1](http://192.168.4.1)

- **Session Logging:** Sample exported CSV available in [`sample_data/vitalsguard_telemetry.csv`](sample_data/vitalsguard_telemetry.csv)
