# ESP32---Vitals_Guard
Dual-Node ESP32 Biometric &amp; Posture Fatigue Sentinel (ESP-NOW, Sensor Fusion FSM, SSD1306 OLED HUD, Offline Web Dashboard)
# VitalsGuard — Dual-Node Biometric & Posture Fatigue Sentinel

A distributed dual-ESP32 embedded monitoring system combining **biometric pulse sensing** and **ultrasonic posture tracking** over **ESP-NOW**, paired with an **SSD1306 OLED HUD** and a **self-hosted offline web dashboard**.

## Architecture
- **Node 1 (`node1_sensor/`) — Wearable Heart Rate Transmitter:** Samples a 3-pin analog Pulse Sensor (`GPIO 34`) at ~200 Hz with an 8-sample moving-average filter, adaptive baseline beat detection, HRV variation estimate, and Signal Quality Index (SQI) check. Streams compact binary packets over **ESP-NOW** (Channel 1) at 4 Hz.
- **Node 2 (`node2_hub/`) — Base Station Hub & Edge Gateway:** Receives ESP-NOW telemetry, measures head/torso distance with an HC-SR04 ultrasonic sensor, runs a sensor-fusion Finite State Machine (FSM), updates an SSD1306 OLED HUD, drives multi-tone buzzer alerts, and hosts a live web dashboard on `http://192.168.4.1`.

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
