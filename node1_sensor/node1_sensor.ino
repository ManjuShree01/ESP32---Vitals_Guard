#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <math.h>

// ESP32 #2 (Main Hub) MAC Address: 00:70:07:17:d3:b4
uint8_t receiverMac[] = {0x00, 0x70, 0x07, 0x17, 0xD3, 0xB4};

#define PULSE_PIN          34
#define WIFI_CHANNEL       1
#define SAMPLE_INTERVAL_MS 5     // ~200 Hz sampling rate
#define SEND_INTERVAL_MS   250   // 4 packets per second to ESP32 #2
#define FILTER_SIZE        8     // Moving-average smoothing window
#define BEAT_THRESHOLD     120   // Tune lower (e.g., 70-90) if pulse isn't triggering
#define BEAT_HYSTERESIS    40

// Must match ESP32 #2's VitalsPacket struct identically
typedef struct __attribute__((packed)) {
  uint32_t seq;
  float bpm;
  float hrv;
  uint8_t sensorOk;
} VitalsPacket;

VitalsPacket pkt = {0, 72.0f, 20.0f, 0};

// Moving-average filter state
int samples[FILTER_SIZE] = {0};
int sampleIdx = 0;
long sampleSum = 0;

// Adaptive pulse detection state
float dynamicBaseline = 2048.0f;
bool pulseHigh = false;
unsigned long lastBeatTime = 0;
unsigned long lastSampleTime = 0;
unsigned long lastSendTime = 0;
float smoothBpm = 72.0f;
float lastIbi = 800.0f;

int lastRaw = 0;
int lastFiltered = 0;

void setup() {
  Serial.begin(115200);
  delay(300);

  // Configure ADC (12-bit: 0 - 4095)
  pinMode(PULSE_PIN, INPUT);
  analogReadResolution(12);

  // Initialize filter and baseline from the first sensor reading
  int initialRaw = analogRead(PULSE_PIN);
  for (int i = 0; i < FILTER_SIZE; i++) {
    samples[i] = initialRaw;
  }
  sampleSum = (long)initialRaw * FILTER_SIZE;
  dynamicBaseline = (float)initialRaw;
  lastRaw = initialRaw;
  lastFiltered = initialRaw;

  // Put ESP32 #1 in STA mode and lock onto ESP32 #2's Wi-Fi channel
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);

  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);

  Serial.print("ESP32 #1 Local MAC: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("ERROR: ESP-NOW init failed!");
    return;
  }

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, receiverMac, 6);
  peerInfo.channel = WIFI_CHANNEL;
  peerInfo.ifidx = WIFI_IF_STA;
  peerInfo.encrypt = false;

  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("ERROR: Failed to add ESP32 #2 peer!");
    return;
  }

  Serial.println("ESP-NOW Ready! Streaming heart rate to 00:70:07:17:D3:B4 (CH 1)");
}

void loop() {
  unsigned long now = millis();

  // 1. Sample pulse sensor (~200 Hz, non-blocking)
  if (now - lastSampleTime >= SAMPLE_INTERVAL_MS) {
    lastSampleTime = now;

    lastRaw = analogRead(PULSE_PIN);

    // 8-sample moving-average filter to smooth electrical noise
    sampleSum -= samples[sampleIdx];
    samples[sampleIdx] = lastRaw;
    sampleSum += lastRaw;
    sampleIdx = (sampleIdx + 1) % FILTER_SIZE;
    lastFiltered = (int)(sampleSum / FILTER_SIZE);

    // Slowly track resting DC baseline of the pulse sensor
    dynamicBaseline = (dynamicBaseline * 0.98f) + ((float)lastFiltered * 0.02f);

    // Detect rising edge of a heartbeat above adaptive baseline
    if (!pulseHigh &&
        lastFiltered > (dynamicBaseline + BEAT_THRESHOLD) &&
        (now - lastBeatTime) > 350UL) {
      pulseHigh = true;
      unsigned long ibi = now - lastBeatTime;
      lastBeatTime = now;

      if (ibi >= 350UL && ibi <= 1500UL) {
        float instantBpm = 60000.0f / (float)ibi;
        if (instantBpm >= 45.0f && instantBpm <= 165.0f) {
          smoothBpm = (smoothBpm * 0.75f) + (instantBpm * 0.25f);
          float ibiDiff = fabsf((float)ibi - lastIbi);
          pkt.hrv = (pkt.hrv * 0.7f) + ((ibiDiff * 0.2f) * 0.3f);
          lastIbi = (float)ibi;
        }
      }
    } else if (lastFiltered < (dynamicBaseline + BEAT_HYSTERESIS)) {
      pulseHigh = false;
    }
  }

  // 2. Transmit telemetry packet to ESP32 #2 every 250 ms
  if (now - lastSendTime >= SEND_INTERVAL_MS) {
    lastSendTime = now;

    pkt.seq++;
    pkt.bpm = smoothBpm;
    pkt.sensorOk = (lastFiltered > 150 && lastFiltered < 3950) ? 1 : 0;

    esp_err_t res = esp_now_send(receiverMac, (uint8_t *)&pkt, sizeof(pkt));

    Serial.printf("Seq:%lu | Raw:%d | Filt:%d | BPM:%.1f | HRV:%.1f | Ok:%u | TX:%s\n",
                  (unsigned long)pkt.seq,
                  lastRaw,
                  lastFiltered,
                  pkt.bpm,
                  pkt.hrv,
                  pkt.sensorOk,
                  (res == ESP_OK) ? "OK" : "ERR");
  }
}
