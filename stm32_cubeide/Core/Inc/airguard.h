#ifndef __AIRGUARD_H
#define __AIRGUARD_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include <stdint.h>

/* ============================================================================
 * CAU HINH PHAN CUNG (KHOP 100% SO DO MACH STM32F103C8T6 BLUE PILL THUC TE)
 *   - MQ-135 AO  -> PA0 (ADC1_IN0)
 *   - DHT11 DATA -> PA1 (GPIO Output/Input, dung TIM2 dem 1us)
 *   - OLED I2C   -> PB6 & PB7 (Soft-I2C tu dong do chieu SCL/SDA va 0x3C/0x3D)
 *   - UART1      -> PA9 (TX1 -> ESP32 GPIO16), PA10 (RX1 -> ESP32 GPIO17)
 *   - LED Demo   -> PC13 (Active LOW: RESET = SANG, SET = TAT)
 * ============================================================================ */

#define AG_DHT_PORT          GPIOA
#define AG_DHT_PIN           GPIO_PIN_1

#define AG_LED_PORT          GPIOC
#define AG_LED_PIN           GPIO_PIN_13

#define AG_SEND_INTERVAL_MS  1500U     /* Chu ky gui JSON sang ESP32: 1.5 giay */
#define AG_PREHEAT_SEC       15U       /* Thoi gian lam nong & tu hieu chuan R0 MQ-135 (giay) */
#define AG_TEMP_OFFSET_C     0.0f      /* Bu nhiet (vd -2.5f) neu MQ-135 lam nong DHT11 */
#define AG_MQ135_RL_KOHM     10.0f     /* Triet tieu khi tu dong hieu chuan R0 */
#define AG_MQ135_R0_KOHM     76.63f    /* Gia tri mac dinh neu chua hieu chuan */

/**
 * Khoi tao toan bo khoi AirGuard (goi trong main() truoc vong lap while(1),
 * sau cac ham MX_GPIO_Init, MX_ADC1_Init, MX_I2C1_Init, MX_TIM2_Init, MX_USART1_UART_Init).
 */
void AirGuard_Init(ADC_HandleTypeDef *hadc,
                   I2C_HandleTypeDef *hi2c,
                   TIM_HandleTypeDef *htim,
                   UART_HandleTypeDef *huart);

/**
 * Goi lien tuc trong vong lap while(1) cua main().
 */
void AirGuard_Loop(void);

/**
 * Goi trong ham ngat HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart) o main.c.
 */
void AirGuard_UART_RxCallback(UART_HandleTypeDef *huart);

#ifdef __cplusplus
}
#endif

#endif /* __AIRGUARD_H */
