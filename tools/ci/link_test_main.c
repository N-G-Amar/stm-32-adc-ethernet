/* link_test_main.c - stand-in for the CubeMX-generated CM7 main.c, used ONLY by CI
 * (tools/ci/build_arm.sh) to prove the module compiles and links into a real
 * STM32H747 CM7 image with the ETH memory layout from firmware/linker/eth_sections.ld.
 * It is not meant to run on the board: use your CubeMX project for that. */
#include "stm32h7xx_hal.h"
#include "amr_app.h"

/* What CubeMX generates for ETH in main.c */
ETH_DMADescTypeDef DMARxDscrTab[ETH_RX_DESC_CNT] __attribute__((section(".RxDecripSection")));
ETH_DMADescTypeDef DMATxDscrTab[ETH_TX_DESC_CNT] __attribute__((section(".TxDecripSection")));
ETH_HandleTypeDef  heth;
static uint8_t     mac[6] = { 0x00, 0x80, 0xE1, 0x00, 0x00, 0x10 };

static void MX_ETH_Init(void)
{
    heth.Instance            = ETH;
    heth.Init.MACAddr        = mac;
    heth.Init.MediaInterface = HAL_ETH_RMII_MODE;
    heth.Init.TxDesc         = DMATxDscrTab;
    heth.Init.RxDesc         = DMARxDscrTab;
    heth.Init.RxBuffLen      = 1524;
    (void)HAL_ETH_Init(&heth);
}

void SysTick_Handler(void) { HAL_IncTick(); }

int main(void)
{
    eth_mpu_config();
    SCB_EnableICache();
    SCB_EnableDCache();
    HAL_Init();
    eth_d2sram_clk_enable();
    MX_ETH_Init();
    amr_app_init();
    for (;;) {
        amr_app_process();
    }
}

/* the four application hooks, as a user would write them */
void amr_on_cmd_vel(float v, float w)  { (void)v; (void)w; }
void amr_on_comm_timeout(void)         { }
void amr_on_estop(uint8_t engaged)     { (void)engaged; }
void amr_on_client(uint8_t connected)  { (void)connected; }
void amr_on_low_voltage(float vext_v)  { (void)vext_v; }
