/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    main.c  (CM7)
  * @brief   AMR Processor — PC <-> STM32H747I-DISCO Ethernet/TCP link + power monitor.
  *
  *  CM7 : clocks, caches, MPU, Ethernet (LAN8742 RMII) + lwIP TCP server :5000,
  *        ADC3 power monitor (VDDA, +3V3, VEXT on A1/PF10, MCU temp) in every STATUS
  *  CM4 : woken after system init, free for motor control (blinks LD2 for now)
  *
  *  Boot sequence (same pattern as ST's STM32H747I-DISCO examples):
  *   1. CM4 boots, arms an HSEM notification and goes to STOP.
  *   2. CM7 sets up MPU + caches, HAL, 400 MHz clock tree, GPIO.
  *   3. CM7 releases HSEM0 -> CM4 wakes up and runs its main loop.
  *   4. CM7 brings up UART log, ETH MAC, power monitor, PHY, lwIP and the TCP server.
  ******************************************************************************
  */
/* USER CODE END Header */
#include "main.h"

/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
#include "amr_app.h"      /* eth_mpu, net_app, amr_link, amr_power */
#include "amr_config.h"   /* the one settings file: IP, port, safety, power */
#include "ethernetif.h"
/* USER CODE END Includes */

#ifndef HSEM_ID_0
#define HSEM_ID_0 (0U)   /* HW semaphore used to wake the CM4 */
#endif

/* ---- Ethernet handle + DMA descriptors (placed by the linker script) ---- */
ETH_DMADescTypeDef DMARxDscrTab[ETH_RX_DESC_CNT] __attribute__((section(".RxDecripSection"))); /* Rx DMA descriptors */
ETH_DMADescTypeDef DMATxDscrTab[ETH_TX_DESC_CNT] __attribute__((section(".TxDecripSection"))); /* Tx DMA descriptors */
ETH_HandleTypeDef  heth;
UART_HandleTypeDef huart1;

/* USER CODE BEGIN PV */
static volatile uint8_t s_client_connected;
/* USER CODE END PV */

static void MPU_Config(void);
static void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_ETH_Init(void);
static void print_power(void);

int main(void)
{
  /* USER CODE BEGIN 1 */
  /* USER CODE END 1 */

  /* MPU first (background region + ETH DMA regions), THEN caches */
  MPU_Config();
  SCB_EnableICache();
  SCB_EnableDCache();

  HAL_Init();
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */
  eth_d2sram_clk_enable();
  /* USER CODE END SysInit */

  MX_GPIO_Init();

  /* System init done -> wake the CM4 (it waits in STOP on HSEM0) */
  __HAL_RCC_HSEM_CLK_ENABLE();
  HAL_HSEM_FastTake(HSEM_ID_0);
  HAL_HSEM_Release(HSEM_ID_0, 0);

  MX_USART1_UART_Init();
  MX_ETH_Init();

  /* USER CODE BEGIN 2 */
  printf("\r\n=== AMR Ethernet | STM32H747I-DISCO CM7 @ %lu MHz ===\r\n",
         (unsigned long)(HAL_RCC_GetSysClockFreq() / 1000000UL));
  printf("MAC %02X:%02X:%02X:%02X:%02X:%02X  IP %u.%u.%u.%u  TCP port %u\r\n",
         heth.Init.MACAddr[0], heth.Init.MACAddr[1], heth.Init.MACAddr[2],
         heth.Init.MACAddr[3], heth.Init.MACAddr[4], heth.Init.MACAddr[5],
         NET_IP_ADDR0, NET_IP_ADDR1, NET_IP_ADDR2, NET_IP_ADDR3, (unsigned)AMR_TCP_PORT);

  amr_app_init();           /* power monitor + lwIP + LAN8742 + TCP server */
  print_power();

  uint32_t t_led = HAL_GetTick();
  /* USER CODE END 2 */

  while (1)
  {
    /* USER CODE BEGIN 3 */
    amr_app_process();      /* network + ADC refresh; never block this loop > a few ms */

    uint32_t now = HAL_GetTick();
    if ((now - t_led) >= 500u) {
      t_led = now;
      HAL_GPIO_TogglePin(LED_GPIO_Port, LED1_Pin);
      HAL_GPIO_WritePin(LED_GPIO_Port, LED3_Pin,
                        (ethernetif_phy_state() >= LAN8742_100_FULL) ? GPIO_PIN_RESET : GPIO_PIN_SET);
      HAL_GPIO_WritePin(LED_GPIO_Port, LED4_Pin,
                        s_client_connected ? GPIO_PIN_RESET : GPIO_PIN_SET);
    }
    /* USER CODE END 3 */
  }
}

/* ------------------------------------------------------------------------- */
/* Clock: HSE 25 MHz -> PLL1 400 MHz SYSCLK, 200 MHz AXI/AHB, 100 MHz APBs.  */
/* VOS1 + direct SMPS supply (as on the DISCO board, max 400 MHz).           */
/* ------------------------------------------------------------------------- */
static void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /* Supply is configured by ExitRun0Mode() in the startup (USE_PWR_DIRECT_SMPS_SUPPLY) */
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
  while (!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState       = RCC_HSE_ON;
  RCC_OscInitStruct.HSIState       = RCC_HSI_OFF;
  RCC_OscInitStruct.CSIState       = RCC_CSI_OFF;
  RCC_OscInitStruct.PLL.PLLState   = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource  = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM       = 5;      /* 25/5   = 5 MHz  */
  RCC_OscInitStruct.PLL.PLLN       = 160;    /* 5*160  = 800 MHz VCO */
  RCC_OscInitStruct.PLL.PLLFRACN   = 0;
  RCC_OscInitStruct.PLL.PLLP       = 2;      /* 400 MHz SYSCLK */
  RCC_OscInitStruct.PLL.PLLQ       = 4;
  RCC_OscInitStruct.PLL.PLLR       = 2;
  RCC_OscInitStruct.PLL.PLLVCOSEL  = RCC_PLL1VCOWIDE;
  RCC_OscInitStruct.PLL.PLLRGE     = RCC_PLL1VCIRANGE_2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) Error_Handler();

  RCC_ClkInitStruct.ClockType      = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_D1PCLK1 |
                                     RCC_CLOCKTYPE_PCLK1  | RCC_CLOCKTYPE_PCLK2 | RCC_CLOCKTYPE_D3PCLK1;
  RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.SYSCLKDivider  = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.AHBCLKDivider  = RCC_HCLK_DIV2;   /* 200 MHz */
  RCC_ClkInitStruct.APB3CLKDivider = RCC_APB3_DIV2;   /* 100 MHz */
  RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_APB2_DIV2;
  RCC_ClkInitStruct.APB4CLKDivider = RCC_APB4_DIV2;
  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK) Error_Handler();
}

/* ------------------------------------------------------------------------- */
/* MPU: region 0 = ST's default "no speculative access" background region,  */
/* regions 13..15 = Ethernet DMA memory (see Net/Src/eth_mpu.c)              */
/* ------------------------------------------------------------------------- */
static void MPU_Config(void)
{
  MPU_Region_InitTypeDef r = {0};

  HAL_MPU_Disable();

  r.Enable           = MPU_REGION_ENABLE;
  r.Number           = MPU_REGION_NUMBER0;
  r.BaseAddress      = 0x00;
  r.Size             = MPU_REGION_SIZE_4GB;
  r.SubRegionDisable = 0x87;
  r.TypeExtField     = MPU_TEX_LEVEL0;
  r.AccessPermission = MPU_REGION_NO_ACCESS;
  r.DisableExec      = MPU_INSTRUCTION_ACCESS_DISABLE;
  r.IsShareable      = MPU_ACCESS_SHAREABLE;
  r.IsCacheable      = MPU_ACCESS_NOT_CACHEABLE;
  r.IsBufferable     = MPU_ACCESS_NOT_BUFFERABLE;
  HAL_MPU_ConfigRegion(&r);

  eth_mpu_config();   /* adds regions 13..15 and re-enables the MPU */
}

static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef g = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOG_CLK_ENABLE();
  __HAL_RCC_GPIOI_CLK_ENABLE();

  /* LEDs off (active low) */
  HAL_GPIO_WritePin(LED_GPIO_Port, LED1_Pin | LED2_Pin | LED3_Pin | LED4_Pin, GPIO_PIN_SET);
  g.Pin   = LED1_Pin | LED2_Pin | LED3_Pin | LED4_Pin;
  g.Mode  = GPIO_MODE_OUTPUT_PP;
  g.Pull  = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LED_GPIO_Port, &g);
}

static void MX_USART1_UART_Init(void)
{
  huart1.Instance                    = USART1;
  huart1.Init.BaudRate               = 115200;
  huart1.Init.WordLength             = UART_WORDLENGTH_8B;
  huart1.Init.StopBits               = UART_STOPBITS_1;
  huart1.Init.Parity                 = UART_PARITY_NONE;
  huart1.Init.Mode                   = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl              = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling           = UART_OVERSAMPLING_16;
  huart1.Init.OneBitSampling         = UART_ONE_BIT_SAMPLE_DISABLE;
  huart1.Init.ClockPrescaler         = UART_PRESCALER_DIV1;
  huart1.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart1) != HAL_OK) Error_Handler();
}

static void MX_ETH_Init(void)
{
  static uint8_t MACAddr[6];
  uint32_t uid = HAL_GetUIDw0() ^ HAL_GetUIDw1() ^ HAL_GetUIDw2();

  /* ST OUI + 3 bytes from the chip's unique ID -> no clashes between boards */
  MACAddr[0] = 0x00;
  MACAddr[1] = 0x80;
  MACAddr[2] = 0xE1;
  MACAddr[3] = (uint8_t)(uid >> 16);
  MACAddr[4] = (uint8_t)(uid >> 8);
  MACAddr[5] = (uint8_t)(uid);

  heth.Instance            = ETH;
  heth.Init.MACAddr        = &MACAddr[0];
  heth.Init.MediaInterface = HAL_ETH_RMII_MODE;
  heth.Init.TxDesc         = DMATxDscrTab;
  heth.Init.RxDesc         = DMARxDscrTab;
  heth.Init.RxBuffLen      = ETH_RX_BUFFER_SIZE;   /* 1536, from amr_config.h */

  if (HAL_ETH_Init(&heth) != HAL_OK) Error_Handler();
}

/* USER CODE BEGIN 4 */
/* One line on the UART at boot: quickest check that the power monitor works. */
static void print_power(void)
{
  amr_power_t p;
  amr_power_get(&p);
  if (p.flags & AMR_PWR_VALID) {
    int vdda = (int)(p.vdda_v * 1000.0f + 0.5f), v33 = (int)(p.v3v3_v * 1000.0f + 0.5f);
    int vext = (int)(p.vext_v * 1000.0f + 0.5f), t   = (int)(p.mcu_temp_c * 10.0f + 0.5f);
    printf("[pwr] VDDA %d.%03d V  +3V3 %d.%03d V  VEXT %d.%03d V%s  MCU %d.%d C\r\n",
           vdda / 1000, vdda % 1000, v33 / 1000, v33 % 1000, vext / 1000, vext % 1000,
           (p.flags & AMR_PWR_EXT_SATURATED) ? " (over range)" : "", t / 10, t % 10);
  } else {
    printf("[pwr] power monitor: ADC fault (flags 0x%02X)\r\n", p.flags);
  }
}

/* printf -> ST-LINK VCP (USART1) */
int __io_putchar(int ch)
{
  uint8_t c = (uint8_t)ch;
  HAL_UART_Transmit(&huart1, &c, 1, 10);
  return ch;
}

/* ---- AMR hooks (weak in amr_link.c) — wire these to your motor control ---- */
void amr_on_cmd_vel(float v_mps, float w_radps)
{
  /* TODO: kinematics / forward to CM4 via shared RAM in D3 (0x38000000) + HSEM */
  (void)v_mps; (void)w_radps;
}

void amr_on_comm_timeout(void)
{
  printf("[amr] heartbeat lost -> motors stopped\r\n");
}

void amr_on_estop(uint8_t engaged)
{
  printf("[amr] e-stop %s\r\n", engaged ? "ENGAGED" : "released");
}

void amr_on_low_voltage(float vext_v)
{
  /* VEXT dropped below AMR_VEXT_LOW_V (amr_config.h; 0 = alarm off).
   * e.g. cap the speed, head for the dock. The PC also sees AMR_PWR_LOW. */
  int mv = (int)(vext_v * 1000.0f + 0.5f);
  printf("[pwr] LOW VOLTAGE: VEXT %d.%03d V\r\n", mv / 1000, mv % 1000);
}

void amr_on_client(uint8_t connected)
{
  s_client_connected = connected;
  printf("[amr] PC %s\r\n", connected ? "connected" : "disconnected");
}
/* USER CODE END 4 */

void Error_Handler(void)
{
  __disable_irq();
  while (1)
  {
    /* fast blink LD1 without SysTick */
    HAL_GPIO_TogglePin(LED_GPIO_Port, LED1_Pin);
    for (volatile uint32_t i = 0; i < 4000000u; i++) { }
  }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
  printf("assert failed: %s:%lu\r\n", file, (unsigned long)line);
}
#endif
