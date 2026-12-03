/**
  * @file    stm32h7xx_hal_msp.c  (CM7)
  * @brief   Pin / clock setup for USART1 (ST-LINK VCP) and ETH (RMII, LAN8742A).
  *
  * STM32H747I-DISCO RMII pin map (AF11, very high speed):
  *   PA1  ETH_REF_CLK     PA2  ETH_MDIO      PA7  ETH_CRS_DV
  *   PC1  ETH_MDC  (*)    PC4  ETH_RXD0      PC5  ETH_RXD1
  *   PG11 ETH_TX_EN       PG12 ETH_TXD1      PG13 ETH_TXD0
  * (*) PC1 reaches the PHY only after the solder-bridge change (SB8 ON, SB21 OFF),
  *     see README "Board hardware modification".
  */
#include "main.h"

void HAL_MspInit(void)
{
  __HAL_RCC_SYSCFG_CLK_ENABLE();
}

void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
  GPIO_InitTypeDef g = {0};
  if (huart->Instance == USART1)
  {
    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    g.Pin       = VCP_TX_Pin | VCP_RX_Pin;
    g.Mode      = GPIO_MODE_AF_PP;
    g.Pull      = GPIO_PULLUP;
    g.Speed     = GPIO_SPEED_FREQ_LOW;
    g.Alternate = GPIO_AF7_USART1;
    HAL_GPIO_Init(VCP_GPIO_Port, &g);
  }
}

void HAL_ETH_MspInit(ETH_HandleTypeDef *heth)
{
  GPIO_InitTypeDef g = {0};
  if (heth->Instance == ETH)
  {
    __HAL_RCC_ETH1MAC_CLK_ENABLE();
    __HAL_RCC_ETH1TX_CLK_ENABLE();
    __HAL_RCC_ETH1RX_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();

    g.Mode      = GPIO_MODE_AF_PP;
    g.Pull      = GPIO_NOPULL;
    g.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Alternate = GPIO_AF11_ETH;

    g.Pin = GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_7;          /* REF_CLK, MDIO, CRS_DV */
    HAL_GPIO_Init(GPIOA, &g);
    g.Pin = GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5;          /* MDC, RXD0, RXD1 */
    HAL_GPIO_Init(GPIOC, &g);
    g.Pin = GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_13;       /* TX_EN, TXD1, TXD0 */
    HAL_GPIO_Init(GPIOG, &g);
  }
}

void HAL_ETH_MspDeInit(ETH_HandleTypeDef *heth)
{
  if (heth->Instance == ETH)
  {
    __HAL_RCC_ETH1MAC_CLK_DISABLE();
    __HAL_RCC_ETH1TX_CLK_DISABLE();
    __HAL_RCC_ETH1RX_CLK_DISABLE();
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_7);
    HAL_GPIO_DeInit(GPIOC, GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5);
    HAL_GPIO_DeInit(GPIOG, GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_13);
  }
}
