#include <WiFi.h>
#include <esp_now.h>
#include <esp_idf_version.h>
#include <WebServer.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// Pin definitions matching your final wiring
#define TRIG_PIN     5
#define ECHO_PIN     18
#define BUZZER_PIN   23
#define WIFI_CHANNEL 1

Adafruit_SSD1306 display(128, 64, &Wire, -1);
WebServer server(80);

// 8x8 Heart Icons for OLED animation
static const unsigned char PROGMEM HEART_BIG[] = {
  0x00, 0x66, 0xFF, 0xFF, 0xFF, 0x7E, 0x3C, 0x18
};
static const unsigned char PROGMEM HEART_SMALL[] = {
  0x00, 0x00, 0x24, 0x7E, 0x7E, 0x3C, 0x18, 0x00
};

typedef struct __attribute__((packed)) {
  uint32_t seq;
  float bpm;
  float hrv;
  uint8_t sensorOk;
} VitalsPacket;

VitalsPacket rxPkt = {0, 0.0, 0.0, 0};
volatile unsigned long lastPacketTime = 0;

// System state & telemetry variables
float baseBpm = 72.0, baseDist = 45.0;
float currentDist = 50.0, prevDist = 50.0;
bool isCalibrating = true, alarmMuted = false, heartToggle = false;
int calibCount = 0, gestureTicks = 0, ttfSeconds = -1;
float calibBpmSum = 0.0, calibDistSum = 0.0;
unsigned long focusedTicks = 0, totalTicks = 1;
String sysState = "CALIBRATING";

// Modern 100% Offline Web Dashboard (stored in Flash)
const char DASHBOARD_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>VitalsGuard Telemetry</title>
<style>
  :root{
    --bg:#070b14;--card:#111827;--border:#1f2937;--text:#f3f4f6;--muted:#9ca3af;
    --cyan:#38bdf8;--rose:#fb7185;--emerald:#10b981;--amber:#f59e0b;--red:#ef4444;
  }
  *{box-sizing:border-box;margin:0;padding:0}
  body{font-family:system-ui,-apple-system,sans-serif;background:var(--bg);color:var(--text);padding:14px;min-height:100vh}
  .wrap{max-width:860px;margin:0 auto}
  header{display:flex;justify-content:space-between;align-items:center;margin-bottom:14px;flex-wrap:wrap;gap:10px}
  .brand{display:flex;align-items:center;gap:10px}
  .logo{width:34px;height:34px;border-radius:10px;background:linear-gradient(135deg,#0ea5e9,#6366f1);display:grid;place-items:center;font-weight:800;font-size:18px}
  h1{font-size:1.15rem;letter-spacing:.3px}
  .sub{font-size:.78rem;color:var(--muted)}
  .pill{display:flex;align-items:center;gap:6px;background:var(--card);border:1px solid var(--border);padding:6px 12px;border-radius:999px;font-size:.78rem}
  .dot{width:8px;height:8px;border-radius:50%;background:var(--emerald);box-shadow:0 0 8px var(--emerald)}
  .dot.off{background:var(--red);box-shadow:0 0 8px var(--red)}

  .banner{border-radius:14px;padding:16px 18px;margin-bottom:14px;display:flex;justify-content:space-between;align-items:center;flex-wrap:wrap;gap:12px;border:1px solid var(--border);background:linear-gradient(90deg,#111827,#172033);transition:.3s}
  .banner.focused{border-color:#065f46;background:linear-gradient(90deg,#064e3b55,#111827)}
  .banner.slouch{border-color:#92400e;background:linear-gradient(90deg,#78350f55,#111827)}
  .banner.stress{border-color:#c2410c;background:linear-gradient(90deg,#9a341255,#111827)}
  .banner.fatigue{border-color:#b91c1c;background:linear-gradient(90deg,#7f1d1d88,#111827);animation:pulseAlert 1s infinite}
  .banner.cal{border-color:#0369a1;background:linear-gradient(90deg,#0c4a6e66,#111827)}
  @keyframes pulseAlert{0%,100%{box-shadow:0 0 0 0 rgba(239,68,68,.45)}50%{box-shadow:0 0 22px 2px rgba(239,68,68,.45)}}
  .st-title{font-size:1.45rem;font-weight:800;letter-spacing:.5px}
  .st-sub{font-size:.8rem;color:var(--muted);margin-top:2px}

  .btns{display:flex;gap:8px;flex-wrap:wrap}
  button{background:#1f2937;color:var(--text);border:1px solid #374151;padding:8px 13px;border-radius:9px;font-weight:600;font-size:.82rem;cursor:pointer;transition:.2s}
  button:hover{background:#374151;transform:translateY(-1px)}
  button.primary{background:var(--cyan);color:#070b14;border-color:var(--cyan)}
  button.muted{background:#7f1d1d;border-color:#ef4444;color:#fecaca}

  .grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(185px,1fr));gap:12px;margin-bottom:14px}
  .card{background:var(--card);border:1px solid var(--border);border-radius:14px;padding:15px;position:relative;overflow:hidden}
  .label{font-size:.76rem;color:var(--muted);text-transform:uppercase;letter-spacing:.6px;display:flex;justify-content:space-between;align-items:center}
  .big{font-size:2.1rem;font-weight:800;margin:6px 0 2px;font-variant-numeric:tabular-nums}
  .unit{font-size:.8rem;color:var(--muted);font-weight:500}
  .heart{color:var(--rose);font-size:1.1rem;display:inline-block;animation:beat 1s infinite}
  @keyframes beat{0%,100%{transform:scale(1)}25%{transform:scale(1.28)}}

  .bar-bg{height:8px;background:#1f2937;border-radius:99px;margin-top:10px;overflow:hidden}
  .bar-fill{height:100%;width:50%;border-radius:99px;background:linear-gradient(90deg,var(--red),var(--amber),var(--emerald));transition:width .3s}

  .ring-wrap{display:flex;align-items:center;gap:14px;margin-top:6px}
  svg.ring{width:64px;height:64px;transform:rotate(-90deg)}
  circle{fill:none;stroke-width:7}
  .bg-c{stroke:#1f2937}
  .fg-c{stroke:var(--emerald);stroke-linecap:round;stroke-dasharray:163.36;stroke-dashoffset:0;transition:stroke-dashoffset .4s}

  .panel{background:var(--card);border:1px solid var(--border);border-radius:14px;padding:15px;margin-bottom:14px}
  .panel-head{display:flex;justify-content:space-between;align-items:center;margin-bottom:10px;font-size:.85rem;font-weight:600}
  .legend{display:flex;gap:12px;font-size:.75rem;color:var(--muted)}
  .lg-dot{display:inline-block;width:9px;height:9px;border-radius:50%;margin-right:4px}
  canvas{width:100%;height:175px;display:block;border-radius:8px;background:#0b1120}

  .log{max-height:125px;overflow-y:auto;font-family:ui-monospace,monospace;font-size:.78rem;color:#cbd5e1;display:flex;flex-direction:column;gap:5px}
  .log-row{display:flex;justify-content:space-between;background:#0b1120;padding:6px 10px;border-radius:7px;border-left:3px solid var(--cyan)}
</style>
</head>
<body>
<div class="wrap">
  <header>
    <div class="brand">
      <div class="logo">V</div>
      <div>
        <h1>VitalsGuard Sentinel</h1>
        <div class="sub">Dual-ESP32 ESP-NOW Biometric &amp; Posture Hub</div>
      </div>
    </div>
    <div class="pill">
      <span class="dot" id="linkDot"></span>
      <span id="linkText">ESP-NOW: LIVE</span>
      <span style="color:#4b5563">|</span>
      <span id="pktSeq">PKT #0</span>
    </div>
  </header>

  <div class="banner cal" id="banner">
    <div>
      <div class="st-title" id="stateText">CALIBRATING</div>
      <div class="st-sub" id="stateSub">Learning personal resting BPM and posture baseline...</div>
    </div>
    <div class="btns">
      <button id="muteBtn" onclick="toggleMute()">Mute Alarm</button>
      <button onclick="fetch('/recal')">Recalibrate</button>
      <button class="primary" onclick="exportCSV()">Export CSV</button>
    </div>
  </div>

  <div class="grid">
    <div class="card">
      <div class="label">Heart Rate <span class="heart" id="heartIcon">&#10084;</span></div>
      <div class="big" style="color:var(--rose)"><span id="bpm">--</span> <span class="unit">BPM</span></div>
      <div class="sub">Base: <span id="baseBpm">--</span> | HRV: <span id="hrv">--</span></div>
    </div>

    <div class="card">
      <div class="label">Posture Distance <span>HC-SR04</span></div>
      <div class="big" style="color:var(--cyan)"><span id="dist">--</span> <span class="unit">cm</span></div>
      <div class="bar-bg"><div class="bar-fill" id="distBar"></div></div>
    </div>

    <div class="card">
      <div class="label">Predictive TTF <span>Microsleep</span></div>
      <div class="big" id="ttf" style="color:var(--amber)">SAFE</div>
      <div class="sub">Head-drop velocity tracker</div>
    </div>

    <div class="card">
      <div class="label">Focus Efficiency <span>Session</span></div>
      <div class="ring-wrap">
        <svg class="ring" viewBox="0 0 60 60">
          <circle class="bg-c" cx="30" cy="30" r="26"></circle>
          <circle class="fg-c" id="focusRing" cx="30" cy="30" r="26"></circle>
        </svg>
        <div>
          <div class="big" style="font-size:1.7rem;margin:0" id="focusPct">100%</div>
          <div class="sub">Upright &amp; Calm</div>
        </div>
      </div>
    </div>
  </div>

  <div class="panel">
    <div class="panel-head">
      <span>Live Telemetry Waveform</span>
      <div class="legend">
        <span><i class="lg-dot" style="background:var(--rose)"></i>BPM (40-150)</span>
        <span><i class="lg-dot" style="background:var(--cyan)"></i>Distance (0-100cm)</span>
      </div>
    </div>
    <canvas id="chart" width="800" height="175"></canvas>
  </div>

  <div class="panel">
    <div class="panel-head">
      <span>Event Timeline</span>
      <button style="padding:4px 9px;font-size:.72rem" onclick="clearLog()">Clear</button>
    </div>
    <div class="log" id="eventLog"></div>
  </div>
</div>

<script>
const bpmHist = Array(60).fill(72);
const distHist = Array(60).fill(45);
let csvRows = ["Time,BPM,HRV,Distance_cm,TTF_s,Focus_Pct,State"];
let lastLoggedState = "";

function toggleMute(){ fetch('/mute'); }
function clearLog(){ document.getElementById('eventLog').innerHTML = ''; }

function addEvent(st, bpm, dist){
  const el = document.getElementById('eventLog');
  const row = document.createElement('div');
  row.className = 'log-row';
  row.innerHTML = `<span><b>${st}</b> — BPM ${bpm.toFixed(0)}, Dist ${dist.toFixed(0)}cm</span><span>${new Date().toLocaleTimeString()}</span>`;
  el.prepend(row);
  if(el.children.length > 25) el.removeChild(el.lastChild);
}

function drawChart(){
  const c = document.getElementById('chart');
  const ctx = c.getContext('2d');
  const w = c.width, h = c.height;
  ctx.clearRect(0,0,w,h);

  // Grid lines
  ctx.strokeStyle = '#1e293b';
  ctx.lineWidth = 1;
  for(let i=1;i<4;i++){
    let y = (h/4)*i;
    ctx.beginPath(); ctx.moveTo(0,y); ctx.lineTo(w,y); ctx.stroke();
  }

  const plot = (arr, min, max, color) => {
    ctx.strokeStyle = color;
    ctx.lineWidth = 2.5;
    ctx.beginPath();
    arr.forEach((v, idx)=>{
      const x = (idx / (arr.length-1)) * w;
      const clamped = Math.max(min, Math.min(max, v));
      const y = h - ((clamped - min) / (max - min)) * (h - 20) - 10;
      if(idx===0) ctx.moveTo(x,y); else ctx.lineTo(x,y);
    });
    ctx.stroke();
  };
  plot(distHist, 0, 100, '#38bdf8');
  plot(bpmHist, 40, 150, '#fb7185');
}

setInterval(()=>{
  fetch('/data').then(r=>r.json()).then(d=>{
    document.getElementById('bpm').innerText = d.bpm.toFixed(0);
    document.getElementById('baseBpm').innerText = d.baseBpm.toFixed(0);
    document.getElementById('hrv').innerText = d.hrv.toFixed(1);
    document.getElementById('dist').innerText = d.dist.toFixed(1);
    document.getElementById('pktSeq').innerText = 'PKT #' + d.seq;

    const dot = document.getElementById('linkDot');
    const ltxt = document.getElementById('linkText');
    if(d.link){ dot.className='dot'; ltxt.innerText='ESP-NOW: LIVE'; }
    else { dot.className='dot off'; ltxt.innerText='ESP-NOW: LOST'; }

    // Posture bar (0-80cm mapped to 0-100%)
    document.getElementById('distBar').style.width = Math.min(100, Math.max(5, (d.dist/80)*100)) + '%';

    // TTF
    const ttfEl = document.getElementById('ttf');
    ttfEl.innerText = d.ttf >= 0 ? d.ttf + 's' : 'SAFE';
    ttfEl.style.color = d.ttf >= 0 ? 'var(--red)' : 'var(--emerald)';

    // Focus SVG ring
    document.getElementById('focusPct').innerText = d.focus + '%';
    const offset = 163.36 - (163.36 * d.focus / 100);
    document.getElementById('focusRing').style.strokeDashoffset = offset;

    // Mute button state
    const mBtn = document.getElementById('muteBtn');
    mBtn.innerText = d.mute ? 'Unmute Alarm' : 'Mute Alarm';
    mBtn.className = d.mute ? 'muted' : '';

    // Banner styling
    const ban = document.getElementById('banner');
    const stText = document.getElementById('stateText');
    const stSub = document.getElementById('stateSub');
    stText.innerText = d.state + (d.mute ? ' (MUTED)' : '');
    let cls = 'banner ';
    if(d.state==='FOCUSED'){ cls+='focused'; stSub.innerText='Optimal posture and calm autonomic baseline.'; }
    else if(d.state==='SLOUCHING'){ cls+='slouch'; stSub.innerText='Leaning too close — sit upright to reset posture.'; }
    else if(d.state==='STRESS'){ cls+='stress'; stSub.innerText='Elevated heart rate + forward lean detected.'; }
    else if(d.state==='FATIGUE!'){ cls+='fatigue'; stSub.innerText='Microsleep / head-drop alert! Hold hand <12cm to mute.'; }
    else if(d.state==='CALIBRATING'){ cls+='cal'; stSub.innerText='Sampling resting BPM & seating distance (10s)...'; }
    else { cls+='slouch'; stSub.innerText='Check wearable sensor placement or Node 1 power.'; }
    ban.className = cls;

    if(d.state !== lastLoggedState){
      addEvent(d.state, d.bpm, d.dist);
      lastLoggedState = d.state;
    }

    bpmHist.push(d.bpm); bpmHist.shift();
    distHist.push(d.dist); distHist.shift();
    drawChart();

    csvRows.push([new Date().toLocaleTimeString(), d.bpm.toFixed(1), d.hrv.toFixed(1), d.dist.toFixed(1), d.ttf, d.focus, d.state].join(','));
    if(csvRows.length > 600) csvRows.splice(1, 1);
  }).catch(()=>{});
}, 400);

function exportCSV(){
  const a = document.createElement('a');
  a.href = 'data:text/csv;charset=utf-8,' + encodeURIComponent(csvRows.join('\n'));
  a.download = 'vitalsguard_telemetry.csv';
  a.click();
}
</script>
</body>
</html>
)rawliteral";

// Auto-compatible ESP-NOW callback for ESP32 Core v2.x & v3.x
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
void onDataRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
#else
void onDataRecv(const uint8_t *mac, const uint8_t *data, int len) {
#endif
  if (len == sizeof(VitalsPacket)) {
    memcpy(&rxPkt, data, sizeof(VitalsPacket));
    lastPacketTime = millis();
  }
}

float readDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  long duration = pulseIn(ECHO_PIN, HIGH, 25000);
  if (duration == 0) return 99.0;
  return (duration * 0.0343) / 2.0;
}

void drawOledUI(bool linkLost) {
  display.clearDisplay();

  // Top inverted status bar
  display.fillRect(0, 0, 128, 14, SSD1306_WHITE);
  display.setTextColor(SSD1306_BLACK);
  display.setTextSize(1);
  display.setCursor(4, 3);
  display.print(sysState);
  if (alarmMuted) display.print(" [M]");

  // Wireless link dot on top-right
  if (!linkLost) display.fillCircle(121, 7, 3, SSD1306_BLACK);
  else display.drawCircle(121, 7, 3, SSD1306_BLACK);

  // Main body
  display.setTextColor(SSD1306_WHITE);
  display.drawBitmap(4, 22, heartToggle ? HEART_BIG : HEART_SMALL, 8, 8, SSD1306_WHITE);
  display.setTextSize(2);
  display.setCursor(16, 19);
  display.printf("%.0f", rxPkt.bpm);

  display.setTextSize(1);
  display.setCursor(16, 37);
  display.printf("BASE:%.0f", baseBpm);

  // Vertical divider
  display.drawLine(68, 17, 68, 46, SSD1306_WHITE);

  // Right column: Distance & TTF
  display.setCursor(74, 20);
  display.printf("DIST:%2.0fcm", currentDist);
  display.setCursor(74, 32);
  if (ttfSeconds >= 0) display.printf("TTF :%2ds!", ttfSeconds);
  else display.print("TTF :SAFE");

  // Bottom dynamic progress / posture bar
  display.drawRect(2, 52, 124, 10, SSD1306_WHITE);
  if (isCalibrating) {
    int w = map(calibCount, 0, 50, 0, 120);
    display.fillRect(4, 54, w, 6, SSD1306_WHITE);
  } else if (gestureTicks > 0) {
    int w = map(min(gestureTicks, 8), 0, 8, 0, 120);
    display.fillRect(4, 54, w, 6, SSD1306_WHITE);
  } else {
    int w = map(constrain((int)currentDist, 0, 80), 0, 80, 0, 120);
    display.fillRect(4, 54, w, 6, SSD1306_WHITE);
  }

  display.display();
}

void setup() {
  Serial.begin(115200);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  Wire.begin(21, 22);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED init failed! Check SDA=21, SCL=22.");
  }
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(14, 26);
  display.println("VitalsGuard Boot...");
  display.display();

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP("VitalsGuard-Hub", "12345678", WIFI_CHANNEL);

  if (esp_now_init() == ESP_OK) {
    esp_now_register_recv_cb(onDataRecv);
  }

  server.on("/", []() {
    server.send_P(200, "text/html", DASHBOARD_HTML);
  });

  server.on("/data", []() {
    bool linkOk = (millis() - lastPacketTime <= 2500);
    int focusPct = (int)((focusedTicks * 100UL) / totalTicks);
    String json = "{";
    json += "\"bpm\":" + String(rxPkt.bpm, 1);
    json += ",\"baseBpm\":" + String(baseBpm, 1);
    json += ",\"hrv\":" + String(rxPkt.hrv, 1);
    json += ",\"dist\":" + String(currentDist, 1);
    json += ",\"ttf\":" + String(ttfSeconds);
    json += ",\"focus\":" + String(focusPct);
    json += ",\"seq\":" + String(rxPkt.seq);
    json += ",\"link\":" + String(linkOk ? "true" : "false");
    json += ",\"mute\":" + String(alarmMuted ? "true" : "false");
    json += ",\"state\":\"" + sysState + "\"}";
    server.send(200, "application/json", json);
  });

  server.on("/mute", []() {
    alarmMuted = !alarmMuted;
    server.send(200, "text/plain", "OK");
  });

  server.on("/recal", []() {
    isCalibrating = true;
    calibCount = 0;
    calibBpmSum = 0.0;
    calibDistSum = 0.0;
    server.send(200, "text/plain", "OK");
  });

  server.begin();
}

unsigned long lastTick = 0;

void loop() {
  server.handleClient();

  if (millis() - lastTick < 200) return;
  lastTick = millis();
  heartToggle = !heartToggle;

  prevDist = currentDist;
  currentDist = readDistanceCm();
  bool linkLost = (millis() - lastPacketTime > 2500);

  if (isCalibrating) {
    sysState = "CALIBRATING";
    calibBpmSum += (rxPkt.bpm > 40 ? rxPkt.bpm : 72.0);
    calibDistSum += currentDist;
    calibCount++;
    if (calibCount >= 50) {
      baseBpm = calibBpmSum / 50.0;
      baseDist = calibDistSum / 50.0;
      isCalibrating = false;
      tone(BUZZER_PIN, 2000, 150);
    }
  } else {
    // Touchless Gesture Control (<12 cm hold for ~1.5s)
    if (currentDist > 2.0 && currentDist < 12.0) {
      gestureTicks++;
      if (gestureTicks == 8) {
        if (sysState == "FATIGUE!" || sysState == "STRESS" || sysState == "SLOUCHING") {
          alarmMuted = !alarmMuted;
        } else {
          isCalibrating = true;
          calibCount = 0;
          calibBpmSum = 0.0;
          calibDistSum = 0.0;
        }
        tone(BUZZER_PIN, 2200, 100);
      }
    } else {
      gestureTicks = 0;
    }

    // Predictive Time-to-Fatigue (TTF)
    float dropRate = prevDist - currentDist;
    if (dropRate > 0.5 && currentDist > 20.0) {
      int sec = (int)((currentDist - 20.0) / (dropRate * 5.0));
      ttfSeconds = (sec > 99) ? 99 : sec;
    } else {
      ttfSeconds = -1;
    }

    // Sensor Fusion Finite State Machine
    totalTicks++;
    if (linkLost) {
      sysState = "LINK LOST";
    } else if (rxPkt.sensorOk == 0) {
      sysState = "SENSOR OFF";
    } else if (currentDist < 20.0 && rxPkt.bpm < (baseBpm - 5.0)) {
      sysState = "FATIGUE!";
    } else if (currentDist < (baseDist - 10.0) && rxPkt.bpm > (baseBpm + 10.0)) {
      sysState = "STRESS";
    } else if (currentDist < (baseDist - 10.0)) {
      sysState = "SLOUCHING";
    } else {
      sysState = "FOCUSED";
      alarmMuted = false;
      focusedTicks++;
    }

    // Multi-Tone Buzzer Output
    if (!alarmMuted && sysState == "FATIGUE!") {
      tone(BUZZER_PIN, 2600, 150);
    } else if (!alarmMuted && sysState == "STRESS") {
      tone(BUZZER_PIN, 1400, 80);
    } else {
      noTone(BUZZER_PIN);
    }
  }

  drawOledUI(linkLost);
}
