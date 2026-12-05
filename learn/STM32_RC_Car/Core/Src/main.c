/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file    main.c
 * @brief   Xe 2WD dieu khien Bluetooth - STM32F103C8T6 + L298N + BT05
 *
 *  Lenh tu dien thoai (moi lenh ket thuc bang '\n'):
 *    J<trai>,<phai>  toc do 2 banh, -100..100 (%), am = lui.  Vi du: J80,60
 *    S               dung xe
 *    C / X           bat / tat coi
 *    D               doi che do den: tu dong -> luon bat -> luon tat
 *
 *  Noi chan:
 *    Banh phai (kenh A L298N): PA0 = IN1, PA1 = IN2, PA6 = ENA (TIM3 CH1)
 *    Banh trai (kenh B L298N): PA8 = IN3, PB15 = IN4, PA7 = ENB (TIM3 CH2)
 *    BT05: PA2 = TX, PA3 = RX (USART2, 9600)
 *    Quang tro: PA4 (ADC1 IN4)   LED: PB12   Coi: PB8 (TIM4 CH3)
 ******************************************************************************
 */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>     /* sscanf: tach 2 so trong lenh J */
#include <string.h>    /* strlen, strcmp */
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define PWM_MAX       999    /* TIM3 dem 0..999, 999 = 100% toc do        */
#define TIMEOUT_MS    500    /* qua 0,5 s khong co lenh J thi tu dung xe   */
#define HORN_MAX_MS   2000   /* qua 2 s khong nhan lai C thi tu tat coi    */
#define DARK_LEVEL    800    /* ADC < 800: troi toi -> bat den             */
#define BRIGHT_LEVEL  1100   /* ADC > 1100: troi sang -> tat den           */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;

TIM_HandleTypeDef htim3;
TIM_HandleTypeDef htim4;

UART_HandleTypeDef huart2;

/* USER CODE BEGIN PV */
char     cmd[20];             /* lenh dang nhan tu Bluetooth          */
uint8_t  cmd_len = 0;         /* so ky tu da nhan                     */
uint32_t last_move_time = 0;  /* thoi diem nhan lenh J gan nhat       */
uint8_t  moving = 0;          /* 1 = xe dang chay                     */

uint8_t  light_mode = 0;      /* 0 = tu dong, 1 = luon bat, 2 = tat   */
uint8_t  light_on = 0;        /* den dang sang hay tat                */
uint32_t last_light_time = 0;

uint32_t horn_time = 0;       /* thoi diem nhan lenh C gan nhat       */
uint8_t  horn_on = 0;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_TIM3_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_ADC1_Init(void);
static void MX_TIM4_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* Gui mot chuoi chu ve dien thoai qua BT05 */
void Send_Text(const char *text)
{
    HAL_UART_Transmit(&huart2, (uint8_t *)text, strlen(text), 100);
}

/* ---------------------------------------------------------------- DONG CO */

/* Banh phai - kenh A cua L298N. speed: -100..100 (%), duong = tien, am = lui */
void Wheel_Right(int speed)
{
    if (speed > 0) {                                   /* tien: IN1 = 1, IN2 = 0 */
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);
    } else if (speed < 0) {                            /* lui:  IN1 = 0, IN2 = 1 */
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_SET);
        speed = -speed;
    } else {                                           /* dung: IN1 = IN2 = 0   */
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);
    }
    /* Doi % sang do rong xung PWM tren chan ENA */
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, speed * PWM_MAX / 100);
}

/* Banh trai - kenh B cua L298N. Giong het Wheel_Right, dung IN3/IN4/ENB */
void Wheel_Left(int speed)
{
    if (speed > 0) {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_15, GPIO_PIN_RESET);
    } else if (speed < 0) {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_15, GPIO_PIN_SET);
        speed = -speed;
    } else {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_15, GPIO_PIN_RESET);
    }
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, speed * PWM_MAX / 100);
}

/* Gioi han toc do trong khoang -100..100 */
int Limit(int speed)
{
    if (speed > 100)  return 100;
    if (speed < -100) return -100;
    return speed;
}

void Car_Move(int left, int right)
{
    Wheel_Left(Limit(left));
    Wheel_Right(Limit(right));
    moving = 1;
    last_move_time = HAL_GetTick();
}

void Car_Stop(void)
{
    Wheel_Left(0);
    Wheel_Right(0);
    moving = 0;
}

/* -------------------------------------------------------------------- COI */

/* TIM4 dem 1 MHz, ARR = 999 -> coi keu 1 kHz. Do rong xung 50% = keu, 0 = im */
void Horn(uint8_t on)
{
    horn_on = on;
    __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_3, on ? 500 : 0);
}

/* -------------------------------------------------------------------- DEN */

/* Doc quang tro: 0..4095, cang toi so cang nho */
uint16_t Read_Light(void)
{
    HAL_ADC_Start(&hadc1);
    HAL_ADC_PollForConversion(&hadc1, 10);
    uint16_t value = HAL_ADC_GetValue(&hadc1);
    HAL_ADC_Stop(&hadc1);
    return value;
}

void Set_Light(uint8_t on)
{
    light_on = on;
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/* Che do tu dong: toi thi bat, sang thi tat.
   Dung 2 nguong khac nhau de den khong nhay lien tuc khi anh sang o giua. */
void Update_Light(void)
{
    if (light_mode == 1) { Set_Light(1); return; }
    if (light_mode == 2) { Set_Light(0); return; }

    uint16_t value = Read_Light();
    if (value < DARK_LEVEL)   Set_Light(1);
    if (value > BRIGHT_LEVEL) Set_Light(0);
}

/* ------------------------------------------------------------- XU LY LENH */

void Handle_Command(char *c)
{
    int left, right;

    if (c[0] == 'J' && sscanf(c + 1, "%d,%d", &left, &right) == 2) {
        Car_Move(left, right);
    }
    else if (strcmp(c, "S") == 0) {
        Car_Stop();
    }
    else if (strcmp(c, "C") == 0) {
        Horn(1);
        horn_time = HAL_GetTick();
    }
    else if (strcmp(c, "X") == 0) {
        Horn(0);
    }
    else if (strcmp(c, "D") == 0) {
        light_mode = (light_mode + 1) % 3;
        Update_Light();
        if (light_mode == 0) Send_Text("DEN = TU DONG\r\n");
        if (light_mode == 1) Send_Text("DEN = BAT\r\n");
        if (light_mode == 2) Send_Text("DEN = TAT\r\n");
    }
    /* Lenh khac (nhieu, rac) thi bo qua */
}

/* Nhan tung ky tu tu BT05, gom thanh mot lenh, gap '\n' thi xu ly */
void Read_Bluetooth(void)
{
    uint8_t ch;

    while (HAL_UART_Receive(&huart2, &ch, 1, 0) == HAL_OK) {
        if (ch == '\n' || ch == '\r') {
            if (cmd_len > 0) {
                cmd[cmd_len] = '\0';
                Handle_Command(cmd);
                cmd_len = 0;
            }
        } else if (cmd_len < sizeof(cmd) - 1) {
            cmd[cmd_len++] = ch;
        } else {
            cmd_len = 0;            /* lenh qua dai -> bo */
        }
    }
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_TIM3_Init();
  MX_USART2_UART_Init();
  MX_ADC1_Init();
  MX_TIM4_Init();
  /* USER CODE BEGIN 2 */
  HAL_ADCEx_Calibration_Start(&hadc1);        /* hieu chuan ADC 1 lan     */
  HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);   /* PWM banh phai (ENA)      */
  HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_2);   /* PWM banh trai (ENB)      */
  HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_3);   /* PWM coi                  */

  Car_Stop();
  Horn(1); HAL_Delay(100); Horn(0);           /* keu "tit" bao da khoi dong */
  Send_Text("READY\r\n");
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    Read_Bluetooth();

    /* An toan: mat tin hieu joystick qua 0,5 s thi dung xe */
    if (moving && HAL_GetTick() - last_move_time > TIMEOUT_MS) {
        Car_Stop();
    }

    /* An toan: mat lenh coi qua 2 s thi tat coi */
    if (horn_on && HAL_GetTick() - horn_time > HORN_MAX_MS) {
        Horn(0);
    }

    /* Kiem tra anh sang moi 100 ms */
    if (HAL_GetTick() - last_light_time >= 100) {
        last_light_time = HAL_GetTick();
        Update_Light();
    }
  }
  /* USER CODE END 3 */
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

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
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

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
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

/**
  * @brief ADC1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC1_Init(void)
{

  /* USER CODE BEGIN ADC1_Init 0 */

  /* USER CODE END ADC1_Init 0 */

  ADC_ChannelConfTypeDef sConfig = {0};

  /* USER CODE BEGIN ADC1_Init 1 */

  /* USER CODE END ADC1_Init 1 */

  /** Common config
  */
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

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_4;
  sConfig.Rank = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLETIME_55CYCLES_5;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC1_Init 2 */

  /* USER CODE END ADC1_Init 2 */

}

/**
  * @brief TIM3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM3_Init(void)
{

  /* USER CODE BEGIN TIM3_Init 0 */

  /* USER CODE END TIM3_Init 0 */

  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};

  /* USER CODE BEGIN TIM3_Init 1 */

  /* USER CODE END TIM3_Init 1 */
  htim3.Instance = TIM3;
  htim3.Init.Prescaler = 7;
  htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim3.Init.Period = 999;
  htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_PWM_Init(&htim3) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim3, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  if (HAL_TIM_PWM_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM3_Init 2 */

  /* USER CODE END TIM3_Init 2 */
  HAL_TIM_MspPostInit(&htim3);

}

/**
  * @brief TIM4 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM4_Init(void)
{

  /* USER CODE BEGIN TIM4_Init 0 */

  /* USER CODE END TIM4_Init 0 */

  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};

  /* USER CODE BEGIN TIM4_Init 1 */

  /* USER CODE END TIM4_Init 1 */
  htim4.Instance = TIM4;
  htim4.Init.Prescaler = 71;
  htim4.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim4.Init.Period = 999;
  htim4.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim4.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_PWM_Init(&htim4) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim4, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  if (HAL_TIM_PWM_ConfigChannel(&htim4, &sConfigOC, TIM_CHANNEL_3) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM4_Init 2 */

  /* USER CODE END TIM4_Init 2 */
  HAL_TIM_MspPostInit(&htim4);

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 9600;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0|GPIO_PIN_1|GPIO_PIN_8, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12|GPIO_PIN_15, GPIO_PIN_RESET);

  /*Configure GPIO pins : PA0 PA1 PA8 */
  GPIO_InitStruct.Pin = GPIO_PIN_0|GPIO_PIN_1|GPIO_PIN_8;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : PB12 PB15 */
  GPIO_InitStruct.Pin = GPIO_PIN_12|GPIO_PIN_15;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
