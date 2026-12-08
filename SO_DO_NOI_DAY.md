# Sơ Đồ Đấu Dây Chi Tiết — Đồ Án AirGuard (STM32F103 + ESP32 + Relay Còi)

> Khớp 100% với code STM32 (`airguard.h` / `airguard.c` / `stm32_airguard.ino`), code ESP32 (`esp32_wifi_mqtt.ino`) và Web/App (`AirGuard-Monitor.exe`).

---

## 1. Sơ đồ khối tổng quan
```text
[Nguồn 5V-2A / Hạ áp 5.0V] ──► [Domino 4 chân] ──► Đường 5V chung & GND chung

[DHT11 (PA1)] ───┐                             ┌──► [OLED 0.96" I2C (PB6/PB7)]
                 ├──► [STM32F103C8T6] ─────────┤
[MQ-135 (PA0)] ──┘     (LED demo PC13)         └──► (UART1 PA9/PA10, 115200)
                                                              │
                                                              ▼ (UART2 GPIO16/17)
                                                          [ESP32]
                                                        ┌────┴────┐
                                                        ▼         ▼
                                             (GPIO25 -> IN)   (WiFi / MQTT / USB COM)
                                          [Module Relay 5V]       │
                                              (Jumper H)          ▼
                                                  │         [Web / App .exe]
                                                  ▼
                                           [Còi báo SFM-27]
```

---

## 2. Sơ đồ cấp nguồn (5V · 3.3V · GND)

| Đường nguồn | Điểm xuất | Nối đến các chân | Lưu ý quan trọng |
| :--- | :--- | :--- | :--- |
| **`5V` chung** *(dây Đỏ)* | `OUT+` mạch hạ áp `5.0V` (hoặc nguồn `5V - 2A`) → 2 chân `+` Domino | 1. STM32 **`5V`**<br>2. ESP32 **`VIN`** *(hoặc `5V`)*<br>3. MQ-135 **`VCC`**<br>4. Relay **`DC+`**<br>5. Relay **`COM`** *(chân giữa)* | Tổng dòng cả mạch ~570–650mA → dùng nguồn `5V-2A` hoặc Buck `LM2596` chỉnh đúng `5.0V`. |
| **`3.3V`** *(dây Vàng/Trắng)* | Chân **`3.3`** của **STM32** | 1. DHT11 **`VCC`** (`+`)<br>2. OLED 0.96" **`VCC`** | **TUYỆT ĐỐI KHÔNG** nối chập sang chân `3V3` của ESP32! |
| **`GND` chung** *(dây Đen)* | `OUT-` mạch hạ áp → 2 chân `-` Domino | 1. STM32 **`G`**<br>2. ESP32 **`GND`**<br>3. MQ-135 **`GND`**<br>4. DHT11 **`GND`** (`-`)<br>5. OLED 0.96" **`GND`**<br>6. Relay **`DC-`**<br>7. **Dây ĐEN (`-`)** Còi báo | Bắt buộc nối thông chung mass giữa tất cả các khối. |

---

## 3. Cảm biến & Màn hình → STM32F103C8T6 (Blue Pill)

| Linh kiện | Chân trên module | Nối vào chân STM32 / Nguồn | Ghi chú |
| :--- | :--- | :--- | :--- |
| **MQ-135** *(CO₂ & Gas)* | `VCC` | Đường **`5V` chung** | Bắt buộc 5V để đốt nóng đầu dò (~160mA) |
| **MQ-135** | `GND` | Đường **`GND` chung** | — |
| **MQ-135** | `AO` | STM32 **`PA0`** (`ADC1_IN0`) | Nối thẳng theo mạch thực tế |
| **MQ-135** | `DO` | **Bỏ trống** | Không sử dụng |
| **DHT11** *(Nhiệt độ & Độ ẩm)* | `VCC` (`+`) | STM32 **`3.3`** (3.3V) | Soi kỹ ký hiệu `+` / `-` trên module |
| **DHT11** | `DATA` (`OUT`/`S`) | STM32 **`PA1`** | Module có sẵn trở kéo lên |
| **DHT11** | `GND` (`-`) | Đường **`GND` chung** | — |
| **OLED 0.96" I2C** | `VCC` | STM32 **`3.3`** (3.3V) | **Cẩn thận:** có loại đảo `GND–VCC` với `VCC–GND`! |
| **OLED 0.96" I2C** | `GND` | Đường **`GND` chung** | — |
| **OLED 0.96" I2C** | `SCL` | STM32 **`PB6`** (`I2C1_SCL`) | — |
| **OLED 0.96" I2C** | `SDA` | STM32 **`PB7`** (`I2C1_SDA`) | — |
| **LED điều khiển demo** | Onboard Blue Pill | STM32 **`PC13`** *(tích hợp sẵn)* | Sáng mức thấp (`LOW`), tắt mức cao (`HIGH`) |

---

## 4. Giao tiếp UART giữa STM32F103 ↔ ESP32 (Nối chéo — `115200 bps`)

| Chân STM32F103 | Nối chéo sang chân ESP32 (30 chân) | Chức năng |
| :--- | :--- | :--- |
| **`PA9`** (`TX1`) | **`GPIO 16`** (`G16` / `RX2`) | STM32 gửi JSON (`temp, hum, co2, gas, relay`) sang ESP32 |
| **`PA10`** (`RX1`) | **`GPIO 17`** (`G17` / `TX2`) | ESP32 gửi lệnh điều khiển (`CMD:RELAY:1/0`) từ Web về STM32 |

---

## 5. Module 1 Relay 5V (Kích H/L) & Còi báo SFM-27 → ESP32

- **Jumper `H/L` trên Module Relay đỏ:** Cắm cố định ở vị trí **`H`** *(High — kích mức cao)*.

### Phía đầu vào điều khiển (Domino 3 chân `DC+`, `DC-`, `IN`)
| Chân Module Relay | Nối đến | Ghi chú |
| :--- | :--- | :--- |
| **`DC+`** | Đường **`5V` chung** | Nguồn nuôi cuộn hút relay |
| **`DC-`** | Đường **`GND` chung** | Nối chung mass với ESP32 |
| **`IN`** | **ESP32 `GPIO 25`** (`D25` / `G25`) | `HIGH` = đóng relay (còi kêu), `LOW` = nhả relay (còi tắt) |

### Phía đầu ra tải (Domino 3 chân `NO`, `COM`, `NC`)
| Chân Module Relay / Còi | Nối đến | Ghi chú |
| :--- | :--- | :--- |
| **`COM`** *(chân giữa)* | Đường **`5V` chung** *(hoặc `+12V` nếu còi 12V)* | Cấp dương nguồn vào tiếp điểm |
| **`NO`** *(Thường mở)* | **Dây ĐỎ (`+`) của Còi báo** | Chỉ nối điện sang còi khi báo động |
| **`NC`** *(Thường đóng)* | **BỎ TRỐNG HOÀN TOÀN** | **Tuyệt đối không đấu dây nào vào `NC`!** |
| **Dây ĐEN (`-`) của Còi báo** | Đường **`GND` chung** | Về thẳng mass, không đi qua Relay |

---

## 6. Nạp code STM32 bằng ST-Link V2 *(Nối thẳng — chỉ cắm khi nạp)*

> Khuyến nghị **nhấc rời Blue Pill ra khỏi đế cắm** trước khi nối ST-Link để tránh quá tải chân 3.3V. Jumper **`BOOT0 = 0`, `BOOT1 = 0`**.

| ST-Link V2 | Blue Pill (4 chân đuôi board) |
| :--- | :--- |
| `3.3V` | `3.3V` |
| `GND` | `GND` |
| `SWDIO` | `SWDIO` (`DIO`) |
| `SWCLK` | `SWCLK` (`CLK`) |

---

## 7. Checklist kiểm tra trước khi cấp điện (chống chập & cháy)
1. **Rút hết linh kiện rời** (STM32, ESP32, OLED, DHT11, Relay), bật đồng hồ thang **thông mạch (kêu tít)** đo:
   - `5V chung` ↔ `GND chung`: phải **IM RE**.
   - `3.3V (lỗ STM32)` ↔ `GND chung`: phải **IM RE**.
   - `5V chung` ↔ `3.3V`: phải **IM RE**.
2. Kiểm tra chiều cắm STM32 & ESP32: đọc đúng chữ `5V / G / 3.3` (STM32) và `VIN / GND` (ESP32) khớp với dây hàn dưới đế cắm, không cắm lệch 1 chân hay xoay ngược 180°.
3. **Không cấp đồng thời** nguồn 5V ngoài ở Domino và cáp USB-C cắm máy tính vào ESP32 (rút Domino ra mỗi khi cắm USB nạp code).
4. Kiểm tra **Jumper Relay đã cắm ở `H`** và chân **`NC` để trống**.
5. Chờ MQ-135 làm nóng tối thiểu **20–60 giây** sau khi cấp điện để số đo `CO2` & `GAS` ổn định.
