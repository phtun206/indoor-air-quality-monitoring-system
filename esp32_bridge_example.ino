/*
 * AirGuard ESP32 Bridge (UART2 <-> USB COM)
 * - Nhan chuoi JSON tu STM32F103 qua UART2 (RX=GPIO16, TX=GPIO17) -> day ra cong COM (115200) len Web
 * - Nhan lenh tu Web qua cong COM (CMD:RELAY:1 / CMD:RELAY:0) -> day xuong STM32 qua UART2
 *
 * Dinh dang JSON chuan tu STM32 gui sang ESP32:
 *   {"temp":28.5,"hum":65.0,"co2":450,"gas":120,"relay":0}
 *
 * Doi TEST_MODE = 1 neu ban muon test rieng ESP32 voi trang Web truoc khi noi STM32.
 */

#define TEST_MODE 0

#define RXD2 16
#define TXD2 17

int testRelay = 0;
unsigned long lastSend = 0;

void setup() {
  Serial.begin(115200);
  Serial2.begin(115200, SERIAL_8N1, RXD2, TXD2);
}

void loop() {
#if TEST_MODE
  // Che do test rieng ESP32 khong can STM32
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.indexOf("CMD:RELAY:1") >= 0) testRelay = 1;
    else if (cmd.indexOf("CMD:RELAY:0") >= 0) testRelay = 0;
  }
  if (millis() - lastSend >= 1500) {
    lastSend = millis();
    float temp = 26.5 + (random(-20, 45) / 10.0);
    float hum  = 58.0 + (random(-40, 60) / 10.0);
    int co2    = 460 + random(0, 350);
    int gas    = 90  + random(0, 180);
    Serial.printf("{\"temp\":%.1f,\"hum\":%.1f,\"co2\":%d,\"gas\":%d,\"relay\":%d}\n",
                  temp, hum, co2, gas, testRelay);
  }
#else
  // 1. Nhan du lieu tu STM32 qua UART2 -> gui len Web qua cong COM (USB)
  if (Serial2.available()) {
    String dataFromSTM32 = Serial2.readStringUntil('\n');
    dataFromSTM32.trim();
    if (dataFromSTM32.length() > 0) {
      Serial.println(dataFromSTM32);
    }
  }

  // 2. Nhan lenh dieu khien tu Web qua cong COM -> gui xuong STM32 qua UART2
  if (Serial.available()) {
    String cmdFromWeb = Serial.readStringUntil('\n');
    cmdFromWeb.trim();
    if (cmdFromWeb.length() > 0) {
      Serial2.println(cmdFromWeb);
    }
  }
#endif
}
