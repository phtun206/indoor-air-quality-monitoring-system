#include "airguard.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>

#ifndef AG_DHT_PORT
#define AG_DHT_PORT          GPIOA
#define AG_DHT_PIN           GPIO_PIN_1
#endif
#ifndef AG_LED_PORT
#define AG_LED_PORT          GPIOC
#define AG_LED_PIN           GPIO_PIN_13
#endif
#ifndef AG_SEND_INTERVAL_MS
#define AG_SEND_INTERVAL_MS  1500U
#endif
#ifndef AG_TEMP_OFFSET_C
#define AG_TEMP_OFFSET_C     0.0f
#endif
#ifndef AG_MQ135_RL_KOHM
#define AG_MQ135_RL_KOHM     10.0f
#endif
#ifndef AG_MQ135_R0_KOHM
#define AG_MQ135_R0_KOHM     76.63f
#endif

#ifndef AG_OLED_PORT
#define AG_OLED_PORT         GPIOB
#endif

/* ===================== BIEN NOI BO ========================================= */
static ADC_HandleTypeDef  *s_hadc  = NULL;
static TIM_HandleTypeDef  *s_htim  = NULL;
static UART_HandleTypeDef *s_huart = NULL;

static uint8_t  s_oledAddr   = 0x78; /* 0x3C << 1 */
static bool     s_oledLocked = false; /* true neu do thay ACK, false van EP GUI khong bo qua! */
static uint8_t  s_oledBuf[1024];     /* 128 x 64 / 8 */
static uint16_t s_sclPin     = GPIO_PIN_6; /* PB6 */
static uint16_t s_sdaPin     = GPIO_PIN_7; /* PB7 */

static float    s_temp       = 26.0f;
static float    s_hum        = 60.0f;
static bool     s_dhtOk      = false;
static uint16_t s_co2        = 420;
static uint16_t s_gas        = 100;
static float    s_lastPa0V   = 0.0f;
static uint8_t  s_relay      = 0;
static float    s_mq135R0    = AG_MQ135_R0_KOHM;
static uint32_t s_bootTickMs = 0;

static uint32_t s_lastSendMs = 0;

/* Bo dem nhan ngat UART1 tu ESP32 */
static uint8_t  s_rxByte     = 0;
static char     s_rxBuf[64];
static uint8_t  s_rxIdx      = 0;
static volatile uint8_t s_cmdReady = 0;
static char     s_cmdLine[64];

/* ===================== FONT 5x7 ASCII (32..95) ============================= */
static const uint8_t FONT5X7[64][5] = {
  {0x00,0x00,0x00,0x00,0x00}, /* ' ' */
  {0x00,0x00,0x5F,0x00,0x00}, /* '!' */
  {0x00,0x07,0x00,0x07,0x00}, /* '"' */
  {0x14,0x7F,0x14,0x7F,0x14}, /* '#' */
  {0x24,0x2A,0x7F,0x2A,0x12}, /* '$' */
  {0x23,0x13,0x08,0x64,0x62}, /* '%' */
  {0x36,0x49,0x55,0x22,0x50}, /* '&' */
  {0x00,0x05,0x03,0x00,0x00}, /* ''' */
  {0x00,0x1C,0x22,0x41,0x00}, /* '(' */
  {0x00,0x41,0x22,0x1C,0x00}, /* ')' */
  {0x14,0x08,0x3E,0x08,0x14}, /* '*' */
  {0x08,0x08,0x3E,0x08,0x08}, /* '+' */
  {0x00,0x50,0x30,0x00,0x00}, /* ',' */
  {0x08,0x08,0x08,0x08,0x08}, /* '-' */
  {0x00,0x60,0x60,0x00,0x00}, /* '.' */
  {0x20,0x10,0x08,0x04,0x02}, /* '/' */
  {0x3E,0x51,0x49,0x45,0x3E}, /* '0' */
  {0x00,0x42,0x7F,0x40,0x00}, /* '1' */
  {0x42,0x61,0x51,0x49,0x46}, /* '2' */
  {0x21,0x41,0x45,0x4B,0x31}, /* '3' */
  {0x18,0x14,0x12,0x7F,0x10}, /* '4' */
  {0x27,0x45,0x45,0x45,0x39}, /* '5' */
  {0x3C,0x4A,0x49,0x49,0x30}, /* '6' */
  {0x01,0x71,0x09,0x05,0x03}, /* '7' */
  {0x36,0x49,0x49,0x49,0x36}, /* '8' */
  {0x06,0x49,0x49,0x29,0x1E}, /* '9' */
  {0x00,0x36,0x36,0x00,0x00}, /* ':' */
  {0x00,0x56,0x36,0x00,0x00}, /* ';' */
  {0x08,0x14,0x22,0x41,0x00}, /* '<' */
  {0x14,0x14,0x14,0x14,0x14}, /* '=' */
  {0x00,0x41,0x22,0x14,0x08}, /* '>' */
  {0x02,0x01,0x51,0x09,0x06}, /* '?' */
  {0x32,0x49,0x79,0x41,0x3E}, /* '@' */
  {0x7E,0x11,0x11,0x11,0x7E}, /* 'A' */
  {0x7F,0x49,0x49,0x49,0x36}, /* 'B' */
  {0x3E,0x41,0x41,0x41,0x22}, /* 'C' */
  {0x7F,0x41,0x41,0x22,0x1C}, /* 'D' */
  {0x7F,0x49,0x49,0x49,0x41}, /* 'E' */
  {0x7F,0x09,0x09,0x09,0x01}, /* 'F' */
  {0x3E,0x41,0x49,0x49,0x7A}, /* 'G' */
  {0x7F,0x08,0x08,0x08,0x7F}, /* 'H' */
  {0x00,0x41,0x7F,0x41,0x00}, /* 'I' */
  {0x20,0x40,0x41,0x3F,0x01}, /* 'J' */
  {0x7F,0x08,0x14,0x22,0x41}, /* 'K' */
  {0x7F,0x40,0x40,0x40,0x40}, /* 'L' */
  {0x7F,0x02,0x0C,0x02,0x7F}, /* 'M' */
  {0x7F,0x04,0x08,0x10,0x7F}, /* 'N' */
  {0x3E,0x41,0x41,0x41,0x3E}, /* 'O' */
  {0x7F,0x09,0x09,0x09,0x06}, /* 'P' */
  {0x3E,0x41,0x51,0x21,0x5E}, /* 'Q' */
  {0x7F,0x09,0x19,0x29,0x46}, /* 'R' */
  {0x46,0x49,0x49,0x49,0x31}, /* 'S' */
  {0x01,0x01,0x7F,0x01,0x01}, /* 'T' */
  {0x3F,0x40,0x40,0x40,0x3F}, /* 'U' */
  {0x1F,0x20,0x40,0x20,0x1F}, /* 'V' */
  {0x3F,0x40,0x38,0x40,0x3F}, /* 'W' */
  {0x63,0x14,0x08,0x14,0x63}, /* 'X' */
  {0x07,0x08,0x70,0x08,0x07}, /* 'Y' */
  {0x61,0x51,0x49,0x45,0x43}, /* 'Z' */
  {0x00,0x7F,0x41,0x41,0x00}, /* '[' */
  {0x02,0x04,0x08,0x10,0x20}, /* '\' */
  {0x00,0x41,0x41,0x7F,0x00}, /* ']' */
  {0x04,0x02,0x01,0x02,0x04}, /* '^' */
  {0x40,0x40,0x40,0x40,0x40}  /* '_' */
};

/* ===================== DELAY MICRO-GIAY AN TOAN (KHONG TREO) =============== */
static void delay_us(uint16_t us) {
  if (s_htim != NULL) {
    __HAL_TIM_SET_COUNTER(s_htim, 0);
    uint32_t guard = (uint32_t)us * 80U + 100U;
    while (__HAL_TIM_GET_COUNTER(s_htim) < us && guard > 0U) {
      guard--;
    }
  } else {
    for (volatile uint32_t i = 0; i < (uint32_t)us * 12U; i++) {
      __NOP();
    }
  }
}

/* ===================== DRIVER DHT11 (PA1) ================================== */
static void dht_set_output(void) {
  GPIO_InitTypeDef g = {0};
  g.Pin   = AG_DHT_PIN;
  g.Mode  = GPIO_MODE_OUTPUT_PP;
  g.Pull  = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(AG_DHT_PORT, &g);
}

static void dht_set_input(void) {
  GPIO_InitTypeDef g = {0};
  g.Pin  = AG_DHT_PIN;
  g.Mode = GPIO_MODE_INPUT;
  g.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(AG_DHT_PORT, &g);
}

static bool dht_wait_level(GPIO_PinState level, uint16_t timeout_us) {
  if (s_htim == NULL) return false;
  __HAL_TIM_SET_COUNTER(s_htim, 0);
  uint32_t guard = (uint32_t)timeout_us * 80U + 100U;
  while (HAL_GPIO_ReadPin(AG_DHT_PORT, AG_DHT_PIN) != level) {
    if (__HAL_TIM_GET_COUNTER(s_htim) >= timeout_us || guard == 0U) {
      return false;
    }
    guard--;
  }
  return true;
}

static bool DHT11_Read(float *outTemp, float *outHum) {
  uint8_t data[5] = {0};

  dht_set_output();
  HAL_GPIO_WritePin(AG_DHT_PORT, AG_DHT_PIN, GPIO_PIN_RESET);
  HAL_Delay(20);
  HAL_GPIO_WritePin(AG_DHT_PORT, AG_DHT_PIN, GPIO_PIN_SET);
  dht_set_input();
  delay_us(30);

  __disable_irq();
  if (!dht_wait_level(GPIO_PIN_RESET, 120) ||
      !dht_wait_level(GPIO_PIN_SET,   120) ||
      !dht_wait_level(GPIO_PIN_RESET, 120)) {
    __enable_irq();
    return false;
  }

  for (int i = 0; i < 40; i++) {
    if (!dht_wait_level(GPIO_PIN_SET, 100)) {
      __enable_irq();
      return false;
    }
    delay_us(40);
    data[i / 8] <<= 1;
    if (HAL_GPIO_ReadPin(AG_DHT_PORT, AG_DHT_PIN) == GPIO_PIN_SET) {
      data[i / 8] |= 1U;
      if (!dht_wait_level(GPIO_PIN_RESET, 100)) {
        __enable_irq();
        return false;
      }
    }
  }
  __enable_irq();

  uint8_t sum = (uint8_t)(data[0] + data[1] + data[2] + data[3]);
  if (sum != data[4]) return false;

  float hum  = (float)data[0] + ((float)data[1] * 0.1f);
  float temp = (float)data[2] + ((float)(data[3] & 0x7F) * 0.1f);
  if (data[3] & 0x80) temp = -temp;

  if (hum <= 0.0f || hum > 100.0f || temp < -10.0f || temp > 80.0f) {
    return false;
  }

  *outHum  = hum;
  *outTemp = temp + AG_TEMP_OFFSET_C;
  return true;
}

/* ===================== DRIVER MQ-135 (ADC1_IN0 / PA0) ====================== */
static float MQ135_ReadVoltage(void) {
  if (s_hadc == NULL) return 1.0f;
  uint32_t sum = 0;
  int valid = 0;
  const int SAMPLES = 16;

  for (int i = 0; i < SAMPLES; i++) {
    HAL_ADC_Start(s_hadc);
    if (HAL_ADC_PollForConversion(s_hadc, 10) == HAL_OK) {
      sum += HAL_ADC_GetValue(s_hadc);
      valid++;
    }
    HAL_ADC_Stop(s_hadc);
    delay_us(150);
  }

  float adcAvg = (valid > 0) ? ((float)sum / (float)valid) : 0.0f;
  float voltage = (adcAvg / 4095.0f) * 3.3f;
  if (voltage < 0.08f) voltage = 0.08f;
  if (voltage > 3.25f) voltage = 3.25f;
  s_lastPa0V = voltage;
  return voltage;
}

static float MQ135_VoltageToRs(float voltage) {
  return ((5.0f - voltage) / voltage) * AG_MQ135_RL_KOHM;
}

static void MQ135_CalibrateInitial(void) {
  float vSum = 0.0f;
  for (int i = 0; i < 8; i++) {
    vSum += MQ135_ReadVoltage();
    HAL_Delay(10);
  }
  float rsClean = MQ135_VoltageToRs(vSum / 8.0f);
  float r0 = rsClean / 0.6295f;
  if (r0 > 1.0f && r0 < 5000.0f) {
    s_mq135R0 = r0;
  }
}

static void MQ135_Read(uint16_t *outCo2, uint16_t *outGas) {
  float voltage = MQ135_ReadVoltage();
  float rs = MQ135_VoltageToRs(voltage);
  float cleanR0 = rs / 0.6295f;

  uint32_t elapsedMs = HAL_GetTick() - s_bootTickMs;
  if (elapsedMs < 15000U) {
    /* 15 giay dau: day dot MQ-135 dang nong len nen ap PA0 tang manh -> bam sat R0 moi giay */
    if (cleanR0 > 0.5f && cleanR0 < 5000.0f) {
      s_mq135R0 = cleanR0;
    }
    *outCo2 = 420;
    *outGas = 100;
    return;
  }

  /* Sau 15 giay: KHOA moc R0 lai (chi tu chinh rat cham neu khong khi sach hon nua) */
  if (cleanR0 > s_mq135R0) {
    s_mq135R0 = s_mq135R0 * 0.98f + cleanR0 * 0.02f;
  }

  float ratio = rs / s_mq135R0;
  if (ratio < 0.05f) ratio = 0.05f;

  float co2 = 116.6020682f * powf(ratio, -2.769034857f);
  if (co2 < 350.0f)  co2 = 350.0f;
  if (co2 > 5000.0f) co2 = 5000.0f;
  *outCo2 = (uint16_t)(co2 + 0.5f);

  float gas = 32.0f * powf(ratio, -2.473f);
  if (gas < 20.0f)   gas = 20.0f;
  if (gas > 1500.0f) gas = 1500.0f;
  *outGas = (uint16_t)(gas + 0.5f);
}

/* ===================== SOFT-I2C EP HIEN THI TREN PB6 & PB7 ================= */
static inline void sda_mode_out_pp(void) {
  uint32_t shift = (s_sdaPin == GPIO_PIN_6) ? 24U : 28U;
  AG_OLED_PORT->CRL = (AG_OLED_PORT->CRL & ~(0xFU << shift)) | (0x2U << shift); /* Output Push-Pull 2MHz */
}

static inline void sda_mode_in_pu(void) {
  uint32_t shift = (s_sdaPin == GPIO_PIN_6) ? 24U : 28U;
  AG_OLED_PORT->BSRR = s_sdaPin; /* Pull-Up */
  AG_OLED_PORT->CRL = (AG_OLED_PORT->CRL & ~(0xFU << shift)) | (0x8U << shift); /* Input Pull-Up */
}

static void soft_i2c_gpio_init(void) {
  __HAL_RCC_GPIOB_CLK_ENABLE();
  AG_OLED_PORT->BSRR = GPIO_PIN_6 | GPIO_PIN_7;
  GPIO_InitTypeDef g = {0};
  g.Pin   = GPIO_PIN_6 | GPIO_PIN_7;
  g.Mode  = GPIO_MODE_OUTPUT_PP;
  g.Pull  = GPIO_PULLUP;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(AG_OLED_PORT, &g);
  AG_OLED_PORT->BSRR = GPIO_PIN_6 | GPIO_PIN_7;
}

static inline void i2c_scl(GPIO_PinState st) { HAL_GPIO_WritePin(AG_OLED_PORT, s_sclPin, st); }
static inline void i2c_sda(GPIO_PinState st) { HAL_GPIO_WritePin(AG_OLED_PORT, s_sdaPin, st); }

static void soft_i2c_bus_recover(void) {
  sda_mode_in_pu();
  i2c_scl(GPIO_PIN_SET);
  delay_us(10);
  for (int i = 0; i < 9; i++) {
    i2c_scl(GPIO_PIN_RESET);
    delay_us(5);
    i2c_scl(GPIO_PIN_SET);
    delay_us(5);
  }
  sda_mode_out_pp();
  i2c_sda(GPIO_PIN_RESET);
  delay_us(5);
  i2c_scl(GPIO_PIN_SET);
  delay_us(5);
  i2c_sda(GPIO_PIN_SET);
  delay_us(10);
}

static void soft_i2c_start(void) {
  sda_mode_out_pp();
  i2c_sda(GPIO_PIN_SET);
  i2c_scl(GPIO_PIN_SET);
  delay_us(5);
  i2c_sda(GPIO_PIN_RESET);
  delay_us(5);
  i2c_scl(GPIO_PIN_RESET);
  delay_us(3);
}

static void soft_i2c_stop(void) {
  sda_mode_out_pp();
  i2c_sda(GPIO_PIN_RESET);
  delay_us(3);
  i2c_scl(GPIO_PIN_SET);
  delay_us(5);
  i2c_sda(GPIO_PIN_SET);
  delay_us(5);
}

static bool soft_i2c_write_byte(uint8_t byte) {
  sda_mode_out_pp();
  for (uint8_t mask = 0x80; mask != 0; mask >>= 1) {
    i2c_sda((byte & mask) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    delay_us(3);
    i2c_scl(GPIO_PIN_SET);
    delay_us(4);
    i2c_scl(GPIO_PIN_RESET);
    delay_us(3);
  }
  /* Chuyen SDA sang INPUT_PULLUP de doc ACK, nhung KHONG phu thuoc ACK khi gui! */
  sda_mode_in_pu();
  delay_us(3);
  i2c_scl(GPIO_PIN_SET);
  delay_us(4);
  bool ack = ((AG_OLED_PORT->IDR & s_sdaPin) == 0U);
  i2c_scl(GPIO_PIN_RESET);
  delay_us(3);
  sda_mode_out_pp();
  i2c_sda(GPIO_PIN_SET);
  return ack;
}

static bool soft_i2c_probe(uint8_t addr8) {
  soft_i2c_start();
  bool ack = soft_i2c_write_byte(addr8);
  soft_i2c_stop();
  delay_us(10);
  return ack;
}

/* Gui du lieu BAT CHAP ACK (khong bao gio bo qua OLED ke ca khi mat ACK!) */
static void soft_i2c_mem_write_force(uint8_t addr8, uint8_t reg, const uint8_t *data, uint16_t len) {
  soft_i2c_start();
  (void)soft_i2c_write_byte(addr8);
  (void)soft_i2c_write_byte(reg);
  for (uint16_t i = 0; i < len; i++) {
    (void)soft_i2c_write_byte(data[i]);
  }
  soft_i2c_stop();
}

/* ===================== DRIVER OLED KHONG BAO GIO BO QUA ==================== */
static void oled_cmd_force(uint8_t addr8, uint8_t cmd) {
  soft_i2c_mem_write_force(addr8, 0x00, &cmd, 1);
}

static const uint8_t OLED_WAKE_SEQ[] = {
  0x20, 0x02, 0xB0, 0xC8, 0x00, 0x10, 0x40,
  0x81, 0xCF, 0xA1, 0xA6, 0xA8, 0x3F, 0xA4, 0xD3,
  0x00, 0xD5, 0x80, 0xD9, 0xF1, 0xDA, 0x12, 0xDB,
  0x40, 0x8D, 0x14, 0xAF
};

static bool OLED_TryLockPair(void) {
  const uint16_t pairs[2][2] = {
    { GPIO_PIN_6, GPIO_PIN_7 },
    { GPIO_PIN_7, GPIO_PIN_6 }
  };
  const uint8_t addrs[2] = { 0x78, 0x7A };

  soft_i2c_gpio_init();
  for (int p = 0; p < 2; p++) {
    s_sclPin = pairs[p][0];
    s_sdaPin = pairs[p][1];
    soft_i2c_bus_recover();
    for (int a = 0; a < 2; a++) {
      if (soft_i2c_probe(addrs[a])) {
        s_oledAddr   = addrs[a];
        s_oledLocked = true;
        return true;
      }
    }
  }
  return false;
}

static void OLED_PushToPins(uint16_t sclPin, uint16_t sdaPin, uint8_t addr8, bool firstInit) {
  soft_i2c_gpio_init();
  s_sclPin = sclPin;
  s_sdaPin = sdaPin;

  if (firstInit) {
    oled_cmd_force(addr8, 0xAE);
  }
  for (uint32_t i = 0; i < sizeof(OLED_WAKE_SEQ); i++) {
    oled_cmd_force(addr8, OLED_WAKE_SEQ[i]);
  }
  for (uint8_t page = 0; page < 8; page++) {
    oled_cmd_force(addr8, (uint8_t)(0xB0 + page));
    oled_cmd_force(addr8, 0x00);
    oled_cmd_force(addr8, 0x10);
    soft_i2c_mem_write_force(addr8, 0x40, &s_oledBuf[page * 128], 128);
  }
}

static void OLED_Clear(void) {
  memset(s_oledBuf, 0, sizeof(s_oledBuf));
}

static void OLED_DrawPixel(int x, int y) {
  if (x < 0 || x >= 128 || y < 0 || y >= 64) return;
  s_oledBuf[x + (y / 8) * 128] |= (uint8_t)(1U << (y & 7));
}

static void OLED_DrawHLine(int y) {
  for (int x = 0; x < 128; x++) OLED_DrawPixel(x, y);
}

static void OLED_DrawString(int x, int y, const char *str) {
  while (*str) {
    char c = *str++;
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c < 32 || c > 95) c = ' ';
    const uint8_t *glyph = FONT5X7[c - 32];
    for (int col = 0; col < 5; col++) {
      uint8_t bits = glyph[col];
      for (int row = 0; row < 7; row++) {
        if (bits & (1U << row)) {
          OLED_DrawPixel(x + col, y + row);
        }
      }
    }
    x += 6;
    if (x > 123) break;
  }
}

static void OLED_Flush(bool firstInit) {
  static uint8_t s_frameCnt = 0;
  if (!s_oledLocked) {
    OLED_TryLockPair();
  }

  if (s_oledLocked) {
    /* Da xac dinh duoc chieu SCL/SDA -> day thang khong can kiem tra ACK */
    OLED_PushToPins(s_sclPin, s_sdaPin, s_oledAddr, firstInit);
  } else {
    /* KHONG THAY ACK -> KHONG BO QUA! Ep day ca 2 chieu PB6/PB7 & PB7/PB6! */
    OLED_PushToPins(GPIO_PIN_6, GPIO_PIN_7, 0x78, firstInit);
    OLED_PushToPins(GPIO_PIN_7, GPIO_PIN_6, 0x78, firstInit);
    if (firstInit || ((s_frameCnt++ & 3U) == 0U)) {
      OLED_PushToPins(GPIO_PIN_6, GPIO_PIN_7, 0x7A, firstInit);
      OLED_PushToPins(GPIO_PIN_7, GPIO_PIN_6, 0x7A, firstInit);
    }
  }
}

static void OLED_RenderDashboard(void) {
  char line[32];
  int t10  = (int)roundf(s_temp * 10.0f);
  int h0   = (int)roundf(s_hum);
  int v100 = (int)roundf(s_lastPa0V * 100.0f);

  OLED_Clear();
  OLED_DrawString(0, 0, "AIRGUARD STM32");
  OLED_DrawString(96, 0, s_relay ? "[BAT]" : "[TAT]");
  OLED_DrawHLine(10);

  if (s_dhtOk) {
    snprintf(line, sizeof(line), "T:%d.%dC  H:%d%%", t10 / 10, abs(t10 % 10), h0);
    OLED_DrawString(0, 14, line);
  } else {
    OLED_DrawString(0, 14, "DHT11: KIEM TRA PA1");
  }

  snprintf(line, sizeof(line), "CO2: %u PPM", (unsigned)s_co2);
  OLED_DrawString(0, 26, line);

  snprintf(line, sizeof(line), "GAS:%u (%d.%02dV)", (unsigned)s_gas, v100 / 100, abs(v100 % 100));
  OLED_DrawString(0, 38, line);

  OLED_DrawHLine(50);
  if ((HAL_GetTick() - s_bootTickMs) < 15000U) {
    OLED_DrawString(0, 54, "TT: LAM NONG MQ135");
  } else if (s_co2 >= 1200 || s_gas >= 700 || s_temp >= 43.0f || s_temp <= 14.0f || s_hum >= 85.0f || s_hum <= 30.0f) {
    OLED_DrawString(0, 54, "TT: NGUY HIEM !!!");
  } else if (s_co2 >= 800 || s_gas >= 300 || s_temp >= 38.0f || s_temp < 18.0f || s_hum >= 70.0f || s_hum <= 40.0f) {
    OLED_DrawString(0, 54, "TT: CANH BAO !");
  } else {
    OLED_DrawString(0, 54, "TT: AN TOAN");
  }
  OLED_Flush(false);
}

/* ===================== DIEU KHIEN LED PC13 & GUI JSON ====================== */
static void Apply_Relay(uint8_t state) {
  s_relay = state ? 1U : 0U;
  HAL_GPIO_WritePin(AG_LED_PORT, AG_LED_PIN, s_relay ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

static void Pulse_Heartbeat_LED(void) {
  /* Nhay nhe LED PC13 25ms moi 1.5s de bao hieu STM32 dang chay vong lap OK */
  HAL_GPIO_TogglePin(AG_LED_PORT, AG_LED_PIN);
  HAL_Delay(25);
  Apply_Relay(s_relay);
}

static void Send_Json_To_ESP32(void) {
  if (s_huart == NULL) return;
  char txBuf[128];
  int t10 = (int)roundf(s_temp * 10.0f);
  int h10 = (int)roundf(s_hum  * 10.0f);

  int len = snprintf(txBuf, sizeof(txBuf),
                     "{\"temp\":%d.%d,\"hum\":%d.%d,\"co2\":%u,\"gas\":%u,\"relay\":%u}\n",
                     t10 / 10, abs(t10 % 10),
                     h10 / 10, abs(h10 % 10),
                     (unsigned)s_co2, (unsigned)s_gas, (unsigned)s_relay);

  if (len > 0) {
    HAL_UART_Transmit(s_huart, (uint8_t *)txBuf, (uint16_t)len, 100);
  }
}

/* ===================== HAM CONG KHAI ======================================= */
void AirGuard_Init(ADC_HandleTypeDef *hadc,
                   I2C_HandleTypeDef *hi2c,
                   TIM_HandleTypeDef *htim,
                   UART_HandleTypeDef *huart) {
  /* Giai phong I2C1 phan cung tren PB6/PB7 de Soft-I2C chay on dinh & tu dao chieu SCL/SDA */
  if (hi2c != NULL) {
    HAL_I2C_DeInit(hi2c);
  }
  s_hadc  = hadc;
  s_htim  = htim;
  s_huart = huart;

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  Apply_Relay(0);

  if (s_htim != NULL) {
    __HAL_RCC_TIM2_CLK_ENABLE();
    uint32_t timClk = HAL_RCC_GetPCLK1Freq();
    if ((RCC->CFGR & RCC_CFGR_PPRE1) != RCC_CFGR_PPRE1_DIV1) {
      timClk *= 2U;
    }
    uint32_t psc = timClk / 1000000U;
    if (psc > 0U) psc -= 1U;
    __HAL_TIM_SET_PRESCALER(s_htim, psc);
    __HAL_TIM_SET_AUTORELOAD(s_htim, 0xFFFFU);
    s_htim->Instance->EGR = TIM_EGR_UG;
    HAL_TIM_Base_Start(s_htim);
  }

  if (s_hadc != NULL) {
    HAL_ADCEx_Calibration_Start(s_hadc);
  }

  HAL_Delay(400);

  /* Ve san man hinh chao va EP DAY ra OLED ke ca khi khong nhan duoc ACK! */
  OLED_Clear();
  OLED_DrawString(16, 18, "AIRGUARD STM32");
  OLED_DrawString(12, 36, "KHOI DONG OK !");
  s_oledLocked = false;
  OLED_TryLockPair();
  OLED_Flush(true);

  if (s_oledLocked) {
    HAL_GPIO_WritePin(AG_LED_PORT, AG_LED_PIN, GPIO_PIN_RESET);
    HAL_Delay(350);
    HAL_GPIO_WritePin(AG_LED_PORT, AG_LED_PIN, GPIO_PIN_SET);
  } else {
    for (int i = 0; i < 3; i++) {
      HAL_GPIO_WritePin(AG_LED_PORT, AG_LED_PIN, GPIO_PIN_RESET);
      HAL_Delay(100);
      HAL_GPIO_WritePin(AG_LED_PORT, AG_LED_PIN, GPIO_PIN_SET);
      HAL_Delay(120);
    }
  }

  s_bootTickMs = HAL_GetTick();
  MQ135_CalibrateInitial();

  if (s_huart != NULL) {
    HAL_UART_Receive_IT(s_huart, &s_rxByte, 1);
  }

  HAL_Delay(300);
  s_lastSendMs = 0;
}

void AirGuard_Loop(void) {
  if (s_cmdReady) {
    s_cmdReady = 0;
    if (strstr(s_cmdLine, "CMD:RELAY:1") != NULL) {
      Apply_Relay(1);
      OLED_RenderDashboard();
      Send_Json_To_ESP32();
    } else if (strstr(s_cmdLine, "CMD:RELAY:0") != NULL) {
      Apply_Relay(0);
      OLED_RenderDashboard();
      Send_Json_To_ESP32();
    }
  }

  uint32_t now = HAL_GetTick();
  if (now - s_lastSendMs >= AG_SEND_INTERVAL_MS) {
    s_lastSendMs = now;

    float t = 0.0f, h = 0.0f;
    if (DHT11_Read(&t, &h)) {
      s_temp  = t;
      s_hum   = h;
      s_dhtOk = true;
    }

    MQ135_Read(&s_co2, &s_gas);
    OLED_RenderDashboard();
    Send_Json_To_ESP32();
    Pulse_Heartbeat_LED();
  }
}

void AirGuard_UART_RxCallback(UART_HandleTypeDef *huart) {
  if (s_huart == NULL || huart->Instance != s_huart->Instance) return;

  if (s_rxByte == '\n' || s_rxByte == '\r') {
    if (s_rxIdx > 0) {
      s_rxBuf[s_rxIdx] = '\0';
      strncpy(s_cmdLine, s_rxBuf, sizeof(s_cmdLine) - 1);
      s_cmdLine[sizeof(s_cmdLine) - 1] = '\0';
      s_cmdReady = 1;
      s_rxIdx = 0;
    }
  } else if (s_rxIdx < (sizeof(s_rxBuf) - 1)) {
    s_rxBuf[s_rxIdx++] = (char)s_rxByte;
  }

  HAL_UART_Receive_IT(s_huart, &s_rxByte, 1);
}
