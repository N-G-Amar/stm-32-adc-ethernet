/* ===========================================================================
 * main.c (CM7) — what to add to the CubeMX-generated file.
 * Only the USER CODE blocks are shown; keep everything else CubeMX made.
 * ========================================================================= */

/* USER CODE BEGIN Includes */
#include "amr_app.h"     /* pulls in eth_mpu.h, net_app.h, amr_link.h, amr_power.h */
/* USER CODE END Includes */

int main(void)
{
  /* USER CODE BEGIN 1 */
  eth_mpu_config();          /* MPU for ETH DMA memory — BEFORE caches are enabled */
  /* USER CODE END 1 */

  /* --- CubeMX: MPU_Config(); SCB_EnableICache(); SCB_EnableDCache(); ---
   * --- CubeMX: dual-core boot sync, HAL_Init(), SystemClock_Config() --- */

  /* USER CODE BEGIN SysInit */
  eth_d2sram_clk_enable();   /* after boot sync, before MX_ETH_Init() */
  /* USER CODE END SysInit */

  /* --- CubeMX: MX_GPIO_Init(); MX_USARTx_Init(); MX_ETH_Init(); ...  --- */

  /* USER CODE BEGIN 2 */
  amr_app_init();            /* power monitor + lwIP + LAN8742 + TCP server :5000 */
  /* USER CODE END 2 */

  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    amr_app_process();       /* RX, lwIP timers, link poll, heartbeat, telemetry, ADC */
    /* your other non-blocking tasks here — never block > a few ms */
  }
  /* USER CODE END 3 */
}

/* USER CODE BEGIN 4 */

/* ---- AMR hooks: wire these to your motor controller / CM4 ---- */
void amr_on_cmd_vel(float v_mps, float w_radps)
{
  /* e.g. write to shared memory in D3 SRAM + HAL_HSEM_Release() to notify CM4,
   * or call your differential-drive kinematics directly. */
  (void)v_mps; (void)w_radps;
}

void amr_on_comm_timeout(void)
{
  /* PC stopped talking for AMR_CMD_TIMEOUT_MS -> motors already commanded to 0
   * via amr_on_cmd_vel(0,0). Add brake / LED / buzzer here. */
}

void amr_on_estop(uint8_t engaged)
{
  (void)engaged;
}

void amr_on_low_voltage(float vext_v)
{
  /* Battery under AMR_VEXT_LOW_V (set it in amr_config.h; 0 = off).
   * e.g. cap the speed, head to the dock, blink an LED. Telemetry already
   * carries the AMR_PWR_LOW flag, so the PC sees it too. */
  (void)vext_v;
}

void amr_on_client(uint8_t connected)
{
  /* e.g. HAL_GPIO_WritePin(LED_GREEN...) */
  (void)connected;
}

/* printf -> UART (optional, for the [net] logs). Adjust huart handle. */
/*
extern UART_HandleTypeDef huart1;
int __io_putchar(int ch) { HAL_UART_Transmit(&huart1, (uint8_t *)&ch, 1, 10); return ch; }
*/
/* USER CODE END 4 */
