# ESP32-Based Real-Time Audio Signal Processing & Voice Modulation Studio

**B.Tech Final Year Project — Department of Electrical and Electronics Engineering**

A standalone, custom PCB-based embedded Digital Signal Processing (DSP) system built around the **ESP32 DevKit V1**. The device captures analog audio, performs real-time filtering and voice modulation at an **8 kHz sampling rate**, supports onboard recording and playback, and integrates wireless streaming over **Wi-Fi (WebSockets)** and **Bluetooth (A2DP)**.

![PCB Layout](images/pcb_layout.png)

---

## 📌 Problem Statement & Objective

Real-time audio processing typically relies on dedicated desktop software or expensive DSP development boards. The objective of this final year project is to design, fabricate, and program a **compact, low-cost, standalone hardware studio** capable of:
* Performing real-time analog-to-digital conversion, DSP manipulation, and digital-to-analog output on a microcontroller.
* Eliminating messy breadboard wiring and reducing analog noise through a custom-designed **KiCad PCB**.
* Providing an intuitive physical interface (16x2 LCD + Joystick) alongside modern wireless connectivity for mobile audio streaming and WAV recording.

---

## ✨ Key Features & Operating Modes

### 1. Operating Modes
* **LIVE + WIFI:** Real-time microphone DSP processing with a built-in Wi-Fi Access Point (`AGNIPATH-DSP`) hosting a web interface for WebSocket WAV recording, phone mic-to-speaker streaming, and targeted volume boosting.
* **BLUETOOTH:** Functions as a Bluetooth A2DP audio sink (`AGNIPATH-BT`) for wireless audio playback through the onboard amplifier.
* **RECORD:** 5-second onboard audio recording and playback featuring **Play Again**, **New**, and **Back** menu controls.
* **LIVE (NO WIFI):** Standalone offline DSP mode for low-latency processing without wireless overhead.

### 2. Real-Time DSP Effects (10 Modes @ 8 kHz)
| # | Effect | Description |
| :--- | :--- | :--- |
| 1 | **Normal** | Clean pass-through with soft noise reduction |
| 2 | **High Pass** | Filters out low-frequency rumble and DC drift |
| 3 | **Robot** | Ring modulation / carrier-based robotic voice effect |
| 4 | **Chipmunk** | Pitch-shifted high-frequency voice modulation |
| 5 | **Deep Bass** | Low-frequency emphasis and vocal deepening |
| 6 | **Siren Mod** | Frequency-swept modulation effect |
| 7 | **Vibrato** | Periodic pitch modulation |
| 8 | **Tremolo** | Periodic amplitude modulation |
| 9 | **Echo** | Circular buffer-based delay and feedback |
| 10 | **Bit Crush** | Reduced bit-depth quantization for lo-fi distortion |

---

## 🏗️ System Architecture

```text
[ MAX9814 Mic Amp (J6) ] ──► [ MCP3201 12-bit ADC (U2) ] ──(SPI)──► [ ESP32 DevKit V1 (U1) ]
                                                                           │       │
[ Analog Joystick (J3) ] ──────────────────────────────────────────────────┘       │ (SPI)
[ 16x2 LCD Panel (J4)  ] ◄─────────────────────────────────────────────────────────┤
[ Wi-Fi / BT Antenna   ] ◄──► Mobile Phone / Web Browser                           ▼
                                                                    [ MCP4921 12-bit DAC (U3) ]
                                                                                   │
                                                                                   ▼
                                                                    [ PAM8403 Audio Amp (J8) ] ──► Speaker
```

---

## 🛠️ Hardware Design & Bill of Materials (BOM)

The custom PCB was designed in **KiCad** using through-hole (THT) components for straightforward soldering, testing, and modular component replacement.

| Designator | Component | Purpose / Interface |
| :--- | :--- | :--- |
| **U1** | ESP32 DevKit V1 (30-pin) | Main dual-core microcontroller (DSP, SPI, Wi-Fi, BT) |
| **U2** | MCP3201 | External 12-bit SPI Analog-to-Digital Converter (ADC) |
| **U3** | MCP4921 | External 12-bit SPI Digital-to-Analog Converter (DAC) |
| **J4** | 16x2 LCD Panel | 1x16 vertical pin header (2.54mm pitch) for UI display |
| **J3** | Analog Joystick Module | 5-pin header (`GND`, `3.3V`, `X`, `Y`, `SW`) for menu navigation |
| **J6** | MAX9814 Mic Module | Electret microphone amplifier with AGC (`GND`, `3.3V`, `OUT`) |
| **J8** | PAM8403 Amplifier | 3W stereo Class-D audio amplifier (`GND`, `+5V`, `L IN`, `GND`, `R IN`) |
| **J5** | Power Input Header | External `+5V` and `GND` supply |
| **J1, J2** | Expansion Rails | Extra `GND` (J1) and `3.3V` (J2) pins for debugging/expansion |
| **C** | Decoupling Capacitors | `100nF` & `1µF` ceramic capacitors, `10µF` bulk capacitor |

---

## 📂 Repository Structure

```text
ESP32-Audio-DSP-Studio/
├── README.md                  # Project documentation
├── firmware/
│   └── audio_dsp_studio.ino   # Unified ESP32 Arduino sketch
├── hardware/
│   ├── kicad/                 # Source KiCad project (.kicad_pro, .kicad_sch, .kicad_pcb)
│   ├── gerbers/               # Fabrication-ready Gerber & drill files
│   └── schematics/            # Exported schematic PDF/PNG
├── images/
│   └── pcb_layout.png         # PCB silkscreen & layout render
└── docs/
    └── project_report.pdf     # Final year project report / presentation (optional)
```

---

## 🚀 Setup & Reproduction

### Hardware Assembly
1. Fabricate the PCB using the Gerber files in `hardware/gerbers/`.
2. Solder IC sockets for `U2` (MCP3201) and `U3` (MCP4921), all pin headers, and decoupling capacitors (`100nF`, `1µF`, `10µF`).
3. Mount the **ESP32 DevKit V1**, **16x2 LCD**, **MAX9814**, **PAM8403**, and **Joystick** onto their respective headers.
4. Power the board via a regulated **5V** supply at **J5** or through the ESP32 micro-USB port.

### Software / Firmware Upload
1. Open `firmware/audio_dsp_studio.ino` in the **Arduino IDE**.
2. Install the ESP32 board package and select **DOIT ESP32 DEVKIT V1**.
3. Ensure required libraries are installed (`LiquidCrystal`, `SPI`, `WiFi`, `WebSockets`, `ESP32-A2DP`).
4. Compile and upload to the board.

---

## 🔮 Future Scope
* Upgrading the sampling rate to 16 kHz / 44.1 kHz using I2S hardware peripherals.
* Integrating a microSD card slot for extended audio recording storage.
* Designing a 3D-printed enclosure with integrated speaker cavity and battery management (BMS) for full portability.

---

## 👤 Author

**Sundaram Kumar**  
Department of Electrical and Electronics Engineering  
Final Year Project — 2026