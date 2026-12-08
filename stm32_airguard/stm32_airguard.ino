/*
 * ============================================================================
 * AirGuard STM32F103C8T6 (Blue Pill) — Nap bang Arduino IDE
 * ============================================================================
 * Phan cung theo so do mach da chot:
 *   - DHT11 (Nhiet do & Do am) : DATA -> PA1  (VCC 3.3V)
 *   - MQ-135 (CO2 & Khi Gas)   : AO   -> PA0  (VCC 5V, noi thang khong cau phan ap)
 *   - (Tuy chon) MQ-2 rieng    : AO   -> PA2  (bat USE_SEPARATE_MQ2 = 1 neu co gan them)
 *   - OLED 0.96" I2C (SSD1306) : SCL  -> PB6, SDA -> PB7 (VCC 3.3V, dia chi 0x3C)
 *   - UART1 <-> ESP32 UART2    : PA9 (TX1) -> ESP32 GPIO16 (RX2)
 *                                PA10 (RX1) -> ESP32 GPIO17 (TX2), 115200 bps
 *   - LED dieu khien demo      : PC13 (LED tich hop tren Blue Pill, muc THAP = SANG)
 *
 * Thu vien can cai trong Arduino IDE (Library Manager):
 *   1. DHT sensor library      (tac gia: Adafruit) + Adafruit Unified Sensor
 *   2. Adafruit SSD1306        (tac gia: Adafruit)
 *   3. Adafruit GFX Library    (tac gia: Adafruit)
 *
 * Goi Board can cai (Preferences -> Additional Boards Manager URLs):
 *   https://github.com/stm32duino/BoardManagerFiles/raw/main/package_stmicroelectronics_index.json
 *   -> Boards Manager -> cai "STM32 MCU based boards" (STMicroelectronics)
 *   -> Chon Board: Generic STM32F1 series -> Board part number: BluePill F103C8
 * ============================================================================
 */

#include <Wire.h>
#include <math.h>
#include <DHT.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ===================== 1. CAU HINH CHAN & CAM BIEN =====================
#define DHT_PIN            PA1
#define DHT_TYPE           DHT11
#define MQ135_PIN          PA0
#define MQ2_PIN            PA2          // Chi dung khi USE_SEPARATE_MQ2 = 1
#define LED_CTRL_PIN       PC13         // Blue Pill LED onboard (LOW = SANG, HIGH = TAT)

#define USE_SEPARATE_MQ2   0            // 0 = uoc luong ca CO2 & Gas tu MQ-135 | 1 = doc Gas tu MQ-2 o PA2
#define TEMP_OFFSET_C      0.0f         // Bu nhiet (vd: -2.5f) neu cuon say MQ-135 lam DHT11 nong hon thuc te
#define MQ135_RL_KOHM      10.0f        // Dien tro tai RL tren module MQ-135 (thuong 10k hoac 1k)
#define MQ135_R0_KOHM      76.63f       // Gia tri R0 hieu chuan o khong khi sach

#define OLED_WIDTH         128
#define OLED_HEIGHT        64
#define OLED_ADDR          0x3C

#define UART_BAUD          115200
#define SEND_INTERVAL_MS   1500         // Chu ky gui JSON sang ESP32 (1.5 giay — chuan cho DHT11)

// ===================== 2. KHOI TAO UART1 (PA9 / PA10) ==================
#if defined(ARDUINO_ARCH_STM32)
  // Core chinh hang STMicroelectronics (stm32duino): RX = PA10, TX = PA9
  HardwareSerial EspSerial(PA10, PA9);
#else
  // Core Roger Clark (STM32F1xx): Serial1 mac dinh la PA9 / PA10
  #define EspSerial Serial1
#endif

DHT dht(DHT_PIN, DHT_TYPE);
Adafruit_SSD1306 display(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);

// ===================== BIEN TOAN CUC ===================================
bool oledReady = false;
float curTemp = 26.0f;
float curHum  = 60.0f;
int curCo2    = 420;
int curGas    = 90;
int relayState = 0;

unsigned long lastSendMs = 0;
String rxBuffer = "";

// ===================== DOC ADC TRUNG BINH CHONG NHIEU ==================
float readPinVoltage3V3(uint8_t pin) {
  uint32_t sum = 0;
  const int SAMPLES = 16;
  for (int i = 0; i < SAMPLES; i++) {
    sum += analogRead(pin);
    delayMicroseconds(200);
  }
  float adcAvg = (float)sum / (float)SAMPLES;
  // Noi thang AO -> PA0 (khong dung cau phan ap), ADC 12-bit (0..4095), Vref = 3.3V
  float v = (adcAvg / 4095.0f) * 3.3f;
  if (v < 0.08f) v = 0.08f;
  if (v > 3.25f) v = 3.25f;
  return v;
}

// ===================== TINH CO2 & KHI GAS TU MQ-135 ====================
void readAirSensors(int &outCo2, int &outGas) {
  float voltage = readPinVoltage3V3(MQ135_PIN);
  // Tinh dien tro cam bien Rs (nguon cap MQ-135 la 5V)
  float rs = ((5.0f - voltage) / voltage) * MQ135_RL_KOHM;
  float ratio = rs / MQ135_R0_KOHM;
  if (ratio < 0.05f) ratio = 0.05f;

  // 1. Uoc luong CO2 (ppm) theo duong cong dac tinh MQ-135
  float co2 = 116.6020682f * powf(ratio, -2.769034857f);
  if (co2 < 350.0f)  co2 = 350.0f;
  if (co2 > 5000.0f) co2 = 5000.0f;
  outCo2 = (int)(co2 + 0.5f);

#if USE_SEPARATE_MQ2
  // 2a. Neu co gan them cam bien MQ-2 rieng o PA2
  float vGas = readPinVoltage3V3(MQ2_PIN);
  float rsGas = ((5.0f - vGas) / vGas) * 10.0f;
  float ratioGas = rsGas / 9.83f;
  if (ratioGas < 0.05f) ratioGas = 0.05f;
  float gasPpm = 574.25f * powf(ratioGas, -2.222f);
  if (gasPpm < 0.0f)    gasPpm = 0.0f;
  if (gasPpm > 1500.0f) gasPpm = 1500.0f;
  outGas = (int)(gasPpm + 0.5f);
#else
  // 2b. Uoc luong chi so khi Gas / VOC tu chinh MQ-135 (khong khi sach ~80-150 ppm, tang manh khi co gas/con)
  float gasPpm = 102.2f * powf(ratio, -2.473f);
  if (gasPpm < 20.0f)   gasPpm = 20.0f;
  if (gasPpm > 1500.0f) gasPpm = 1500.0f;
  outGas = (int)(gasPpm + 0.5f);
#endif
}

// ===================== DIEU KHIEN LED PC13 (MUC THAP) ==================
void applyRelayOutput(int state) {
  relayState = state ? 1 : 0;
  // LED tich hop PC13 tren Blue Pill sang o muc LOW, tat o muc HIGH
  digitalWrite(LED_CTRL_PIN, relayState ? LOW : HIGH);
}

// ===================== GUI CHUOI JSON SANG ESP32 =======================
void sendJsonToEsp32() {
  char txBuf[128];
  // Tinh phan nguyen/thap phan thu cong de tranh loi printf float tren mot so ban STM32 core
  int t10 = (int)roundf(curTemp * 10.0f);
  int h10 = (int)roundf(curHum * 10.0f);

  snprintf(txBuf, sizeof(txBuf),
           "{\"temp\":%d.%d,\"hum\":%d.%d,\"co2\":%d,\"gas\":%d,\"relay\":%d}\n",
           t10 / 10, abs(t10 % 10),
           h10 / 10, abs(h10 % 10),
           curCo2, curGas, relayState);

  EspSerial.print(txBuf);
}

// ===================== HIEN THI LEN OLED 0.96" I2C =====================
void updateOled() {
  if (!oledReady) return;

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  // Tieu de + trang thai dieu khien
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("AIRGUARD STM32");
  display.setCursor(92, 0);
  display.print(relayState ? "[BAT]" : "[TAT]");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  // Dong 1: Nhiet do & Do am
  display.setCursor(0, 15);
  display.print("T:");
  display.print(curTemp, 1);
  display.print("C  H:");
  display.print(curHum, 0);
  display.print("%");

  // Dong 2: CO2
  display.setCursor(0, 29);
  display.print("CO2: ");
  display.print(curCo2);
  display.print(" ppm");

  // Dong 3: Khi Gas
  display.setCursor(0, 41);
  display.print("GAS: ");
  display.print(curGas);
  display.print(" ppm");

  // Thanh trang thai canh bao
  display.drawLine(0, 52, 127, 52, SSD1306_WHITE);
  display.setCursor(0, 55);
  if (curCo2 >= 1200 || curGas >= 700 || curTemp >= 37.0f || curTemp <= 14.0f || curHum >= 85.0f || curHum <= 30.0f) {
    display.print("TT: NGUY HIEM !!!");
  } else if (curCo2 >= 800 || curGas >= 300 || curTemp >= 32.0f || curTemp <= 18.0f || curHum >= 70.0f || curHum <= 40.0f) {
    display.print("TT: CANH BAO !");
  } else {
    display.print("TT: AN TOAN");
  }

  display.display();
}

// ===================== NHAN LENH TU ESP32 QUA UART1 ====================
void pollCommandsFromEsp32() {
  while (EspSerial.available()) {
    char c = (char)EspSerial.read();
    if (c == '\n') {
      rxBuffer.trim();
      if (rxBuffer.indexOf("CMD:RELAY:1") >= 0) {
        applyRelayOutput(1);
        updateOled();
        sendJsonToEsp32();   // Phan hoi ngay trang thai moi len Web
      } else if (rxBuffer.indexOf("CMD:RELAY:0") >= 0) {
        applyRelayOutput(0);
        updateOled();
        sendJsonToEsp32();
      }
      rxBuffer = "";
    } else if (c != '\r') {
      if (rxBuffer.length() < 64) rxBuffer += c;
    }
  }
}

// ===================== SETUP & LOOP ====================================
void setup() {
  pinMode(LED_CTRL_PIN, OUTPUT);
  applyRelayOutput(0);

  pinMode(MQ135_PIN, INPUT_ANALOG);
#if USE_SEPARATE_MQ2
  pinMode(MQ2_PIN, INPUT_ANALOG);
#endif

#if defined(ARDUINO_ARCH_STM32)
  // Bat buoc dat 12-bit (0..4095) vi stm32duino mac dinh la 10-bit
  analogReadResolution(12);
#endif

  // Khoi tao UART1 giao tiep voi ESP32 (PA9=TX1, PA10=RX1)
  EspSerial.begin(UART_BAUD);

  // Khoi tao DHT11 (PA1)
  dht.begin();

  // Khoi tao OLED I2C1 (PB6=SCL, PB7=SDA)
  Wire.begin();
  if (display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    oledReady = true;
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(16, 18);
    display.println("AIRGUARD STM32");
    display.setCursor(10, 34);
    display.println("Dang lam nong MQ135");
    display.display();
  }

  delay(800);
}

void loop() {
  // 1. Luon lang nghe lenh dieu khien tu ESP32 / Web
  pollCommandsFromEsp32();

  // 2. Dinh ky 1.5 giay doc cam bien -> hien OLED -> gui JSON sang ESP32
  unsigned long now = millis();
  if (now - lastSendMs >= SEND_INTERVAL_MS) {
    lastSendMs = now;

    // Doc DHT11 (bo qua neu lan doc bi loi NaN, giu lai gia tri cu)
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t) && t > -10.0f && t < 80.0f) {
      curTemp = t + TEMP_OFFSET_C;
    }
    if (!isnan(h) && h >= 0.0f && h <= 100.0f) {
      curHum = h;
    }

    // Doc MQ-135 tinh CO2 & Khi Gas
    readAirSensors(curCo2, curGas);

    // Cap nhat OLED tai cho
    updateOled();

    // Gui chuoi JSON sang ESP32 -> Internet MQTT / Cong COM -> Web & App
    sendJsonToEsp32();
  }
}
