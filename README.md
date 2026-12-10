<div align="center">

# Smart Indoor Air Quality Monitoring & Alert System

**Hệ thống Đo & Giám sát Chất lượng Không khí Trong nhà Thông minh**  
*STM32F103C8T6 · ESP32 · Cloud MQTT · Web Serial · Electron Desktop*

[![Live Web Dashboard](https://img.shields.io/badge/🌐_Open_Live_Web_Dashboard-10B981?style=for-the-badge)](https://phtun206.github.io/indoor-air-quality-monitoring-system/)

[![MCU](https://img.shields.io/badge/MCU-STM32F103C8T6-03234B?style=flat-square&logo=stmicroelectronics&logoColor=white)](stm32_cubeide/)
[![Gateway](https://img.shields.io/badge/IoT_Gateway-ESP32_WiFi%2FMQTT-E7352C?style=flat-square&logo=espressif&logoColor=white)](esp32_wifi_mqtt/)
[![Protocol](https://img.shields.io/badge/Protocol-MQTT_over_WSS_%7C_Web_Serial-660066?style=flat-square&logo=eclipse-mosquitto&logoColor=white)](#communication-protocol)
[![Alerts](https://img.shields.io/badge/Alerts-Zalo_Bot_%7C_Messenger_%7C_Telegram-0084FF?style=flat-square)](#4-real-time-zalo--messenger-alerts)
[![Desktop](https://img.shields.io/badge/Desktop-Electron_Windows_App-47848F?style=flat-square&logo=electron&logoColor=white)](electron/)
[![License](https://img.shields.io/badge/License-MIT-10B981?style=flat-square)](LICENSE)

*An end-to-end Embedded & IoT **Indoor Air Quality Monitoring System** (UI codename: **AirGuard**) combining bare-metal/HAL C sensor acquisition on **STM32F103**, a non-blocking **ESP32** WiFi/MQTT gateway with local failsafe relay-buzzer alarm, a publicly hosted HTTPS **Web & Electron Desktop** monitoring dashboard, and real-time **Zalo / Messenger** danger alerts.*

</div>

---

## Live Dashboard Preview

<p align="center">
  <img src="docs/images/dashboard-mqtt-live.png" alt="AirGuard Live Cloud MQTT Dashboard" width="96%" />
</p>

| Safe Standby Overview | Interactive Multi-Tier Alert & Simulator |
| :---: | :---: |
| ![Dashboard Safe Overview](docs/images/dashboard-overview.png) | ![Dashboard Demo Mixed Alerts](docs/images/dashboard-demo-mixed.png) |

---

## Hardware Prototype & Live Gas-Alarm Test

<p align="center">
  <img src="docs/images/hardware-prototype.jpg" alt="AirGuard Finished Hardware Prototype with OLED, MQ-135, DHT11, and Power Switch" width="76%" />
</p>

<p align="center">
  <em>Finished enclosure featuring <strong>MQ-135</strong> gas sensor (left), <strong>0.96&quot; SSD1306 OLED</strong> live display (center), <strong>DHT11</strong> temperature/humidity module (right), power switch, and internal STM32F103 + ESP32 + 5V Relay/SFM-27 Buzzer hardware.</em>
</p>

<p align="center">
  <a href="docs/media/hardware-demo.mp4">
    <img src="https://img.shields.io/badge/%E2%96%B6_Watch_Live_Hardware_Gas--Alarm_Demo_(MP4)-EF4444?style=for-the-badge" alt="Watch Live Hardware Demo Video" />
  </a>
</p>

> **Demo Video ([`docs/media/hardware-demo.mp4`](docs/media/hardware-demo.mp4)):** Real-time test showing clean-air baseline (`T: 29.5°C`, `H: 68%`, `CO₂: 350 ppm`, `Gas: 86 ppm`, `TT: AN TOAN`) instantly spiking to `CO₂: 5000 ppm`, `Gas: 1500 ppm` (`TT: NGUY HIEM !!!`) and triggering the audible SFM-27 hardware buzzer when exposed to lighter gas, then recovering cleanly.

---

## Custom 3D-Printable Enclosure (PTIT Edition · `190 × 125 × 60 mm`)

<p align="center">
  <img src="docs/images/enclosure-3d-preview.png" alt="AirGuard PTIT 3D Printable Enclosure 190x125x60mm" width="96%" />
</p>

- **Watertight, Support-Free FDM & SolidWorks CAD (`cad/`):** Engineered parametrically in both **STL** (3D-printing ready) and **Analytical B-Rep STEP AP214** (for **SolidWorks** / Fusion 360 / Inventor, exact `mm` units, zero mesh triangles) as **2 separate parts** with exact `0.40 mm` flush slip-fit lid tolerance:
  - **Bottom Body (`190 × 125 × 60 mm`):** **[`airguard_ptit_body.stl`](cad/airguard_ptit_body.stl)** · **[`airguard_ptit_body.step`](cad/airguard_ptit_body.step)** — Rounded shell (`R = 8 mm`), recessed top lid step, 4 corner `M3` lid bosses, flat spacious interior floor, **side-wall SFM-27 buzzer cutout (`Ø 23.8 mm` + 2× `M3` ear holes at `30 mm` span)**, left-side `5V/USB-C` cable port (`16 × 10 mm`), and 9 rear ventilation slots.
  - **Separate Top Lid (`186.2 × 121.2 × 3.5 mm`):** **[`airguard_ptit_lid.stl`](cad/airguard_ptit_lid.stl)** · **[`airguard_ptit_lid.step`](cad/airguard_ptit_lid.step)** — Flat-bottom face-up print, embossed 3D **`PTIT`** branding (ideal for filament color swap at `z = 3.6 mm`), beveled **0.96" OLED** display window (`26.0 × 15.6 mm` + 4× `M2` holes), **MQ-135** guard collar (`Ø 20 mm`), **DHT11** collar (`13.4 × 16.4 mm`, isolated `112 mm` from MQ-135 heater), and **KCD1-11** power switch snap-in (`13.8 × 9.3 mm`).
  - **Full Assembly (`2` Solid Components):** **[`airguard_ptit_assembly.stl`](cad/airguard_ptit_assembly.stl)** · **[`airguard_ptit_assembly.step`](cad/airguard_ptit_assembly.step)** — Opens directly in SolidWorks as a 2-part assembly (`AirGuard_PTIT_Body` + `AirGuard_PTIT_Lid`).

---

## System Architecture

```mermaid
flowchart LR
    subgraph SENSORS["Sensors & Local UI"]
        DHT["DHT11<br/>Temp & Humidity (PA1)"]
        MQ["MQ-135<br/>CO2 & Gas/VOC (PA0 ADC1)"]
        OLED["0.96&quot; OLED SSD1306<br/>Soft-I2C (PB6/PB7)"]
        LED["Onboard Control LED<br/>PC13 (Active LOW)"]
    end

    subgraph STM32["STM32F103C8T6 (Blue Pill · HAL C)"]
        ACQ["TIM2 1us + 12-bit ADC1<br/>15s Auto-R0 Calibration"]
        UI_DRV["Self-Healing Soft-I2C<br/>OLED Dashboard"]
        UART1["USART1 115200 8N1<br/>TX: PA9 · RX: PA10 (IT)"]
    end

    subgraph ESP32["ESP32 IoT Gateway (Arduino C++)"]
        UART2["UART2<br/>RX2: GPIO16 · TX2: GPIO17"]
        ALARM["Local Failsafe Alarm<br/>GPIO25 -> 5V Relay + SFM-27 Buzzer"]
        NET["Non-Blocking WiFi + MQTT<br/>& USB Serial Bridge"]
    end

    subgraph CLOUD["Remote & Desktop Client"]
        BROKER["MQTT Broker (EMQX)<br/>TCP 1883 / WSS 8084"]
        APP["AirGuard Web & Electron App<br/>4-Quadrant Live UI + CSV Export"]
    end

    DHT --> ACQ
    MQ --> ACQ
    ACQ --> UI_DRV --> OLED
    ACQ --> UART1
    UART1 <-->|"JSON Telemetry / CMD"| UART2
    UART1 --> LED
    UART2 --> ALARM
    UART2 --> NET
    NET <-->|"WiFi / 4G Internet"| BROKER
    BROKER <-->|"WSS Auto-Connect"| APP
    NET -.->|"Optional USB Web Serial"| APP
```

---

## Key Engineering Highlights

### 1. STM32F103C8T6 Embedded Firmware (`stm32_cubeide/`)
- **Self-contained HAL C module (`airguard.h` / `airguard.c`):** Cleanly decoupled from STM32CubeMX boilerplate (`main.c` only needs 4 `USER CODE` hooks).
- **Hardware-timed DHT11 acquisition:** Auto-calculates `TIM2` prescaler from `PCLK1` to guarantee exact `1 µs` ticks on either `8 MHz HSI` or `72 MHz HSE`, using an IRQ-safe critical window with bounded timeout guards so sensor disconnects never hang the MCU.
- **MQ-135 12-bit ADC oversampling & Dynamic `R0` Auto-Calibration:** Averages 16 ADC samples on `PA0`, tracks the heater warm-up curve during the first 15 seconds after cold start, and locks the clean-air `R0` baseline automatically—eliminating per-module load-resistor (`RL`) drift and false indoor alarms.
- **Brownout-resilient Soft-I2C OLED Driver (`PB6/PB7`):** Auto-detects `SCL/SDA` pin orientation and `0x3C`/`0x3D` address, performs 9-clock I2C bus recovery on startup, drives crisp push-pull waveforms, and periodically refreshes the SSD1306 charge pump (`0x8D 0x14 0xAF`) so temporary supply dips never leave the OLED permanently blank.
- **Interrupt-driven UART control:** Uses `HAL_UART_Receive_IT` on `USART1` to parse `CMD:RELAY:1` / `CMD:RELAY:0` instantaneously without polling lag.

### 2. ESP32 WiFi/MQTT Gateway & Failsafe Alarm (`esp32_wifi_mqtt/`)
- **Non-blocking connectivity:** WiFi and MQTT (`PubSubClient`) reconnect asynchronously in `loop()`, guaranteeing uninterrupted UART parsing and local safety alarm response even during internet outages.
- **3-tier hardware alarm (`GPIO25` → Opto-isolated 5V Relay, High-trigger → SFM-27 Buzzer):**
  - **Safe:** Buzzer OFF.
  - **Warning:** Intermittent pulse (`0.5s ON / 2.5s OFF`) to alert users while preserving mechanical relay contact life.
  - **Danger:** Continuous ON alarm, with remote mute/unmute via `CMD:BUZZER:0` / `CMD:BUZZER:1`.
- **Credential hygiene:** Sensitive WiFi/MQTT settings are separated into a gitignored `secrets.h` with compile-time `#if __has_include("secrets.h")` fallback to `secrets.example.h`.

### 3. Real-Time Dashboard & Windows Desktop App (`index.html`, `app.js`, `electron/`)
- **Dual-transport telemetry:** Auto-connects over **Internet MQTT (`WSS`)** for remote WiFi/4G monitoring, while also supporting direct **USB Web Serial API** (`115200 bps`) and an interactive **Demo Mode** for hardware-free evaluation.
- **4-Quadrant Live Visualization:** Dedicated Temperature, Humidity, CO₂, and Gas/VOC panels with state-reactive anime chibi mascots, multi-zone color gauges, real-time SVG sparklines, Min/Max telemetry tracking, customizable thresholds, Web Audio alerts, bidirectional relay control, and 1-click **CSV log export**.
- **Desktop Packaging:** Packaged with **Electron** (`electron/main.js`) featuring an embedded `127.0.0.1:18080` local HTTP server and native Web Serial port selection IPC (`select-serial-port`).

### 4. Real-Time Zalo & Messenger Alerts
- **Public HTTPS Hosting (GitHub Pages):** Accessible globally from any smartphone or PC at **[`https://phtun206.github.io/indoor-air-quality-monitoring-system/`](https://phtun206.github.io/indoor-air-quality-monitoring-system/)** (zero localhost setup required).
- **Multi-Channel Push Notifications:** Built-in **Zalo / Mess** alert modal supporting **Facebook Messenger (CallMeBot)**, **Zalo Bot Platform (`bot.zaloplatforms.com`)**, **Telegram Bot**, **Custom Webhooks (Make / n8n / Zapier / Discord)**, and **Browser Push Notifications**, complete with escalation triggers, anti-spam cooldowns, recovery alerts, and 1-click test dispatch.
- **Optional 24/7 Headless ESP32 Push:** Optionally configure `CALLMEBOT_APIKEY` or `ZALO_BOT_TOKEN` + `ZALO_CHAT_ID` inside gitignored `esp32_wifi_mqtt/secrets.h` so the ESP32 itself sends Danger alerts over HTTPS even when no browser is open.

---

## Hardware BOM & Pinout Summary

| Component | Module Pin | Connected To | Notes |
| :--- | :--- | :--- | :--- |
| **STM32F103C8T6** (Blue Pill) | `5V` / `G` | Common `5V` / `GND` | Powers `3.3V` sensors via onboard LDO |
| **DHT11** (Temp & Humidity) | `VCC` / `DATA` / `GND` | STM32 `3.3V` / `PA1` / `GND` | `TIM2` 1 µs bit-bang driver |
| **MQ-135** (CO₂ & Gas/VOC) | `VCC` / `AO` / `GND` | Common `5V` / STM32 `PA0` / `GND` | 12-bit `ADC1_IN0`, 15s auto-`R0` calibration |
| **OLED 0.96" I2C** (SSD1306) | `VCC` / `SCL` / `SDA` / `GND` | STM32 `3.3V` / `PB6` / `PB7` / `GND` | Auto pin-swap & `0x3C`/`0x3D` detection |
| **STM32 ↔ ESP32** (UART) | `PA9 (TX1)` ↔ `GPIO16 (RX2)`<br>`PA10 (RX1)` ↔ `GPIO17 (TX2)` | Cross-wired `3.3V` logic | `115200 bps`, 8N1, newline-delimited |
| **5V Relay Module** (H/L opto) | `DC+` / `DC-` / `IN` | `5V` / `GND` / ESP32 `GPIO25` | **Jumper set to `H` (High-trigger)** |
| **SFM-27 Active Buzzer** | Red (`+`) / Black (`-`) | Relay `NO` (with `COM → 5V`) / `GND` | Leave `NC` terminal empty |
| **Demo Control LED** | Onboard LED | STM32 `PC13` | Active LOW, controlled via Web/MQTT |

> Full step-by-step wiring guide & power-safety checklist (Vietnamese): **[`SO_DO_NOI_DAY.md`](SO_DO_NOI_DAY.md)**

---

## Synchronized Alert Thresholds

All three layers (**STM32 OLED**, **ESP32 Hardware Buzzer**, and **Web/Desktop Dashboard**) share identical default thresholds:

| Metric | Safe (Green) | Warning (Yellow) | Danger (Red) |
| :--- | :---: | :---: | :---: |
| **Temperature** | `18 – 37 °C` | `38 – 42.9 °C` or `14.1 – 17.9 °C` | `≥ 43 °C` or `≤ 14 °C` |
| **Humidity** | `40 – 70 %` | `70 – 84.9 %` or `30.1 – 39.9 %` | `≥ 85 %` or `≤ 30 %` |
| **CO₂** | `< 800 ppm` | `800 – 1199 ppm` | `≥ 1200 ppm` |
| **Gas / VOC** | `< 300 ppm` | `300 – 699 ppm` | `≥ 700 ppm` |

---

## Communication Protocol

- **Transport:** UART (`115200 bps`, `\n`-terminated) and MQTT (`broker.emqx.io` — TCP `1883` for ESP32, WSS `8084` for Web/App).
- **MQTT Topics:**
  - Telemetry (ESP32 → Client, `retained = true`): `airguard/<DEVICE_ID>/data`
  - Control (Client → ESP32 → STM32): `airguard/<DEVICE_ID>/cmd`
- **Telemetry JSON Payload (1.5s interval):**
  ```json
  {"temp":28.5,"hum":62.0,"co2":430,"gas":105,"relay":0}
  ```
- **Bidirectional Control Commands:**
  ```text
  CMD:RELAY:1    // Turn ON STM32 PC13 LED / Actuator
  CMD:RELAY:0    // Turn OFF STM32 PC13 LED / Actuator
  CMD:BUZZER:0   // Remote mute ESP32 hardware buzzer
  CMD:BUZZER:1   // Re-enable ESP32 hardware buzzer
  ```

---

## Repository Structure

```text
indoor-air-quality-monitoring-system/
├── stm32_cubeide/                  # Production STM32F103 HAL C firmware (STM32CubeIDE)
│   ├── Core/Inc/airguard.h         # Hardware pinout & threshold definitions
│   ├── Core/Src/airguard.c         # DHT11, MQ-135 auto-R0, Soft-I2C OLED, UART1 IT
│   └── main_user_code_snippet.c    # CubeMX main.c USER CODE integration hooks
├── stm32_airguard/                 # Alternative STM32duino (Arduino IDE) firmware
│   └── stm32_airguard.ino
├── esp32_wifi_mqtt/                # ESP32 WiFi + MQTT + Relay/Buzzer gateway
│   ├── esp32_wifi_mqtt.ino
│   └── secrets.example.h           # Template (copy to secrets.h, gitignored)
├── esp32_bridge_example.ino        # Minimal USB-only UART2 <-> COM bridge template
├── electron/                       # Windows Desktop App wrapper (Electron)
│   ├── main.js
│   └── preload.js
├── assets/                         # Custom chibi mascot sprites & app icons
├── vendor/                         # Bundled MQTT.js client for offline/local use
├── cad/                            # 3D-printable PTIT enclosure (190x125x60mm, STL + SolidWorks STEP)
│   ├── airguard_ptit_body.stl/.step     # Bottom body with side SFM-27 buzzer mount & vents
│   ├── airguard_ptit_lid.stl/.step      # Separate top lid with raised PTIT logo & sensor bezels
│   ├── airguard_ptit_assembly.stl/.step # Full 2-part assembly (STL preview + SolidWorks STEP)
│   ├── generate_enclosure.py            # Parametric STL source (manifold3d + trimesh)
│   └── generate_solidworks_step.py      # Parametric B-Rep STEP AP214 source (CadQuery/OpenCascade)
├── docs/
│   ├── images/                     # Dashboard UI screenshots & hardware prototype photo
│   └── media/hardware-demo.mp4     # Live hardware gas-alarm test video (OLED + buzzer)
├── index.html / styles.css / app.js # 4-Quadrant Web Dashboard (MQTT + Web Serial + Demo)
├── server.ps1 / MoWebGiamSat.bat   # 1-click local Windows web server launcher
├── SO_DO_NOI_DAY.md                # Detailed Vietnamese hardware wiring guide
├── package.json                    # Electron build & start configuration
└── LICENSE                         # MIT License
```

---

## Quick Start

### 1. Flash STM32F103C8T6 (STM32CubeIDE)
1. Create a CubeMX project for `STM32F103C8Tx` with: `SYS → Serial Wire`, `ADC1_IN0 (PA0)`, `TIM2 (Internal Clock)`, `I2C1 (PB6/PB7)`, `USART1 (115200 bps, Global Interrupt enabled)`, `PC13` & `PA1` as `GPIO_Output`.
2. Copy [`stm32_cubeide/Core/Inc/airguard.h`](stm32_cubeide/Core/Inc/airguard.h) and [`stm32_cubeide/Core/Src/airguard.c`](stm32_cubeide/Core/Src/airguard.c) into your project's `Core/Inc/` and `Core/Src/`.
3. Add the 4 `USER CODE` calls from [`stm32_cubeide/main_user_code_snippet.c`](stm32_cubeide/main_user_code_snippet.c) into `Core/Src/main.c`.
4. Build (`Ctrl + B`) and flash via **ST-Link V2** (`STM32CubeIDE` or `STM32CubeProgrammer`).

### 2. Flash ESP32 (Arduino IDE)
1. Install **`PubSubClient`** by Nick O'Leary from Arduino Library Manager.
2. Copy [`esp32_wifi_mqtt/secrets.example.h`](esp32_wifi_mqtt/secrets.example.h) to `esp32_wifi_mqtt/secrets.h` and enter your 2.4 GHz WiFi SSID/password.
3. Open [`esp32_wifi_mqtt/esp32_wifi_mqtt.ino`](esp32_wifi_mqtt/esp32_wifi_mqtt.ino), unplug external 5V power, and upload via USB-C.

### 3. Run the Web Dashboard or Build Windows `.exe`
- **Web Dashboard (Windows 1-click):** Run `MoWebGiamSat.bat` and open `http://localhost:8080/` (click **Mô phỏng** to try Demo Mode without hardware).
- **Electron Desktop App:**
  ```bash
  npm install
  npm start        # Run desktop app in development
  npm run build    # Build portable Windows executable (dist/AirGuard-Monitor.exe)
  ```

---

## Tóm tắt Đồ án — Hệ thống Đo Chất lượng Không khí Trong nhà (Tiếng Việt)

**Hệ thống Đo & Giám sát Chất lượng Không khí Trong nhà Thông minh** *(giao diện **AirGuard**)* là đồ án hệ thống nhúng & IoT hoàn chỉnh giúp **đo đạc, hiển thị tại chỗ, cảnh báo còi phần cứng và giám sát/điều khiển từ xa qua Internet** 4 thông số môi trường trong nhà: **Nhiệt độ, Độ ẩm, Nồng độ CO₂ và Khí Gas/VOC**.

- **Khối thu thập & hiển thị tại chỗ (`STM32F103C8T6`):** Lập trình bằng C chuẩn HAL trên STM32CubeIDE; tự viết driver đọc **DHT11** bằng Timer `TIM2` (1 µs), đọc **MQ-135** qua `ADC1` có tự động làm nóng & hiệu chuẩn mốc không khí sạch `R0` trong 15 giây đầu, điều khiển **OLED 0.96" (`PB6/PB7`)** qua Soft-I2C tự đảo chiều chân và tự phục hồi khi sụt áp, truyền JSON `115200 bps` sang ESP32 và nhận ngắt UART điều khiển LED `PC13`.
- **Khối cầu nối IoT & còi cảnh báo (`ESP32`):** Kết nối WiFi/MQTT (`broker.emqx.io`) hoàn toàn bất đồng bộ (mất WiFi vẫn đọc STM32 và báo còi bình thường), điều khiển **Module Relay 5V (kích mức cao `H`) + còi SFM-27** ở `GPIO25` theo 3 cấp độ An toàn / Cảnh báo / Nguy hiểm.
- **Giao diện Web & App Desktop Windows (`.exe`):** Bố cục chia 4 màn hình trực quan với 4 linh vật Chibi đổi biểu cảm theo trạng thái, biểu đồ thời gian thực, hỗ trợ đồng thời **Internet MQTT (WiFi/4G)**, **cổng USB COM (Web Serial)**, xuất file nhật ký **CSV** và chế độ **Mô phỏng** độc lập.
- Chi tiết sơ đồ nối dây & kiểm tra nguồn an toàn xem tại: **[`SO_DO_NOI_DAY.md`](SO_DO_NOI_DAY.md)**.

---

## Author & License

- **Author:** [@phtun206](https://github.com/phtun206)
- **License:** Licensed under the **MIT License** — see [`LICENSE`](LICENSE) for details.
