/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : I2C1: DS1621 (nhiet do) + LCD 16x2 (PCF8574)
  *                   STM32F103C8 + Proteus
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define LCD_ADDR         (0x20 << 1)   /* 0x40: PCF8574, A0-A2 = GND */
#define DS1621_ADDR      (0x48 << 1)   /* 0x90: DS1621,  A0-A2 = GND */
#define I2C_TIMEOUT      100

/* Bit dieu khien tren PCF8574 */
#define LCD_RS           0x01          /* P0 */
#define LCD_EN           0x04          /* P2 */
#define LCD_BL           0x08          /* P3 - den nen */

/* Lenh cua DS1621 */
#define DS1621_CMD_CONFIG     0xAC     /* truy cap thanh ghi cau hinh */
#define DS1621_CMD_START      0xEE     /* bat dau do */
#define DS1621_CMD_READ_TEMP  0xAA     /* doc nhiet do */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
I2C_HandleTypeDef hi2c1;

/* USER CODE BEGIN PV */
volatile int8_t temperature = 0;                 /* nhiet do doc duoc (do C) */
volatile HAL_StatusTypeDef st_temp = HAL_ERROR;  /* ket qua doc cam bien */
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_I2C1_Init(void);
/* USER CODE BEGIN PFP */
static void LCD_WriteNibble(uint8_t nibble, uint8_t rs);
static void LCD_SendByte(uint8_t value, uint8_t rs);
static void LCD_Cmd(uint8_t cmd);
static void LCD_Data(uint8_t data);
static void LCD_Init(void);
static void LCD_SetCursor(uint8_t row, uint8_t col);
static void LCD_Print(const char *s);
static HAL_StatusTypeDef DS1621_Init(void);
static HAL_StatusTypeDef DS1621_ReadTemp(int8_t *temp);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* ---------------- LCD 16x2 qua PCF8574 (che do 4-bit) ---------------- */

/* Gui DUNG 1 nibble (nua cao cua 'nibble') kem 1 xung E */
static void LCD_WriteNibble(uint8_t nibble, uint8_t rs)
{
  uint8_t ctrl = LCD_BL | (rs ? LCD_RS : 0);
  uint8_t buf[2];

  buf[0] = (nibble & 0xF0) | ctrl | LCD_EN;   /* E = 1 */
  buf[1] = (nibble & 0xF0) | ctrl;            /* E = 0 -> LCD chot du lieu */

  HAL_I2C_Master_Transmit(&hi2c1, LCD_ADDR, buf, 2, I2C_TIMEOUT);
}

/* Gui 1 byte day du = 2 nibble (cao truoc, thap sau) */
static void LCD_SendByte(uint8_t value, uint8_t rs)
{
  LCD_WriteNibble(value & 0xF0, rs);
  LCD_WriteNibble((uint8_t)(value << 4), rs);
}

static void LCD_Cmd(uint8_t cmd)
{
  LCD_SendByte(cmd, 0);
  HAL_Delay(2);
}

static void LCD_Data(uint8_t data)
{
  LCD_SendByte(data, 1);
}

static void LCD_Init(void)
{
  HAL_Delay(50);                  /* LCD can > 40 ms sau khi cap nguon */

  /* Dong bo ve che do 8-bit: chi gui nibble cao */
  LCD_WriteNibble(0x30, 0);
  HAL_Delay(5);
  LCD_WriteNibble(0x30, 0);
  HAL_Delay(1);
  LCD_WriteNibble(0x30, 0);
  HAL_Delay(1);

  /* Chuyen sang che do 4-bit: chi gui nibble cao */
  LCD_WriteNibble(0x20, 0);
  HAL_Delay(1);

  /* Tu day moi gui du 2 nibble */
  LCD_Cmd(0x28);                  /* 4-bit, 2 dong, font 5x8 */
  LCD_Cmd(0x08);                  /* tat hien thi */
  LCD_Cmd(0x01);                  /* xoa man hinh */
  HAL_Delay(2);
  LCD_Cmd(0x06);                  /* tu tang con tro */
  LCD_Cmd(0x0C);                  /* bat hien thi, tat con tro */
}

static void LCD_SetCursor(uint8_t row, uint8_t col)
{
  LCD_Cmd((uint8_t)((row == 0 ? 0x80 : 0xC0) + col));
}

static void LCD_Print(const char *s)
{
  while (*s)
  {
    LCD_Data((uint8_t)*s++);
  }
}

/* ---------------- DS1621: cam bien nhiet do I2C ---------------- */

/* Dat che do do lien tuc va bat dau do */
static HAL_StatusTypeDef DS1621_Init(void)
{
  HAL_StatusTypeDef st;
  uint8_t cfg[2] = {DS1621_CMD_CONFIG, 0x00};   /* 1SHOT = 0: do lien tuc */
  uint8_t cmd    = DS1621_CMD_START;

  st = HAL_I2C_Master_Transmit(&hi2c1, DS1621_ADDR, cfg, 2, I2C_TIMEOUT);
  if (st != HAL_OK)
  {
    return st;
  }
  HAL_Delay(20);                                /* ghi cau hinh vao bo nho trong */

  st = HAL_I2C_Master_Transmit(&hi2c1, DS1621_ADDR, &cmd, 1, I2C_TIMEOUT);
  HAL_Delay(750);                               /* lan do dau tien mat toi da 750 ms */
  return st;
}

/* Doc nhiet do (phan nguyen, do C). Doc 1 byte de ne loi nhan nhieu byte cua Proteus */
static HAL_StatusTypeDef DS1621_ReadTemp(int8_t *temp)
{
  HAL_StatusTypeDef st;
  uint8_t cmd = DS1621_CMD_READ_TEMP;
  uint8_t msb = 0;

  st = HAL_I2C_Master_Transmit(&hi2c1, DS1621_ADDR, &cmd, 1, I2C_TIMEOUT);
  if (st != HAL_OK)
  {
    return st;
  }

  st = HAL_I2C_Master_Receive(&hi2c1, DS1621_ADDR, &msb, 1, I2C_TIMEOUT);
  if (st == HAL_OK)
  {
    *temp = (int8_t)msb;                        /* MSB la so co dau: am duoc */
  }
  return st;
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */
  char line[17];
  int8_t t = 0;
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
  MX_I2C1_Init();
  /* USER CODE BEGIN 2 */
  HAL_Delay(20);

  LCD_Init();
  LCD_SetCursor(0, 0);
  LCD_Print("NHIET DO:");
  LCD_SetCursor(1, 0);
  LCD_Print("Dang do...");

  DS1621_Init();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    st_temp = DS1621_ReadTemp(&t);

    LCD_SetCursor(1, 0);
    if (st_temp == HAL_OK)
    {
      temperature = t;
      /* 0xDF la ky tu dau do trong bang ma cua LCD HD44780 */
      snprintf(line, sizeof(line), "%4d \xDF" "C       ", (int)t);
    }
    else
    {
      snprintf(line, sizeof(line), "Loi cam bien    ");
    }
    LCD_Print(line);

    HAL_Delay(1000);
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

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI_DIV2;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL16;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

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
}

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 100000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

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
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
