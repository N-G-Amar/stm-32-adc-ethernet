/* Simulated STM32H7 HAL subset - just enough for adc_monitor.c to compile unchanged on a PC.
 * Names, fields and constants mirror ST's stm32h7xx_hal_adc.h / _rcc_ex.h / _gpio.h. */
#ifndef SIM_STM32H7XX_HAL_H
#define SIM_STM32H7XX_HAL_H
#include <stdint.h>
#include <stddef.h>

#ifndef __weak
#define __weak __attribute__((weak))
#endif

#define HAL_ADC_MODULE_ENABLED

typedef enum { HAL_OK = 0, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;
typedef enum { DISABLE = 0, ENABLE = 1 } FunctionalState;

typedef struct { int id; } ADC_TypeDef;
typedef struct { int id; } GPIO_TypeDef;
extern ADC_TypeDef  SIM_ADC3;
extern GPIO_TypeDef SIM_GPIOF;
#define ADC3   (&SIM_ADC3)
#define GPIOF  (&SIM_GPIOF)

typedef struct { uint32_t Ratio, RightBitShift, TriggeredMode, OversamplingStopReset; } ADC_OversamplingTypeDef;
typedef struct {
    uint32_t ClockPrescaler, Resolution, ScanConvMode, EOCSelection;
    FunctionalState LowPowerAutoWait, ContinuousConvMode;
    uint32_t NbrOfConversion;
    FunctionalState DiscontinuousConvMode;
    uint32_t NbrOfDiscConversion, ExternalTrigConv, ExternalTrigConvEdge,
             ConversionDataManagement, Overrun, LeftBitShift;
    FunctionalState OversamplingMode;
    ADC_OversamplingTypeDef Oversampling;
} ADC_InitTypeDef;
typedef struct { ADC_TypeDef *Instance; ADC_InitTypeDef Init; uint32_t State, ErrorCode; } ADC_HandleTypeDef;
typedef struct {
    uint32_t Channel, Rank, SamplingTime, SingleDiff, OffsetNumber, Offset;
    FunctionalState OffsetRightShift, OffsetSignedSaturation;
} ADC_ChannelConfTypeDef;

typedef struct { uint64_t PeriphClockSelection; uint32_t CkperClockSelection, AdcClockSelection; } RCC_PeriphCLKInitTypeDef;
typedef struct { uint32_t Pin, Mode, Pull, Speed, Alternate; } GPIO_InitTypeDef;

/* constants (values only need to be distinct) */
#define ADC_CLOCK_ASYNC_DIV1 1U
#define ADC_CLOCK_ASYNC_DIV2 2U
#define ADC_CLOCK_ASYNC_DIV4 4U
#define ADC_CLOCK_ASYNC_DIV8 8U
#define ADC_RESOLUTION_16B 16U
#define ADC_SCAN_DISABLE 0U
#define ADC_EOC_SINGLE_CONV 1U
#define ADC_SOFTWARE_START 0U
#define ADC_EXTERNALTRIGCONVEDGE_NONE 0U
#define ADC_CONVERSIONDATA_DR 0U
#define ADC_OVR_DATA_OVERWRITTEN 1U
#define ADC_LEFTBITSHIFT_NONE 0U
#define ADC_REGULAR_RANK_1 1U
#define ADC_SINGLE_ENDED 0U
#define ADC_OFFSET_NONE 0U
#define ADC_CALIB_OFFSET_LINEARITY 2U
/* sampling time codes encode cycles*10 so the sim can compute real sample time */
#define ADC_SAMPLETIME_1CYCLE_5      15U
#define ADC_SAMPLETIME_8CYCLES_5     85U
#define ADC_SAMPLETIME_64CYCLES_5    645U
#define ADC_SAMPLETIME_387CYCLES_5   3875U
#define ADC_SAMPLETIME_810CYCLES_5   8105U
#define ADC_CHANNEL_6          6U
#define ADC_CHANNEL_VBAT       17U
#define ADC_CHANNEL_TEMPSENSOR 18U
#define ADC_CHANNEL_VREFINT    19U

#define RCC_PERIPHCLK_ADC     (1ULL << 19)
#define RCC_PERIPHCLK_CKPER   (0x80000000ULL)
#define RCC_CLKPSOURCE_HSI    0U
#define RCC_CLKPSOURCE_HSE    2U
#define RCC_FLAG_HSIRDY       0x22U
#define RCC_FLAG_HSERDY       0x31U
int  sim_rcc_get_flag(uint32_t flag);
void sim_rcc_hsi_enable(void);
#define __HAL_RCC_GET_FLAG(f)    sim_rcc_get_flag(f)
#define __HAL_RCC_HSI_ENABLE()   sim_rcc_hsi_enable()
#define RCC_ADCCLKSOURCE_CLKP 2U
#define GPIO_PIN_10    (1U << 10)
#define GPIO_MODE_ANALOG 3U
#define GPIO_NOPULL 0U

void sim_rcc_adc3_clk_enable(void);
void sim_rcc_gpiof_clk_enable(void);
#define __HAL_RCC_ADC3_CLK_ENABLE()  sim_rcc_adc3_clk_enable()
#define __HAL_RCC_GPIOF_CLK_ENABLE() sim_rcc_gpiof_clk_enable()

HAL_StatusTypeDef HAL_RCCEx_PeriphCLKConfig(RCC_PeriphCLKInitTypeDef *c);
void              HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *g);
HAL_StatusTypeDef HAL_ADC_Init(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADCEx_Calibration_Start(ADC_HandleTypeDef *h, uint32_t mode, uint32_t single_diff);
HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *h, ADC_ChannelConfTypeDef *c);
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *h, uint32_t timeout);
uint32_t          HAL_ADC_GetValue(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *h);
uint32_t          HAL_GetTick(void);
void              HAL_Delay(uint32_t ms);

#endif
