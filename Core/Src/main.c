/* USER CODE BEGIN Header */
/**
******************************************************************************
* @file           : main.c
* @brief          : Main program body
******************************************************************************
*/
/* USER CODE END Header */
#include "main.h"
/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;
CAN_HandleTypeDef hcan;
/* USER CODE BEGIN PV */
/* Photodiode ADC values */
volatile uint16_t left_value = 0U;
volatile uint16_t right_value = 0U;
volatile uint16_t avg_value = 0U;
volatile int16_t diff_value = 0;
/* Light threshold: DARK_IS_LOW_ADC = 1 means lower ADC is darker */
volatile uint16_t dark_threshold = 2500U;
/*
* Light operating mode:
* 1 = UNLOCK / AUTO: LED follows photodiode brightness
* 0 = LOCK / FORCE ON: LED is always ON
*/
volatile uint8_t auto_mode = 1U;
/* Actual LED/headlamp output state: 0 = OFF, 1 = ON */
volatile uint8_t led_state = 0U;
volatile uint8_t mode_raw = 1U;
volatile uint32_t mode_press_count = 0U;
volatile uint32_t can_tx_count = 0U;
volatile uint32_t can_tx_fail_count = 0U;
#define DARK_IS_LOW_ADC  1
#define LED_PORT         GPIOA
#define LED_PIN          GPIO_PIN_5
/* Nut LOCK / UNLOCK noi vao PB0 */
#define BTN_MODE_PORT    GPIOB
#define BTN_MODE_PIN     GPIO_PIN_0
/* Light Slave CAN ID */
#define CAN_LIGHT_ID     0x303U
/* USER CODE END PV */
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ADC1_Init(void);
static void MX_CAN_Init(void);
/* USER CODE BEGIN PFP */
uint16_t Read_ADC_Channel(uint32_t channel);
uint8_t Button_Pressed(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin);
void LED_Set(uint8_t state);
uint8_t Is_Dark(void);
void CAN_Filter_Start(void);
void CAN_Send_Status(void);
/* USER CODE END PFP */
/* USER CODE BEGIN 0 */
uint16_t Read_ADC_Channel(uint32_t channel)
{
ADC_ChannelConfTypeDef sConfig = {0};
uint32_t sum = 0;
sConfig.Channel = channel;
sConfig.Rank = ADC_REGULAR_RANK_1;
sConfig.SamplingTime = ADC_SAMPLETIME_239CYCLES_5;
if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
{
  Error_Handler();
}
HAL_Delay(1);
HAL_ADC_Start(&hadc1);
HAL_ADC_PollForConversion(&hadc1, 100);
HAL_ADC_GetValue(&hadc1);
HAL_ADC_Stop(&hadc1);
for (uint8_t i = 0; i < 10; i++)
{
  HAL_ADC_Start(&hadc1);
  if (HAL_ADC_PollForConversion(&hadc1, 100) == HAL_OK)
  {
    sum += HAL_ADC_GetValue(&hadc1);
  }
  HAL_ADC_Stop(&hadc1);
  HAL_Delay(1);
}
return (uint16_t)(sum / 10);
}
uint8_t Button_Pressed(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin)
{
if (HAL_GPIO_ReadPin(GPIOx, GPIO_Pin) == GPIO_PIN_RESET)
{
  HAL_Delay(30);
  if (HAL_GPIO_ReadPin(GPIOx, GPIO_Pin) == GPIO_PIN_RESET)
  {
    while (HAL_GPIO_ReadPin(GPIOx, GPIO_Pin) == GPIO_PIN_RESET)
    {
      HAL_Delay(1);
    }
    HAL_Delay(30);
    return 1;
  }
}
return 0;
}
void LED_Set(uint8_t state)
{
led_state = state;
if (state)
{
  HAL_GPIO_WritePin(LED_PORT, LED_PIN, GPIO_PIN_SET);
}
else
{
  HAL_GPIO_WritePin(LED_PORT, LED_PIN, GPIO_PIN_RESET);
}
}
uint8_t Is_Dark(void)
{
#if DARK_IS_LOW_ADC
return (left_value < dark_threshold && right_value < dark_threshold);
#else
return (left_value > dark_threshold && right_value > dark_threshold);
#endif
}
void CAN_Filter_Start(void)
{
CAN_FilterTypeDef canfilterconfig = {0};
canfilterconfig.FilterActivation = CAN_FILTER_ENABLE;
canfilterconfig.FilterBank = 0;
canfilterconfig.FilterFIFOAssignment = CAN_RX_FIFO0;
canfilterconfig.FilterIdHigh = 0x0000;
canfilterconfig.FilterIdLow = 0x0000;
canfilterconfig.FilterMaskIdHigh = 0x0000;
canfilterconfig.FilterMaskIdLow = 0x0000;
canfilterconfig.FilterMode = CAN_FILTERMODE_IDMASK;
canfilterconfig.FilterScale = CAN_FILTERSCALE_32BIT;
if (HAL_CAN_ConfigFilter(&hcan, &canfilterconfig) != HAL_OK)
{
  Error_Handler();
}
if (HAL_CAN_Start(&hcan) != HAL_OK)
{
  Error_Handler();
}
}
void CAN_Send_Status(void)
{
   CAN_TxHeaderTypeDef TxHeader = {0};
   uint8_t TxData[8] = {0};
   uint32_t TxMailbox;
   if (HAL_CAN_GetTxMailboxesFreeLevel(&hcan) == 0U)
   {
       can_tx_fail_count++;
       return;
   }
   TxHeader.StdId = CAN_LIGHT_ID;      /* ID = 0x303 */
   TxHeader.ExtId = 0U;
   TxHeader.IDE   = CAN_ID_STD;
   TxHeader.RTR   = CAN_RTR_DATA;
   TxHeader.DLC   = 8U;
   TxHeader.TransmitGlobalTime = DISABLE;
   /*
    * Byte 0-1: Left photodiode ADC
    * Byte 2-3: Right photodiode ADC
    * Byte 4-5: Dark threshold
    * Byte 6  : Mode: 1 = UNLOCK/AUTO, 0 = LOCK/FORCE ON
    * Byte 7  : LED state: 1 = ON, 0 = OFF
    */
   TxData[0] = (uint8_t)(left_value >> 8);
   TxData[1] = (uint8_t)(left_value & 0xFF);
   TxData[2] = (uint8_t)(right_value >> 8);
   TxData[3] = (uint8_t)(right_value & 0xFF);
   TxData[4] = (uint8_t)(dark_threshold >> 8);
   TxData[5] = (uint8_t)(dark_threshold & 0xFF);
   TxData[6] = auto_mode;
   TxData[7] = led_state;
   if (HAL_CAN_AddTxMessage(&hcan, &TxHeader, TxData, &TxMailbox) == HAL_OK)
   {
       can_tx_count++;
   }
   else
   {
       can_tx_fail_count++;
   }
}
/* USER CODE END 0 */
int main(void)
{
   HAL_Init();
   SystemClock_Config();
   MX_GPIO_Init();
   MX_ADC1_Init();
   MX_CAN_Init();
   /* USER CODE BEGIN 2 */
   HAL_ADCEx_Calibration_Start(&hadc1);
   CAN_Filter_Start();
   LED_Set(0U);
   uint32_t last_can_send = HAL_GetTick();
   CAN_Send_Status();
/* USER CODE END 2 */
while (1)
{
    uint8_t mode_changed = 0U;
    /* Doc hai photodiode tai PA0 va PA1 */
    left_value = Read_ADC_Channel(ADC_CHANNEL_0);
    HAL_Delay(5);
    right_value = Read_ADC_Channel(ADC_CHANNEL_1);
    HAL_Delay(5);
    avg_value = (uint16_t)(((uint32_t)left_value +
                            (uint32_t)right_value) / 2U);
    diff_value = (int16_t)left_value - (int16_t)right_value;
    mode_raw = HAL_GPIO_ReadPin(BTN_MODE_PORT, BTN_MODE_PIN);
    /* PB0: chuyen LOCK / UNLOCK */
    if (Button_Pressed(BTN_MODE_PORT, BTN_MODE_PIN))
    {
        mode_press_count++;
        auto_mode = !auto_mode;
        mode_changed = 1U;
    }
    if (auto_mode)
    {
        /* UNLOCK / AUTO: den phu thuoc anh sang */
        LED_Set(Is_Dark());
    }
    else
    {
        /* LOCK / FORCE ON: den luon sang */
        LED_Set(1U);
    }
    /* Gui ngay sau khi mode va LED da cap nhat dong bo */
    if (mode_changed)
    {
        CAN_Send_Status();
    }
    /* Gui trang thai dinh ky de ESP32/Blynk luon cap nhat */
    if (HAL_GetTick() - last_can_send >= 500U)
    {
        last_can_send = HAL_GetTick();
        CAN_Send_Status();
    }
    HAL_Delay(50);
}
}
/**
* @brief System Clock Configuration
* @retval None
*/
void SystemClock_Config(void)
{
RCC_OscInitTypeDef RCC_OscInitStruct = {0};
RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};
RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
RCC_OscInitStruct.HSEState = RCC_HSE_ON;
RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
RCC_OscInitStruct.HSIState = RCC_HSI_ON;
RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
{
  Error_Handler();
}
RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK |
                              RCC_CLOCKTYPE_SYSCLK |
                              RCC_CLOCKTYPE_PCLK1 |
                              RCC_CLOCKTYPE_PCLK2;
RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
{
  Error_Handler();
}
PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC;
PeriphClkInit.AdcClockSelection = RCC_ADCPCLK2_DIV6;
if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
{
  Error_Handler();
}
}
static void MX_ADC1_Init(void)
{
ADC_ChannelConfTypeDef sConfig = {0};
hadc1.Instance = ADC1;
hadc1.Init.ScanConvMode = ADC_SCAN_DISABLE;
hadc1.Init.ContinuousConvMode = DISABLE;
hadc1.Init.DiscontinuousConvMode = DISABLE;
hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
hadc1.Init.NbrOfConversion = 1;
if (HAL_ADC_Init(&hadc1) != HAL_OK)
{
  Error_Handler();
}
sConfig.Channel = ADC_CHANNEL_0;
sConfig.Rank = ADC_REGULAR_RANK_1;
sConfig.SamplingTime = ADC_SAMPLETIME_239CYCLES_5;
if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
{
  Error_Handler();
}
}
static void MX_CAN_Init(void)
{
   hcan.Instance = CAN1;
   hcan.Init.Prescaler = 4;
   hcan.Init.Mode = CAN_MODE_NORMAL;
   hcan.Init.SyncJumpWidth = CAN_SJW_1TQ;
   hcan.Init.TimeSeg1 = CAN_BS1_13TQ;
   hcan.Init.TimeSeg2 = CAN_BS2_4TQ;
   hcan.Init.TimeTriggeredMode = DISABLE;
   hcan.Init.AutoBusOff = ENABLE;
   hcan.Init.AutoWakeUp = DISABLE;
   hcan.Init.AutoRetransmission = ENABLE;
   hcan.Init.ReceiveFifoLocked = DISABLE;
   hcan.Init.TransmitFifoPriority = DISABLE;
   if (HAL_CAN_Init(&hcan) != HAL_OK)
   {
       Error_Handler();
   }
}
static void MX_GPIO_Init(void)
{
GPIO_InitTypeDef GPIO_InitStruct = {0};
__HAL_RCC_GPIOD_CLK_ENABLE();
__HAL_RCC_GPIOA_CLK_ENABLE();
__HAL_RCC_GPIOB_CLK_ENABLE();
HAL_GPIO_WritePin(LED_PORT, LED_PIN, GPIO_PIN_RESET);
GPIO_InitStruct.Pin = GPIO_PIN_0 | GPIO_PIN_1;
GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
GPIO_InitStruct.Pin = LED_PIN;
GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
GPIO_InitStruct.Pull = GPIO_NOPULL;
GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
HAL_GPIO_Init(LED_PORT, &GPIO_InitStruct);
GPIO_InitStruct.Pin = BTN_MODE_PIN;
GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
GPIO_InitStruct.Pull = GPIO_PULLUP;
HAL_GPIO_Init(BTN_MODE_PORT, &GPIO_InitStruct);
}
void Error_Handler(void)
{
__disable_irq();
while (1)
{
}
}
#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
}
#endif



