/* ============================================================================
 * CHI CAN THEM 4 DOAN NGAN NAY VAO FILE Core/Src/main.c DO STM32CubeMX SINH RA
 * (Giu nguyen tat ca code khac cua CubeMX!)
 * ============================================================================ */

/* ---------- 1) Trong muc USER CODE BEGIN Includes (dau file main.c) ---------- */
/* USER CODE BEGIN Includes */
#include "airguard.h"
/* USER CODE END Includes */


/* ---------- 2) Trong muc USER CODE BEGIN 2 (trong ham main(), truoc while(1)) ---------- */
  /* USER CODE BEGIN 2 */
  AirGuard_Init(&hadc1, &hi2c1, &htim2, &huart1);
  /* USER CODE END 2 */


/* ---------- 3) Trong muc USER CODE BEGIN WHILE (ben trong vong while(1)) ---------- */
  while (1)
  {
    /* USER CODE BEGIN 3 */
    AirGuard_Loop();
  }
  /* USER CODE END 3 */


/* ---------- 4) Trong muc USER CODE BEGIN 4 (cuoi file main.c, ngoai ham main()) ---------- */
/* USER CODE BEGIN 4 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  AirGuard_UART_RxCallback(huart);
}
/* USER CODE END 4 */
