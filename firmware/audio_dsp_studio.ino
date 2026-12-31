#include <Arduino.h>
#include <SPI.h>
#include <LiquidCrystal.h>
#include <math.h>
#include <string.h>
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include "BluetoothA2DPSink.h"

// =====================================================
// ESP32 UNIFIED AUDIO DSP STUDIO (BT FIX + REC MENU)
// ESP32 DevKit V1 + MCP3201 ADC + MCP4921 DAC
// 8 kHz | 10 DSP Effects | Wi-Fi WAV | Bluetooth A2DP | 5s Rec
// =====================================================

// LCD
LiquidCrystal lcd(16, 4, 25, 26, 32, 33);

// SPI PINS
#define SPI_SCK       18
#define SPI_MISO      19
#define SPI_MOSI      23
#define ADC_CS        5
#define DAC_CS        17

// JOYSTICK
#define JOY_HORZ      34
#define JOY_VERT      35
#define JOY_SELECT    27

#define JOY_LEFT_THRESHOLD  1200
#define JOY_RIGHT_THRESHOLD 2900
#define JOY_DEBOUNCE_MS     150

// AUDIO
#define SAMPLE_RATE       8000
#define SAMPLE_INTERVAL   125UL
#define RECORD_SECONDS    5
#define TOTAL_SAMPLES     (SAMPLE_RATE * RECORD_SECONDS)
#define ADC_MID           2048
#define DAC_MID           2048

const float PI_VALUE = 3.14159265f;

// 8-bit onboard recording buffer (40 KB RAM)
uint8_t audioBuffer[TOTAL_SAMPLES];

// =====================================================
// WI-FI & WEBSOCKET
// =====================================================
const char* WIFI_SSID = "AGNIPATH-DSP";
const char* WIFI_PASSWORD = "AGNIPATH";

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");

bool wifiServerInitialized = false;
bool wifiActive = false;

volatile bool wifiStreamActive = false;
volatile bool liveModeActive = false;
volatile bool stopAckPending = false;

#define STREAM_PACKET_SAMPLES 256
int16_t streamPacket[STREAM_PACKET_SAMPLES];
volatile int streamPacketCount = 0;

// =====================================================
// BLUETOOTH A2DP
// =====================================================
BluetoothA2DPSink a2dp_sink;

bool btInitialized = false;
volatile bool bluetoothConnected = false;
volatile bool bluetoothPlaying = false;
volatile bool bluetoothModeActive = false;
volatile uint16_t bluetoothSampleRate = 44100;

#define BT_BUFFER_SIZE 2048
#define BT_BUFFER_MASK (BT_BUFFER_SIZE - 1)
int16_t btAudioBuffer[BT_BUFFER_SIZE];
volatile uint32_t btWriteIndex = 0;
volatile uint32_t btReadIndex = 0;

// =====================================================
// MENUS & EFFECTS
// =====================================================
const char* mainMenu[] = {
  "LIVE + WIFI",
  "BLUETOOTH",
  "RECORD (5s)",
  "LIVE (NO WIFI)"
};
const int TOTAL_MAIN_MODES = 4;

const char* effectNames[] = {
  "Normal",
  "High Pass",
  "Robot",
  "Chipmunk",
  "Deep Bass",
  "Siren Mod",
  "Vibrato",
  "Tremolo",
  "Echo",
  "Bit Crush"
};
const int TOTAL_EFFECTS = 10;

int mainSelection = 0;
volatile int effectSelection = 0;

// =====================================================
// DSP VARIABLES
// =====================================================
float lowPassState = 0.0f;
float echoBuffer[1200] = {0};
float vibratoBuffer[256] = {0};
int echoIndex = 0;
int vibratoIndex = 0;
float phase = 0.0f;

// =====================================================
// MOBILE WEB APPLICATION
// =====================================================
const char INDEX_HTML[] PROGMEM = R"HTML(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#101827">
<title>AGNIPATH Audio Studio</title>
<style>
*{box-sizing:border-box}
body{margin:0;padding:20px;background:#101827;color:white;font-family:Arial,sans-serif}
.container{max-width:450px;margin:auto}
h1{text-align:center;color:#42d6b5;margin-bottom:4px}
.subtitle{text-align:center;color:#aab6c7;margin-bottom:20px;font-size:14px}
.card{background:#1e293b;padding:20px;border-radius:15px;margin-bottom:18px}
.status{text-align:center;color:#42d6b5;font-size:15px}
.effect-badge{
  text-align:center;background:#0f172a;color:#38bdf8;
  padding:8px 14px;border-radius:8px;margin-top:10px;
  font-weight:bold;font-size:14px
}
.timer{text-align:center;font-size:42px;margin:18px;font-weight:bold;font-variant-numeric:tabular-nums}
button{width:100%;padding:15px;border:0;border-radius:10px;font-size:15px;font-weight:bold;margin-top:10px;cursor:pointer}
.start{background:#16a085;color:white}
.stop{background:#e74c3c;color:white}
.save{background:#2563eb;color:white}
button:disabled{opacity:.4;cursor:not-allowed}
.info{color:#aab6c7;font-size:13px;line-height:1.6}
.footer{text-align:center;font-size:12px;color:#718096;margin-top:20px}
</style>
</head>
<body>
<div class="container">
<h1>AGNIPATH</h1>
<div class="subtitle">ESP32 UNIFIED AUDIO DSP STUDIO</div>

<div class="card">
 <div class="status" id="connection">Connecting to ESP32...</div>
 <div class="effect-badge" id="effectDisplay">Effect: --</div>
 <p class="info">Wi-Fi: AGNIPATH-DSP | 8 kHz / Mono / 16-bit PCM</p>
</div>

<div class="card">
 <h3>Live Audio Recording</h3>
 <div class="timer" id="timer">00:00</div>
 <div class="status" id="recordStatus">Waiting for recording</div>
 <button class="start" id="startBtn" disabled>START LIVE AUDIO RECORDING</button>
 <button class="stop" id="stopBtn" disabled>STOP LIVE AUDIO RECORDING</button>
 <button class="save" id="saveBtn" disabled>DOWNLOAD WAV</button>
 <p class="info" id="fileInfo">No recording yet</p>
</div>

<div class="card">
 <h3>Controls</h3>
 <p class="info">
  • Push joystick <b>LEFT / RIGHT</b> during Live mode to change DSP effects in real time.<br>
  • Press joystick <b>BUTTON</b> to exit Live mode.<br>
  • Use START/STOP above to record and download WAV.
 </p>
</div>

<div class="footer">AGNIPATH ESP32 AUDIO DSP PROJECT</div>
</div>

<script>
"use strict";
const SAMPLE_RATE=8000;
let socket=null, recording=false, audioChunks=[], sampleCount=0;
let startTime=0, timerInterval=null, reconnectTimer=null, reconnectDelay=1000, wavBlob=null;

const connection=document.getElementById("connection");
const effectDisplay=document.getElementById("effectDisplay");
const recordStatus=document.getElementById("recordStatus");
const timer=document.getElementById("timer");
const fileInfo=document.getElementById("fileInfo");
const startBtn=document.getElementById("startBtn");
const stopBtn=document.getElementById("stopBtn");
const saveBtn=document.getElementById("saveBtn");

function connectESP(){
 if(socket && (socket.readyState===WebSocket.OPEN || socket.readyState===WebSocket.CONNECTING)) return;
 connection.textContent="Connecting to ESP32...";
 socket=new WebSocket("ws://192.168.4.1/ws");
 socket.binaryType="arraybuffer";

 socket.onopen=()=>{
   reconnectDelay=1000;
   connection.textContent="ESP32 CONNECTED";
   startBtn.disabled=false;
 };

 socket.onmessage=(event)=>{
   if(typeof event.data==="string"){
     if(event.data==="READY"){
       connection.textContent="ESP32 CONNECTED";
     } else if(event.data.startsWith("EFFECT:")){
       effectDisplay.textContent="Effect: " + event.data.substring(7);
     } else if(event.data==="RECORDING"){
       recording=true; audioChunks=[]; sampleCount=0; wavBlob=null;
       saveBtn.disabled=true; startBtn.disabled=true; stopBtn.disabled=false;
       startTime=Date.now(); timer.textContent="00:00";
       recordStatus.textContent="RECEIVING LIVE AUDIO";
       fileInfo.textContent="Recording in progress...";
       startTimer();
     } else if(event.data==="STOPPED" || event.data==="LIVESTOP"){
       if(recording){ recording=false; finishRecording(); }
     } else if(event.data==="NOT_LIVE"){
       recording=false; clearInterval(timerInterval);
       recordStatus.textContent="Select LIVE + WIFI on ESP32 first";
       stopBtn.disabled=true; startBtn.disabled=false;
     }
     return;
   }
   if(recording && event.data instanceof ArrayBuffer){
     audioChunks.push(event.data);
     sampleCount+=Math.floor(event.data.byteLength/2);
     fileInfo.textContent=sampleCount.toLocaleString()+" samples received";
   }
 };

 socket.onerror=()=>{ connection.textContent="Connection error"; };
 socket.onclose=()=>{
   connection.textContent="Disconnected - reconnecting...";
   startBtn.disabled=true; stopBtn.disabled=true;
   if(recording){ recording=false; finishRecording(); }
   clearTimeout(reconnectTimer);
   reconnectTimer=setTimeout(connectESP,reconnectDelay);
   reconnectDelay=Math.min(reconnectDelay*2,8000);
 };
}

function startRecording(){
 if(!socket || socket.readyState!==WebSocket.OPEN || recording) return;
 audioChunks=[]; sampleCount=0; wavBlob=null;
 saveBtn.disabled=true; startBtn.disabled=true; stopBtn.disabled=true;
 recordStatus.textContent="Requesting audio from ESP32...";
 socket.send("START");
}

function stopRecording(){
 if(!recording || !socket || socket.readyState!==WebSocket.OPEN) return;
 socket.send("STOP");
 stopBtn.disabled=true; startBtn.disabled=true;
 recordStatus.textContent="Stopping audio stream...";
}

function startTimer(){
 clearInterval(timerInterval);
 timerInterval=setInterval(()=>{
   const elapsed=Math.floor((Date.now()-startTime)/1000);
   timer.textContent=String(Math.floor(elapsed/60)).padStart(2,"0")+":"+String(elapsed%60).padStart(2,"0");
 },250);
}

function finishRecording(){
 clearInterval(timerInterval);
 wavBlob=createWAV(audioChunks);
 if(wavBlob && wavBlob.size>44){
   recordStatus.textContent="Recording ready - download WAV";
   saveBtn.disabled=false;
   fileInfo.textContent=sampleCount.toLocaleString()+" samples | "+formatBytes(wavBlob.size);
 } else {
   recordStatus.textContent="No audio samples received";
   saveBtn.disabled=true;
   fileInfo.textContent="No audio data available";
 }
 startBtn.disabled=!(socket && socket.readyState===WebSocket.OPEN);
 stopBtn.disabled=true;
}

function createWAV(chunks){
 let totalLength=0;
 for(const chunk of chunks) totalLength+=chunk.byteLength;
 if(totalLength===0 || totalLength>0xFFFFFFFF-36) return null;
 const pcm=new Uint8Array(totalLength);
 let offset=0;
 for(const chunk of chunks){ pcm.set(new Uint8Array(chunk),offset); offset+=chunk.byteLength; }
 const buffer=new ArrayBuffer(44+totalLength);
 const view=new DataView(buffer);
 const ws=(pos,str)=>{ for(let i=0;i<str.length;i++) view.setUint8(pos+i,str.charCodeAt(i)); };
 ws(0,"RIFF"); view.setUint32(4,36+totalLength,true); ws(8,"WAVE"); ws(12,"fmt ");
 view.setUint32(16,16,true); view.setUint16(20,1,true); view.setUint16(22,1,true);
 view.setUint32(24,SAMPLE_RATE,true); view.setUint32(28,SAMPLE_RATE*2,true);
 view.setUint16(32,2,true); view.setUint16(34,16,true);
 ws(36,"data"); view.setUint32(40,totalLength,true);
 new Uint8Array(buffer,44).set(pcm);
 return new Blob([buffer],{type:"audio/wav"});
}

function saveRecording(){
 if(!wavBlob) return;
 const url=URL.createObjectURL(wavBlob);
 const link=document.createElement("a");
 link.href=url;
 link.download="AGNIPATH_DSP_"+Date.now()+".wav";
 document.body.appendChild(link); link.click(); link.remove();
 setTimeout(()=>URL.revokeObjectURL(url),60000);
 recordStatus.textContent="WAV download requested";
}

function formatBytes(bytes){
 if(bytes<1024) return bytes+" bytes";
 if(bytes<1024*1024) return (bytes/1024).toFixed(1)+" KB";
 return (bytes/(1024*1024)).toFixed(2)+" MB";
}

startBtn.addEventListener("click",startRecording);
stopBtn.addEventListener("click",stopRecording);
saveBtn.addEventListener("click",saveRecording);
window.addEventListener("beforeunload",()=>{
 if(recording && socket && socket.readyState===WebSocket.OPEN) socket.send("STOP");
});
connectESP();
</script>
</body>
</html>
)HTML";

// =====================================================
// ADC & DAC
// =====================================================
uint16_t readADC() {
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(ADC_CS, LOW);
  uint16_t received = SPI.transfer16(0x0000);
  digitalWrite(ADC_CS, HIGH);
  SPI.endTransaction();
  return (received >> 2) & 0x0FFF;
}

void writeDAC(int value) {
  value = constrain(value, 0, 4095);
  uint16_t command = 0x3000 | value;
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(DAC_CS, LOW);
  SPI.transfer16(command);
  digitalWrite(DAC_CS, HIGH);
  SPI.endTransaction();
}

// =====================================================
// DSP ENGINE (ALL 10 EFFECTS)
// =====================================================
void resetDSP() {
  lowPassState = 0.0f;
  echoIndex = 0;
  vibratoIndex = 0;
  phase = 0.0f;
  memset(echoBuffer, 0, sizeof(echoBuffer));
  memset(vibratoBuffer, 0, sizeof(vibratoBuffer));
}

int16_t processAudio(int16_t input, int effect) {
  float x = input;
  float y = x;
  float modulation = 0.0f;

  switch (effect) {
    case 0: // NORMAL
      y = x;
      break;
    case 1: // HIGH PASS
      lowPassState += 0.08f * (x - lowPassState);
      y = x - lowPassState;
      break;
    case 2: // ROBOT
      y = x * sinf(2.0f * PI_VALUE * 120.0f * phase / SAMPLE_RATE);
      break;
    case 3: // CHIPMUNK
      lowPassState += 0.06f * (x - lowPassState);
      y = x + 0.65f * (x - lowPassState);
      break;
    case 4: // DEEP BASS
      lowPassState += 0.035f * (x - lowPassState);
      y = lowPassState * 1.8f;
      break;
    case 5: // SIREN MOD
      modulation = 0.5f + 0.5f * sinf(2.0f * PI_VALUE * 2.0f * phase / SAMPLE_RATE);
      y = x * modulation * 1.8f;
      break;
    case 6: { // VIBRATO
      vibratoBuffer[vibratoIndex] = x;
      int delaySamples = 40 + (int)(15.0f * sinf(2.0f * PI_VALUE * 5.0f * phase / SAMPLE_RATE));
      int readIndex = (vibratoIndex - delaySamples + 256) % 256;
      y = vibratoBuffer[readIndex];
      vibratoIndex = (vibratoIndex + 1) % 256;
      break;
    }
    case 7: // TREMOLO
      modulation = 0.5f + 0.5f * sinf(2.0f * PI_VALUE * 5.0f * phase / SAMPLE_RATE);
      y = x * modulation * 1.5f;
      break;
    case 8: { // ECHO
      float delayed = echoBuffer[echoIndex];
      y = x + delayed * 0.55f;
      echoBuffer[echoIndex] = x + delayed * 0.35f;
      echoIndex = (echoIndex + 1) % 1200;
      break;
    }
    case 9: // BIT CRUSH
      y = ((int)x / 256) * 256;
      break;
  }

  phase++;
  if (y > 2047.0f) y = 2047.0f;
  if (y < -2048.0f) y = -2048.0f;
  return (int16_t)y;
}

// =====================================================
// JOYSTICK & FEEDBACK BEEPS
// =====================================================
int joystickDirection() {
  int value = analogRead(JOY_HORZ);
  if (value < JOY_LEFT_THRESHOLD) return -1;
  if (value > JOY_RIGHT_THRESHOLD) return 1;
  return 0;
}

void waitForJoystickCenter() {
  while (joystickDirection() != 0) delay(10);
  delay(JOY_DEBOUNCE_MS);
}

bool buttonPressed() {
  static bool previousState = HIGH;
  bool currentState = digitalRead(JOY_SELECT);
  if (previousState == HIGH && currentState == LOW) {
    delay(25);
    if (digitalRead(JOY_SELECT) == LOW) {
      previousState = LOW;
      return true;
    }
  }
  if (currentState == HIGH) previousState = HIGH;
  return false;
}

void waitForButtonRelease() {
  while (digitalRead(JOY_SELECT) == LOW) delay(10);
  delay(50);
}

void feedbackBeep(int frequency, int duration) {
  uint32_t startTime = millis();
  uint32_t nextSample = micros();
  uint32_t sampleNumber = 0;
  while (millis() - startTime < (uint32_t)duration) {
    if ((int32_t)(micros() - nextSample) >= 0) {
      nextSample += SAMPLE_INTERVAL;
      float angle = 2.0f * PI_VALUE * frequency * sampleNumber / SAMPLE_RATE;
      writeDAC(DAC_MID + (int)(450.0f * sinf(angle)));
      sampleNumber++;
    }
  }
  writeDAC(DAC_MID);
}

void navigationBeep() { feedbackBeep(1100, 35); }
void selectionBeep()  { feedbackBeep(1600, 90); }
void exitBeep()       { feedbackBeep(700, 100); }

// =====================================================
// LCD HELPERS
// =====================================================
void showStatus(const char* line1, const char* line2) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(line1);
  lcd.setCursor(0, 1);
  lcd.print(line2);
}

void showMainMenu() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("SELECT MODE:");
  lcd.setCursor(0, 1);
  lcd.print("> ");
  lcd.print(mainMenu[mainSelection]);
}

void showEffectMenu() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("SELECT EFFECT:");
  lcd.setCursor(0, 1);
  lcd.print("> ");
  lcd.print(effectNames[effectSelection]);
}

void selectMainMenu() {
  showMainMenu();
  while (true) {
    int dir = joystickDirection();
    if (dir != 0) {
      mainSelection = (mainSelection + dir + TOTAL_MAIN_MODES) % TOTAL_MAIN_MODES;
      showMainMenu();
      navigationBeep();
      waitForJoystickCenter();
    }
    if (buttonPressed()) {
      waitForButtonRelease();
      selectionBeep();
      break;
    }
    delay(10);
  }
}

void selectEffect() {
  showEffectMenu();
  while (true) {
    int dir = joystickDirection();
    if (dir != 0) {
      effectSelection = (effectSelection + dir + TOTAL_EFFECTS) % TOTAL_EFFECTS;
      showEffectMenu();
      navigationBeep();
      waitForJoystickCenter();
    }
    if (buttonPressed()) {
      waitForButtonRelease();
      selectionBeep();
      break;
    }
    delay(10);
  }
}

void waitForSample(uint32_t &nextSample) {
  nextSample += SAMPLE_INTERVAL;
  while ((int32_t)(micros() - nextSample) < 0) {}
}

// =====================================================
// WI-FI STREAMING HELPERS
// =====================================================
void sendProcessedAudio(int16_t sample) {
  if (!wifiStreamActive || !liveModeActive || ws.count() == 0) return;
  int count = streamPacketCount;
  if (count < STREAM_PACKET_SAMPLES) {
    streamPacket[count] = sample;
    streamPacketCount = count + 1;
  }
  if (streamPacketCount >= STREAM_PACKET_SAMPLES) {
    ws.binaryAll((const char*)streamPacket, sizeof(streamPacket));
    streamPacketCount = 0;
  }
}

void flushStreamPacket() {
  int count = streamPacketCount;
  if (count > 0 && ws.count() > 0) {
    ws.binaryAll((const char*)streamPacket, count * sizeof(int16_t));
  }
  streamPacketCount = 0;
}

void broadcastCurrentEffect() {
  if (wifiActive && ws.count() > 0) {
    String msg = "EFFECT:";
    msg += effectNames[effectSelection];
    ws.textAll(msg);
  }
}

void onWebSocketEvent(
  AsyncWebSocket* serverPtr,
  AsyncWebSocketClient* client,
  AwsEventType type,
  void* arg,
  uint8_t* data,
  size_t len
) {
  (void)serverPtr;
  if (type == WS_EVT_CONNECT) {
    client->text("READY");
    String msg = "EFFECT:";
    msg += effectNames[effectSelection];
    client->text(msg);
  } else if (type == WS_EVT_DISCONNECT) {
    wifiStreamActive = false;
    stopAckPending = false;
  } else if (type == WS_EVT_DATA) {
    AwsFrameInfo* info = (AwsFrameInfo*)arg;
    if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
      if (len == 5 && memcmp(data, "START", 5) == 0) {
        if (liveModeActive && ws.count() > 0) {
          streamPacketCount = 0;
          stopAckPending = false;
          wifiStreamActive = true;
          client->text("RECORDING");
        } else {
          client->text("NOT_LIVE");
        }
      } else if (len == 4 && memcmp(data, "STOP", 4) == 0) {
        wifiStreamActive = false;
        stopAckPending = true;
      }
    }
  }
}

// =====================================================
// RADIO MANAGEMENT (FIXED: end(false) KEEPS BT MEMORY)
// =====================================================
void stopBluetoothRadio() {
  if (btInitialized) {
    a2dp_sink.disconnect();
    a2dp_sink.end(false); // Keep BT controller memory so it can restart later
    btInitialized = false;
    bluetoothConnected = false;
    bluetoothPlaying = false;
    bluetoothModeActive = false;
    delay(300);
  }
}

void stopWiFiRadio() {
  if (wifiActive) {
    wifiStreamActive = false;
    ws.closeAll();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    wifiActive = false;
    delay(300);
  }
}

void startWiFiServer() {
  stopBluetoothRadio();
  if (wifiActive) return;

  showStatus("STARTING WIFI", "AGNIPATH-DSP...");
  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_SSID, WIFI_PASSWORD);
  delay(300);

  if (!wifiServerInitialized) {
    ws.onEvent(onWebSocketEvent);
    server.addHandler(&ws);
    server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
      request->send_P(200, "text/html", INDEX_HTML);
    });
    server.begin();
    wifiServerInitialized = true;
  }
  wifiActive = true;
}

// =====================================================
// BLUETOOTH CALLBACKS & INIT
// =====================================================
void bluetoothConnectionChanged(esp_a2d_connection_state_t state, void *ptr) {
  bluetoothConnected = (state == ESP_A2D_CONNECTION_STATE_CONNECTED);
  if (!bluetoothConnected) bluetoothPlaying = false;
}

void bluetoothAudioStateChanged(esp_a2d_audio_state_t state, void *ptr) {
  bluetoothPlaying = (state == ESP_A2D_AUDIO_STATE_STARTED);
}

void bluetoothSampleRateChanged(uint16_t rate) {
  if (rate > 0) bluetoothSampleRate = rate;
}

void bluetoothAudioCallback(const uint8_t *data, uint32_t length) {
  if (data == nullptr || !bluetoothModeActive) return;
  static uint32_t phaseAccumulator = 0;
  static int32_t sampleSum = 0;
  static uint32_t sampleCount = 0;

  uint16_t inputRate = bluetoothSampleRate ? bluetoothSampleRate : 44100;
  uint32_t frames = length / 4;

  for (uint32_t i = 0; i < frames; i++) {
    int16_t left = (int16_t)((uint16_t)data[i * 4] | ((uint16_t)data[i * 4 + 1] << 8));
    int16_t right = (int16_t)((uint16_t)data[i * 4 + 2] | ((uint16_t)data[i * 4 + 3] << 8));
    int32_t mono = ((int32_t)left + right) / 2;

    sampleSum += mono;
    sampleCount++;
    phaseAccumulator += SAMPLE_RATE;

    if (phaseAccumulator >= inputRate) {
      phaseAccumulator -= inputRate;
      int32_t avg = sampleCount > 0 ? (sampleSum / (int32_t)sampleCount) : mono;
      int16_t outputSample = (int16_t)(avg / 16);

      uint32_t nextWrite = (btWriteIndex + 1) & BT_BUFFER_MASK;
      if (nextWrite != btReadIndex) {
        btAudioBuffer[btWriteIndex] = outputSample;
        btWriteIndex = nextWrite;
      }
      sampleSum = 0;
      sampleCount = 0;
    }
  }
}

void startBluetoothRadio() {
  stopWiFiRadio();
  if (btInitialized) return;

  showStatus("STARTING BT", "AGNIPATH-BT...");
  a2dp_sink.set_stream_reader(bluetoothAudioCallback, false);
  a2dp_sink.set_on_connection_state_changed(bluetoothConnectionChanged);
  a2dp_sink.set_on_audio_state_changed(bluetoothAudioStateChanged);
  a2dp_sink.set_sample_rate_callback(bluetoothSampleRateChanged);
  a2dp_sink.start("AGNIPATH-BT");
  btInitialized = true;
}

// =====================================================
// MODE 1 & 4: LIVE MODE (WITH REAL-TIME EFFECT SWITCHING)
// =====================================================
void runLiveMode(bool useWiFi) {
  if (useWiFi) startWiFiServer();
  resetDSP();

  wifiStreamActive = false;
  stopAckPending = false;
  streamPacketCount = 0;
  liveModeActive = useWiFi;

  showStatus(useWiFi ? "LIVE + WIFI" : "LIVE MODE", effectNames[effectSelection]);
  if (useWiFi) broadcastCurrentEffect();

  uint32_t nextSample = micros();
  uint32_t lastJoyCheck = 0;
  bool joyMoved = false;

  while (true) {
    uint16_t adcValue = readADC();
    int16_t input = (int16_t)adcValue - ADC_MID;
    int16_t processed = processAudio(input, effectSelection);

    writeDAC(DAC_MID + processed);

    if (useWiFi) {
      if (wifiStreamActive) {
        sendProcessedAudio(processed);
      } else {
        if (streamPacketCount > 0) flushStreamPacket();
        if (stopAckPending) {
          stopAckPending = false;
          ws.textAll("STOPPED");
        }
      }
    }

    // Real-time joystick effect switching (non-blocking)
    if (millis() - lastJoyCheck >= 40) {
      lastJoyCheck = millis();
      int dir = joystickDirection();
      if (dir != 0 && !joyMoved) {
        joyMoved = true;
        effectSelection = (effectSelection + dir + TOTAL_EFFECTS) % TOTAL_EFFECTS;
        showStatus(useWiFi ? "LIVE + WIFI" : "LIVE MODE", effectNames[effectSelection]);
        if (useWiFi) broadcastCurrentEffect();
      } else if (dir == 0) {
        joyMoved = false;
      }
    }

    waitForSample(nextSample);

    if (buttonPressed()) {
      waitForButtonRelease();
      if (useWiFi) {
        wifiStreamActive = false;
        flushStreamPacket();
        liveModeActive = false;
        stopAckPending = false;
        ws.textAll("LIVESTOP");
      }
      writeDAC(DAC_MID);
      exitBeep();
      break;
    }
  }

  showStatus("LIVE STOPPED", "Returning...");
  delay(600);
}

// =====================================================
// MODE 2: BLUETOOTH MODE (WITH ALL 10 DSP EFFECTS)
// =====================================================
void runBluetoothMode() {
  startBluetoothRadio();
  resetDSP();
  btReadIndex = btWriteIndex;
  bluetoothModeActive = true;

  showStatus("BT: Waiting...", effectNames[effectSelection]);

  uint32_t nextSample = micros();
  uint32_t lastLCDUpdate = 0;
  uint32_t lastJoyCheck = 0;
  bool joyMoved = false;

  while (true) {
    // Non-blocking LCD update
    if (millis() - lastLCDUpdate >= 500) {
      lastLCDUpdate = millis();
      lcd.setCursor(0, 0);
      if (!bluetoothConnected)      lcd.print("BT: Waiting...  ");
      else if (bluetoothPlaying)    lcd.print("BT: Streaming   ");
      else                          lcd.print("BT: Connected   ");

      lcd.setCursor(0, 1);
      lcd.print("FX: ");
      lcd.print(effectNames[effectSelection]);
      lcd.print("        ");
    }

    // Real-time effect switching via joystick left/right
    if (millis() - lastJoyCheck >= 40) {
      lastJoyCheck = millis();
      int dir = joystickDirection();
      if (dir != 0 && !joyMoved) {
        joyMoved = true;
        effectSelection = (effectSelection + dir + TOTAL_EFFECTS) % TOTAL_EFFECTS;
        resetDSP();
      } else if (dir == 0) {
        joyMoved = false;
      }
    }

    // Output BT audio through DSP engine at 8 kHz
    if ((int32_t)(micros() - nextSample) >= 0) {
      nextSample += SAMPLE_INTERVAL;
      int16_t audioSample = 0;
      if (btReadIndex != btWriteIndex) {
        audioSample = btAudioBuffer[btReadIndex];
        btReadIndex = (btReadIndex + 1) & BT_BUFFER_MASK;
      }
      int16_t processed = processAudio(audioSample, effectSelection);
      writeDAC(DAC_MID + processed);
    }

    if (buttonPressed()) {
      waitForButtonRelease();
      bluetoothModeActive = false;
      writeDAC(DAC_MID);
      btReadIndex = btWriteIndex;
      exitBeep();
      break;
    }

    delayMicroseconds(5);
  }

  showStatus("BT STOPPED", "Returning...");
  delay(600);
}

// =====================================================
// MODE 3: 5-SECOND ONBOARD RECORD & PLAYBACK
// =====================================================
void recordAudio() {
  resetDSP();
  showStatus("RECORDING...", "Please wait 5 sec");
  uint32_t nextSample = micros();
  for (int i = 0; i < TOTAL_SAMPLES; i++) {
    uint16_t adcValue = readADC();
    audioBuffer[i] = (uint8_t)(adcValue >> 4);
    waitForSample(nextSample);
  }
  showStatus("RECORD COMPLETE", "Preparing playback");
  delay(500);
}

void playbackAudio() {
  resetDSP();
  showStatus("PLAYING AUDIO", effectNames[effectSelection]);
  uint32_t nextSample = micros();
  for (int i = 0; i < TOTAL_SAMPLES; i++) {
    uint16_t adcValue = ((uint16_t)audioBuffer[i]) << 4;
    int16_t input = (int16_t)adcValue - ADC_MID;
    int16_t processed = processAudio(input, effectSelection);
    writeDAC(DAC_MID + processed);
    waitForSample(nextSample);
  }
  writeDAC(DAC_MID);
}

int selectRecordActionMenu() {
  const char* options[] = {
    "PLAY AGAIN",
    "CHANGE EFFECT",
    "NEW RECORD",
    "BACK TO MENU"
  };
  const int totalOptions = 4;
  int sel = 0;

  showStatus("AFTER RECORD:", (String("> ") + options[sel]).c_str());

  while (true) {
    int dir = joystickDirection();
    if (dir != 0) {
      sel = (sel + dir + totalOptions) % totalOptions;
      showStatus("AFTER RECORD:", (String("> ") + options[sel]).c_str());
      navigationBeep();
      waitForJoystickCenter();
    }
    if (buttonPressed()) {
      waitForButtonRelease();
      selectionBeep();
      return sel;
    }
    delay(10);
  }
}

void runRecordMode() {
  selectEffect();
  recordAudio();
  playbackAudio();

  while (true) {
    int action = selectRecordActionMenu();
    if (action == 0) {            // PLAY AGAIN
      playbackAudio();
    } else if (action == 1) {     // CHANGE EFFECT & REPLAY
      selectEffect();
      playbackAudio();
    } else if (action == 2) {     // NEW RECORD
      recordAudio();
      playbackAudio();
    } else {                      // BACK TO MENU
      exitBeep();
      break;
    }
  }
}

// =====================================================
// SETUP & LOOP
// =====================================================
void setup() {
  Serial.begin(115200);

  pinMode(ADC_CS, OUTPUT);
  pinMode(DAC_CS, OUTPUT);
  pinMode(JOY_SELECT, INPUT_PULLUP);
  digitalWrite(ADC_CS, HIGH);
  digitalWrite(DAC_CS, HIGH);

  analogReadResolution(12);
  SPI.begin(SPI_SCK, SPI_MISO, SPI_MOSI);

  lcd.begin(16, 2);
  showStatus("ESP32 AUDIO DSP", "UNIFIED STUDIO");
  writeDAC(DAC_MID);
  delay(1200);

  showStatus("SYSTEM READY", "Select a mode");
  delay(800);
}

void loop() {
  selectMainMenu();

  if (mainSelection == 0) {       // LIVE + WIFI
    selectEffect();
    runLiveMode(true);
  }
  else if (mainSelection == 1) {  // BLUETOOTH
    runBluetoothMode();
  }
  else if (mainSelection == 2) {  // RECORD (5s)
    runRecordMode();
  }
  else if (mainSelection == 3) {  // LIVE (NO WIFI)
    selectEffect();
    runLiveMode(false);
  }

  showStatus("RETURNING MENU", "Please wait");
  delay(400);
}