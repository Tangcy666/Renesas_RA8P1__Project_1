# Multimodal Home Safety Monitoring System on RA8P1

**English** | [简体中文](README.md)

A multimodal sensing and alerting system for the home-safety scenarios of people living alone. Built around a Renesas RA8P1 dual-core heterogeneous MCU, it fuses four sensing channels — visual pose estimation, acoustic event classification, sound-source bearing estimation, and environmental sensing — and connects an ESP8266 gateway, a WeChat Mini Program client, and a local HMI panel over an MQTT message bus, delivering real-time detection, tiered alerting, and remote intervention for falls, gas leaks, fire, glass breakage, and abnormal displacement.

---

## 1. System Architecture

The system follows a three-tier device–edge–cloud structure. The edge tier carries the full sensing and inference workload on a dual-core MCU; the cloud tier acts solely as a message relay and takes no part in real-time decision-making, so core alerting remains functional when the network is unavailable.

```
┌─────────────────────────────────────────────────────────────────────┐
│  Application  WeChat Mini Program (10 pages) · HMI panel (DGUS/T5L) │
└──────────────────────────┬──────────────────────────────────────────┘
                           │ MQTT over WebSocket/TLS (8084)  ·  UART
                           ▼
┌─────────────────────────────────────────────────────────────────────┐
│  Network      EMQX Broker  ←→  ESP8266 gateway                      │
│                               (WiFi / NTP sync / protocol bridging) │
└──────────────────────────┬──────────────────────────────────────────┘
                           │ UART 115200 8N1
                           ▼
┌─────────────────────────────────────────────────────────────────────┐
│  Edge         RA8P1 dual-core platform (Cortex-M85 @1GHz + M33)     │
│                                                                     │
│  ┌────────────────────────────┐  ┌────────────────────────────────┐ │
│  │ CPU0 — Perception core     │  │ CPU1 — Environment core        │ │
│  │  · MIPI-CSI capture        │  │  · Multi-channel I²C polling   │ │
│  │  · NPU pose estimation     │  │  · ADC gas concentration       │ │
│  │    (Ethos-U55)             │  │  · 4G SMS alerting             │ │
│  │  · DSCNN acoustic classify │  │  · HMI panel interaction       │ │
│  │  · GCC-PHAT bearing estim. │  │  · State machine & thresholds  │ │
│  │  · 2-axis gimbal servo     │  │                                │ │
│  └────────────────────────────┘  └────────────────────────────────┘ │
│                    ↕ IPC semaphore / message / shared memory         │
└─────────────────────────────────────────────────────────────────────┘
```

### 1.1 Dual-Core Task Partitioning

Partitioning follows the principle of separating compute-bound from I/O-bound work, so that sensor polling never stalls the inference pipeline.

| Aspect | CPU0 (Cortex-M85) | CPU1 (Cortex-M33) |
|---|---|---|
| Role | Perception and inference core | Environmental alerting core |
| Compute load | NPU inference, DSP transforms, gimbal servo | Sensor polling, protocol parsing, state machine |
| Peripherals | MIPI-CSI, I²S, GPT (PWM), SPI | I²C ×4, ADC, UART ×5 |
| Timing requirement | Frame-synchronous, 7.5 Hz hard tick | 100 ms soft tick |
| Inter-core communication | IPC messages (event reporting) | Shared memory (images, configuration) |

Inter-core synchronization relies on the semaphores and message queues of the FSP IPC module. Image data is passed through a shared-memory region to avoid large-block copies. The shared region uses a magic-number check (`0x4A504547`, "JPEG") plus a validity flag to prevent one core from reading a frame that the other has not finished writing.

---

## 2. Hardware

| Category | Part | Interface | Key parameters |
|---|---|---|---|
| MCU | R7KA8P1KFLCAC (Cortex-M85 1 GHz + Cortex-M33 250 MHz) | — | 1 MB MRAM / 2 MB ECC SRAM, integrated Ethos-U55 NPU (256 GOPS @500 MHz) |
| Image sensor | OV5640 | MIPI-CSI2 / I²C | 256×192 @ 7.5 fps output |
| Acoustic capture | INMP441 ×2 | I²S | 16 kHz / 16-bit dual-channel synchronous sampling |
| Audio playback | PCM5102 | I²S | TTS voice prompts |
| Gimbal | SG90 ×2 | GPT PWM | ±90° horizontal, ±45° vertical |
| Motion sensor | MPU6050 | I²C @0x68 | ±2 g / ±250 °/s, 20 Hz |
| Temperature / humidity | AHT20 | I²C | ±0.3 ℃ / ±2 %RH |
| Illuminance | BH1750 | I²C | 1–65535 lx |
| Combustible gas | MQ-2 | ADC12 | Concentration derived from load-resistor divider |
| 4G communication | ML307C | UART | SMS alerting |
| Gateway | ESP-12E (ESP8266) | UART | WiFi 2.4 GHz / TLS 1.2 |
| Local display | HMI panel (DGUS) | UART | Variable-address driven |
| External storage | W25Q256 | OSPI | 64 MB, model weights and fall snapshots |
| External memory | W9812G2KB | SDRAM | 64 MB, NPU arena and image buffers |

---

## 3. Sensing Channels

### 3.1 Vision: Pose Estimation and Fall Detection

The vision path is a four-stage pipeline — capture, inference, post-processing, decision — with a double-buffered ping-pong scheme that overlaps capture and inference to eliminate inter-frame waiting.

**Inference configuration**

| Item | Value |
|---|---|
| Model | YOLOv8n-pose (INT8 quantized) |
| Input tensor | NHWC `[1, 192, 256, 3]`, int8 |
| Output | 17 keypoints + bounding boxes |
| Inference unit | Ethos-U55 NPU (asynchronous invocation) |
| Frame rate | 7.5 fps (PCLK ≈ 28 MHz) |
| Per-frame latency | < 90 ms |
| Weight storage | W25Q256, loaded to SDRAM at boot |

**Fall-detection state machine**

Detection does not rely on a single threshold. A five-state finite state machine combines "rapid descent" with "sustained horizontal posture" to suppress false positives such as sitting down or bending over.

```
                    ┌──────────┐
       ┌───────────→│  NORMAL  │←───────────┐
       │            └────┬─────┘            │
       │  torso <30°      │ drop >0.6 H/s    │ torso <30°
       │  and aspect<1.10 │                  │ for 1.0 s
       │                  ▼                  │
       │            ┌──────────┐             │
       │            │ SUSPECTED│             │
       │            └────┬─────┘       ┌─────┴────┐
       │   no confirm     │ horizontal  │RECOVERING│
       │   within 1.0 s   │ 1.0 s       └─────┬────┘
       │                  ▼                   │
       │            ┌──────────┐              │
       └────────────│CONFIRMING│              │
                    └────┬─────┘              │
                         │ confirmed          │
                         ▼                    │
                    ┌──────────┐              │
                    │  FALLEN  │──────────────┘
                    └──────────┘  posture recovered
```

| Criterion | Threshold | Notes |
|---|---|---|
| Box confidence | 0.25 | Discarded below this value |
| Keypoint visibility | 0.30 | Admission condition for torso computation |
| Torso horizontal angle | ≥ 60° | Classified as horizontal posture |
| Torso normal angle | < 30° | Classified as upright posture |
| Aspect ratio, horizontal | ≥ 1.20 | Auxiliary criterion |
| Aspect ratio, normal | < 1.10 | Auxiliary criterion |
| Normalized descent speed | > 0.6 body-height/s | Triggers suspected fall |
| Normal-pose history | 3 frames (0.40 s) | Precondition for state entry |
| Suspect timeout | 8 frames (1.00 s) | Falls back to NORMAL |
| Confirmation frames | 8 frames (1.00 s) | Sustained horizontal posture |
| Recovery frames | 8 frames (1.00 s) | Posture-recovery confirmation |
| Target-loss limit | 5 frames (0.60 s) | Tolerance for brief occlusion |
| Post-fall loss limit | 225 frames (30 s) | Automatic reset on timeout |

**Multi-person support**: The state machine pool holds three independent instances. Cross-frame target association uses bounding-box centre-x coordinates with nearest-neighbour matching, supporting concurrent fall monitoring for up to three people.

### 3.2 Acoustics: Event Classification and Source Localization

**Feature extraction**

| Parameter | Value |
|---|---|
| Sample rate | 16 kHz |
| Window / hop | 480 / 160 samples (30 ms / 10 ms) |
| FFT size | 512 |
| Mel filterbank | 40 channels |
| Frame count | 98 |
| Frequency range | 20 – 7600 Hz |
| Feature tensor | `[1, 98, 40, 1]`, log-Mel |
| Numerical stabilizer | ε = 1×10⁻⁶ |

**Classification model**

DSCNN (Depthwise Separable CNN), INT8 quantized, 3920 input elements (98×40×1), seven output classes:

| Index | Class | Meaning | Linked action |
|---|---|---|---|
| 0 | `alarm` | Cry for help / alarm sound | Report event, raise alert |
| 1 | `break` | Glass breakage | Report event |
| 2 | `guandeng` | "Lights off" command | Turn LED off |
| 3 | `help` | Voice cry for help | Report SOS event |
| 4 | `kaideng` | "Lights on" command | Turn LED on |
| 5 | `silence` | Silence / no event | Ignore |
| 6 | `unknown` | Unrecognized acoustic event | Ignore |

Output dequantization: `real = (int8 - zero_point) × scale`, with `zero_point = -128` and `scale = 0.00390625` (1/256). Per-frame inference latency is under 1 ms.

**Sound-source bearing estimation**

GCC-PHAT (Generalized Cross-Correlation with Phase Transform) estimates the inter-microphone delay, which is converted to an angle of incidence via far-field geometry.

| Parameter | Value |
|---|---|
| Algorithm | GCC-PHAT (CMSIS-DSP RFFT, float32) |
| Microphone spacing d | 0.08 m |
| Maximum theoretical delay | 0.256 ms |
| Peak confidence floor | 0.02 |
| Silent-frame handling | Returns 360.0° (invalid marker) |

Conversion: path difference Δl = d·sinθ, delay τ = Δl / c, hence θ = arcsin(τ·c / d). τ = 0 corresponds to a source directly ahead. Output range is [−90°, 90°], with positive values indicating a source biased toward the sig1 side.

**Gimbal coordination**: When a high-volume anomalous acoustic event is detected, the bearing angle drives the two-axis gimbal toward the source and triggers visual re-verification, forming an audio–visual cross-modal check that materially reduces single-channel false positives.

### 3.3 Environment: Multi-Sensor Fusion

CPU1 polls four sensor classes on a 100 ms tick and fuses the readings into environmental risk decisions.

| Sensor | Quantity | Criterion | Associated event |
|---|---|---|---|
| MQ-2 | Combustible gas concentration | > `smoke_threshold` (default 300 ppm) | `gas_leak` |
| AHT20 | Temperature | > `temp_fire` (default 50 ℃) | `fire` |
| AHT20 | Temperature | Outside [`temp_L`, `temp_H`] (default 20–40 ℃) | `temp_outside` |
| BH1750 | Illuminance | Above upper limit, degrading imaging | `light_high` |
| MPU6050 | Attitude angles + Z-axis acceleration | See table below | `move` |

**MPU6050 displacement detection**

A baseline-differential method is used: 50 samples (2.5 s) taken after power-up establish the stationary baseline, after which deviations of the filtered roll/pitch and Z-axis acceleration from that baseline serve as criteria.

| Parameter | Value | Notes |
|---|---|---|
| Sampling period | 50 ms (20 Hz) | — |
| Baseline samples | 50 (2.5 s) | Self-calibration at power-up |
| Tilt deviation threshold | 5.0° | roll/pitch relative to baseline |
| Acceleration deviation threshold | 800 LSB (≈0.1 g) | Z-axis linear acceleration |
| Enter motion state | 3 consecutive (150 ms) | Fast trigger |
| Exit motion state | 10 consecutive (500 ms) | Slow release, suppresses jitter |

### 3.4 Cross-Modal Arbitration

Single-channel verdicts are not reported directly; they pass through arbitration:

| Scenario | Primary channel | Secondary channel | Arbitration logic |
|---|---|---|---|
| Fall | Vision | Acoustics | Vision confirms fall → acoustic bearing → gimbal re-check |
| Cry for help | Acoustics | Vision | `alarm`/`help` recognized → gimbal turns → pose re-check |
| Fire | Environment | Vision | Temperature exceeds threshold → visual confirmation of smoke/flame |
| Gas leak | Environment | — | Reported directly on threshold breach (latency first) |
| Device displacement | Environment | — | Attitude offset + acceleration transient |

---

## 4. Communication Protocol

### 4.1 Link Topology

| Link | Physical layer | Protocol | Port |
|---|---|---|---|
| Mini Program ↔ Broker | WiFi / cellular | MQTT over WebSocket + TLS | 8084 |
| ESP8266 ↔ Broker | WiFi | MQTT over TLS 1.2 | 8883 |
| MCU ↔ ESP8266 | UART | Custom line protocol | 115200 8N1 |
| MCU ↔ HMI panel | UART | DGUS variable protocol | 115200 8N1 |

The ESP8266 performs protocol conversion: on the serial side it accepts lines prefixed with `mqtt:` and publishes them to the broker, while downstream broker messages are passed through to the serial port verbatim. This design frees the MCU from implementing TLS and a TCP/IP stack, reducing resource footprint and integration complexity.

### 4.2 Topics

| Direction | Topic | Payload |
|---|---|---|
| Uplink | `esp8266/tx` | Environmental data, events, fragmented images |
| Downlink | `esp8266/rx` | Threshold configuration, reporting interval, query commands |

### 4.3 Message Formats

**Environmental data report**

```json
{"cmd":"env","temp":28.2,"humi":53.1,"light":41,"gas":35}
```

**Event report**

```json
{"cmd":"event","content":"fall","time":"20260606 14:13:12"}
```

Event type enumeration:

| content | Meaning |
|---|---|
| `fall` | Fall detected |
| `gas_leak` | Combustible gas or smoke detected |
| `fire` | Fire detected |
| `alarm` | Cry for help or alarm sound detected |
| `break` | Glass breakage detected |
| `move` | Device moved |
| `light_high` | Abnormal illumination affecting the camera |
| `temp_outside` | Temperature outside the configured range |
| `sos` | Emergency distress signal |

**Fragmented image transfer**

JPEG images are fragmented; the per-frame payload is bounded by `MQTT_MAX_PACKET_SIZE = 4300`.

```json
{"cmd":"jpeg","frame_index":0,"frame_total":3,"frame_len":1000,
 "data_len_total":1322,"time":"20260606 14:13:12","content":"<hex>"}
```

**Downlink control commands**

| Command | Format | Notes |
|---|---|---|
| Threshold configuration | `{"cmd":"THR","temp_L":20.0,"temp_H":35.0,"gas_H":100,"temp_fire":50.0}` | Dynamically updates alert thresholds |
| Reporting interval | `{"cmd":"Up_Time","up_time":5}` | Unit: seconds |
| Query configuration | `get.Config` | Text command |
| Query events | `get.event` | Text command |
| Clear records | `set.clean` | Text command |

The Mini Program implements a bracket-matching JSON frame splitter that handles concatenated messages (e.g. `{...}{...}`) as well as interleaved non-JSON text (e.g. `OK`, `get.Config`).

---

## 5. Software Architecture

### 5.1 Project Composition

| Directory | Stack | Notes |
|---|---|---|
| `renesas/` | e² studio 2025-12 + FSP 6.4.0 (LLVM ATfE 21.1.1) | RA8P1 dual-core project (3 sub-projects) |
| `esp8266/` | PlatformIO Core 6.2.0 + Arduino (espressif8266 4.2.1) | Gateway firmware |
| `wxapp/` | Native WeChat Mini Program (base library 3.16.1) | Client, 10 pages |
| `hmi/` | DGUS / T5L | HMI panel UI project |
| `docs/` | — | Protocol and development notes |

### 5.2 Module Breakdown

**CPU0 (`renesas/RA8P1_Multicore_CPU0/src/`)**

| Module | File | Responsibility |
|---|---|---|
| Hardware abstraction | `Hardware/ceu_app.c` | CEU continuous capture, double buffering |
| | `Hardware/camera_sensor.c` | OV5640 register configuration |
| | `Hardware/inmp441_i2s.c` | Dual-channel I²S capture |
| | `Hardware/sg90.c` | PWM gimbal servo |
| | `Hardware/W25Q256.c` | OSPI flash access |
| | `Hardware/ST7735S.c` | SPI display driver |
| | `Hardware/PCM5102.c` | I²S audio playback |
| Algorithms | `Software/log_mel.c` | log-Mel feature extraction |
| | `Software/gcc_phat.c` | Sound-source bearing estimation |
| | `model/model.c` | YOLO post-processing, fall state machine |
| | `model_dscnn/model.c` | DSCNN inference and event dispatch |
| Infrastructure | `Software/shared_data.c` | Inter-core shared memory |
| | `Software/ring_buffer.c` | Audio ring buffer |
| | `Software/logging.c` | Levelled logging |

**CPU1 (`renesas/RA8P1_Multicore_CPU1/src/`)**

| Module | File | Responsibility |
|---|---|---|
| Sensing | `Hardware/mpu6050.c` | Attitude solving, displacement detection |
| | `Hardware/AHT20.c` / `BH1750.c` / `MQ2.c` | Temperature/humidity, illuminance, gas |
| Communication | `Hardware/ESP8266.c` | UART protocol with the gateway |
| | `Hardware/ML307C.c` | 4G SMS (UCS2 encoding) |
| | `Hardware/HMI.c` | HMI panel variable read/write |
| | `Hardware/TTS.c` | Speech synthesis |
| Application | `Software/g_data.c` | Configuration and runtime state |
| | `hal_entry.c` | Main state machine (564 lines) |

### 5.3 CPU1 Main-Loop Timing

The main loop uses a hybrid "100 ms base tick + event-driven" model:

| Period | Tasks |
|---|---|
| Every 100 ms | Sensor sampling, serial polling, HMI refresh, LED heartbeat |
| Per `update_interval` (default 2 s) | Environmental data reporting |
| On event | Alert reporting, SMS dispatch, TTS announcement |
| At startup | NTP time sync, sensor self-calibration, fall snapshot restore from flash |

---

## 6. Key Metrics

| Metric | Measured | Conditions |
|---|---|---|
| Vision inference frame rate | 7.5 fps | 256×192, double-buffered ping-pong |
| Per-frame inference latency | < 90 ms | Ethos-U55 asynchronous invocation |
| Acoustic inference latency | < 1 ms | DSCNN INT8, 3920-element input |
| Bearing accuracy | ±15° (typical) | 8 cm spacing, SNR > 10 dB |
| Fall confirmation latency | ≈ 2.1 s | 1.0 s suspect + 1.0 s confirm + frame alignment |
| Environmental sampling period | 100 ms | CPU1 main-loop tick |
| SMS alert latency | < 5 s | 4G network nominal |
| End-to-end event latency | < 2 s | Sensor trigger to Mini Program popup |

---

## 7. Development Environment

### 7.1 Environment Specification

The versions below are taken from project build metadata (`.cproject`, `compile_commands.json`, `fsp_version.h`) and local installation records — not estimates.

**Renesas side**

| Component | Version | Notes |
|---|---|---|
| e² studio | 2025-12 | Eclipse 2025-06 / CDT 12.1 baseline |
| FSP | 6.4.0 | `FSP_VERSION_MAJOR/MINOR/PATCH = 6/4/0` |
| Compiler | LLVM for ARM ATfE 21.1.1 | `toolchain.id = clang_arm` |
| Compile target | `arm-none-eabi` / `cortex-m85` / thumb / hard-float | Specified by `-mcpu=cortex-m85` |
| C standard | C99 | `-std=c99` |
| Optimization level | `-Og` (Debug configuration) | Debug builds remain debuggable |
| Debug probe | SEGGER J-Link 9.14a | Bundled with FSP 6.4.0 |
| Install path | `D:\Renesas\RA\e2studio_v2025-12_fsp_v6.4.0\` | Referenced by absolute path in the project |

> **Toolchain note**: FSP 6.4.0 ships both Arm GNU Toolchain 13.2 and LLVM Embedded Toolchain for Arm 21.1.1. This project uses **LLVM/Clang**, not GCC. The two differ in optimization behaviour and diagnostic output; switching to GCC requires re-validating the build. Since FSP 6.3.0, LLVM defaults to `-Os` on the RA8 series (roughly equivalent to GCC `-O2`); this project's Debug configuration explicitly specifies `-Og`.

**ESP8266 side**

| Component | Version |
|---|---|
| PlatformIO Core | 6.2.0 |
| Platform | espressif8266 4.2.1 |
| Arduino framework | framework-arduinoespressif8266 3.30102.0 |
| Compiler | toolchain-xtensa 2.100300.220621 |
| MQTT library | knolleary/PubSubClient 2.8 |

**Mini Program side**

| Component | Version |
|---|---|
| Base library | 3.16.1 (`project.config.json`) |
| MQTT client | mqtt.js (`utils/mqtt.min.js`, WebSocket transport) |

### 7.2 Building the Renesas Projects

Import the `renesas/` directory into e² studio. The workspace contains three projects:

- `RA8P1_Multicore` — multicore solution (Solution container)
- `RA8P1_Multicore_CPU0` — primary core
- `RA8P1_Multicore_CPU1` — secondary core

To flash both cores in one operation, use `RA8P1_Multicore_CPU1 Debug_Multicore Launch Group.launch`.

The repository includes `Debug/` build artifacts (`.elf` / `.map` / `.srec` / `.rpd`), so the firmware can be flashed and verified directly. Rebuilding requires e² studio 2025-12, FSP 6.4.0, and the RA8P1 device pack (`R7KA8P1KFLCAC`).

**Note**: `Debug/compile_commands.json` embeds absolute paths from the original development machine (`D:/Renesas/RA/e2studio_v2025-12_fsp_v6.4.0/...`, `E:/Renesas_Workspace/...`). On a different machine e² studio regenerates this file on the first build; if a static-analysis tool (clangd, IntelliSense) reports path errors, trigger a build manually or delete the file.

### 7.3 Building the ESP8266 Gateway

```bash
cd esp8266
# Edit src/main.cpp and fill in WiFi and MQTT credentials
pio run -e esp12e              # build
pio run -e esp12e -t upload    # flash
pio device monitor -b 115200   # serial monitor
```

Target board `esp12e` (ESP-12E) with the Arduino framework. `platformio.ini` sets `MQTT_MAX_PACKET_SIZE=4300` in `build_flags` to support fragmented JPEG transfer.

### 7.4 WeChat Mini Program

Import `wxapp/` into WeChat DevTools and fill in the broker address and credentials in `utils/config.js`.

| Page | Function |
|---|---|
| `data` | Dashboard and alert popup |
| `env-data` | Environmental data trends |
| `event-list` | Event history (local cache) |
| `image-view` | Fall snapshot viewer |
| `settings` | Settings entry point |
| `threshold` | Alert threshold configuration |
| `update-interval` | Reporting interval configuration |
| `device-config` | Device provisioning and SMS number |
| `message-send` | Downlink message dispatch |
| `mqtt-debug` | MQTT debug console |

### 7.5 HMI Panel

Open `hmi/Renesas.HMI` in the DGUS tool; the font files `中文.zi` and `时间.zi` must be downloaded to the panel flash as well. The panel exchanges data with the MCU through three string variables — `t0` (time), system status, and message — using the protocol form `id.txt="content"\xFF\xFF\xFF`.

---

## 8. Credential Configuration

All sensitive credentials in this repository have been replaced with placeholders for public distribution. Fill them in before deployment:

| File | Placeholder | Notes |
|---|---|---|
| `esp8266/src/main.cpp` | `YOUR_WIFI_SSID` | WiFi SSID |
| `esp8266/src/main.cpp` | `YOUR_WIFI_PASSWORD` | WiFi password |
| `esp8266/src/main.cpp` | `YOUR_EMQX_BROKER.example.com` | Broker address |
| `esp8266/src/main.cpp` | `YOUR_MQTT_USERNAME` | MQTT username |
| `esp8266/src/main.cpp` | `YOUR_MQTT_PASSWORD` | MQTT password |
| `wxapp/utils/config.js` | Same as above | Mini Program configuration |
| `wxapp/project.config.json` | `touristappid` | Mini Program AppID; replace with your own to upload |

**Note**: The firmware artifact under `esp8266/.pio/build/` was compiled against the placeholders and will not connect to a network if flashed as-is. Fill in the credentials and rebuild first.

The default SMS number in `renesas/` (`g_data.c`) is the sample value `13100000000`. Set the actual number at runtime via the `device-config` page in the Mini Program or through the `THR` command.

### About the Mini Program AppID

The `appid` field in `wxapp/project.config.json` is set to `touristappid`, the tourist-mode identifier recognised by WeChat DevTools. The project can be imported, run, and debugged directly, but cannot be uploaded or published. To use your own AppID:

1. Sign in to [WeChat Official Platform](https://mp.weixin.qq.com) and open Development → Development Management → Development Settings to obtain your AppID
2. Update the `appid` field in `wxapp/project.config.json`
3. Re-import the project into WeChat DevTools

**Note**: The AppID is a public application identifier and does not constitute a security risk — WeChat explicitly permits its public use. The actual secret is the AppSecret, which must remain server-side only. This project uses no server-side APIs and therefore contains no AppSecret. The placeholder is set to prevent others from inadvertently reusing this project's AppID.

---

## 9. Repository Layout

```
.
├── renesas/                    RA8P1 dual-core projects
│   ├── RA8P1_Multicore/        Multicore solution container
│   ├── RA8P1_Multicore_CPU0/   Primary core (vision + acoustics)
│   │   ├── src/Hardware/       Peripheral drivers
│   │   ├── src/Software/       Algorithms and infrastructure
│   │   ├── src/model/          YOLOv8n-pose inference and fall state machine
│   │   ├── src/model_dscnn/    DSCNN inference
│   │   └── ra/                 FSP and CMSIS-DSP/NN libraries
│   ├── RA8P1_Multicore_CPU1/   Secondary core (environment + alerting)
│   ├── *.tflite                Source model files
│   └── 短信发送中文.txt         ML307C UCS2 encoding debug notes
├── esp8266/                    Gateway (PlatformIO)
│   └── src/
│       ├── main.cpp            WiFi / NTP / serial-to-MQTT bridge
│       └── EMQX/               MQTT client wrapper (TLS)
├── wxapp/                      WeChat Mini Program
│   ├── pages/                  10 functional pages
│   └── utils/                  MQTT wrapper, configuration, utilities
├── hmi/                        HMI panel project (DGUS)
└── docs/                       Protocol and development notes
```

---

## 10. License and Notices

Within the `renesas/` directory, the `ra/` subdirectory and portions of `model/model.h` and `model_dscnn/` are copyright Renesas Electronics Corporation, EdgeCortix Inc., Arm Limited, and The TensorFlow Authors, and are distributed under the Apache License 2.0 together with the respective accompanying terms. Read the license headers in the corresponding files before use.

All other original code is provided for study and reference only.
