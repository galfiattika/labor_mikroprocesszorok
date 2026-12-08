/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2024 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "i2c.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "OLED.h"
#include <stdio.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
// A kijelzo megjelenitesi modjai (a B1 gombbal lepkedunk koztuk)
typedef enum
{
    MODE_RAW = 0,      // nyers ADC ertek (0..4095)
    MODE_VOLTAGE,      // feszultseg voltban
    MODE_BAR,          // savdiagram + szazalek
    MODE_COUNT         // modok szama (ez nem mod, csak szamlalo)
} Display_Mode;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define ADC_MAX          4095u   // 12 bites ADC maximuma
#define VREF_MV          3300u   // referencia feszultseg mV-ban
#define DEBOUNCE_MS      200u    // gomb pergesmentesites ideje
#define REFRESH_MS       100u    // kijelzo frissitesi ideje

// A Nucleo-F446ZE beepitett LED-jei
#define LD1_PORT         GPIOB
#define LD1_PIN          GPIO_PIN_0    // zold
#define LD2_PORT         GPIOB
#define LD2_PIN          GPIO_PIN_7    // kek
#define LD3_PORT         GPIOB
#define LD3_PIN          GPIO_PIN_14   // piros
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
// Ezeket megszakitasbol (ISR) irjuk, ezert volatile
volatile uint16_t adc_raw = 0;            // utolso ADC meres (szurve)
volatile Display_Mode mode = MODE_RAW;    // aktualis kijelzesi mod
volatile uint32_t last_press_tick = 0;    // utolso gombnyomas ideje (ms)
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
static void Display_Header(const char* title);
static void Display_Raw(uint16_t value);
static void Display_Voltage(uint16_t value);
static void Display_Bar(uint16_t value);
static void Leds_Init(void);
static void Leds_Level(uint16_t value);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
// Fejlec: mod sorszama + nev, alatta egy vonal
static void Display_Header(const char* title)
{
    char line[22];
    sprintf(line, "%d/%d %s", (int)mode + 1, (int)MODE_COUNT, title);
    OLED_SetCursor(0, 0);
    OLED_WriteString(line, Font_7x10, WHITE);
    OLED_DrawLine(0, 12, OLED_WIDTH - 1, 12, WHITE);
}

// 1. mod: nyers ADC ertek nagy betukkel
static void Display_Raw(uint16_t value)
{
    char text[8];
    Display_Header("ADC ertek");
    sprintf(text, "%4u", value);
    OLED_SetCursor(30, 20);
    OLED_WriteString(text, Font_16x26, WHITE);
    OLED_SetCursor(0, 54);
    OLED_WriteString("tartomany: 0..4095", Font_6x8, WHITE);
}

// 2. mod: feszultseg (egesz szamokkal szamolunk, nincs float printf)
static void Display_Voltage(uint16_t value)
{
    char text[12];
    uint32_t mv = ((uint32_t)value * VREF_MV) / ADC_MAX;
    Display_Header("Feszultseg");
    sprintf(text, "%lu.%02luV", mv / 1000u, (mv % 1000u) / 10u);
    OLED_SetCursor(14, 20);
    OLED_WriteString(text, Font_16x26, WHITE);
    sprintf(text, "%lu mV", mv);
    OLED_SetCursor(0, 54);
    OLED_WriteString(text, Font_6x8, WHITE);
}

// 3. mod: savdiagram + szazalek
static void Display_Bar(uint16_t value)
{
    char text[8];
    uint8_t percent = (uint8_t)(((uint32_t)value * 100u) / ADC_MAX);
    uint8_t width   = (uint8_t)(((uint32_t)value * 123u) / ADC_MAX); // belso szelesseg: 0..123

    Display_Header("Savdiagram");

    // keret
    OLED_DrawRectangle(0, 18, OLED_WIDTH - 1, 38, WHITE);
    // kitoltes fuggoleges vonalakkal
    for (uint8_t x = 0; x < width; x++)
    {
        OLED_DrawLine(2 + x, 20, 2 + x, 36, WHITE);
    }

    sprintf(text, "%3u%%", percent);
    OLED_SetCursor(42, 44);
    OLED_WriteString(text, Font_11x18, WHITE);
}

// A beepitett LD1..LD3 labak beallitasa kimenetnek
static void Leds_Init(void)
{
    GPIO_InitTypeDef led = {0};
    __HAL_RCC_GPIOB_CLK_ENABLE();
    led.Pin   = LD1_PIN | LD2_PIN | LD3_PIN;
    led.Mode  = GPIO_MODE_OUTPUT_PP;
    led.Pull  = GPIO_NOPULL;
    led.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB, &led);
    HAL_GPIO_WritePin(GPIOB, LD1_PIN | LD2_PIN | LD3_PIN, GPIO_PIN_RESET);
}

// Szintjelzo: 0..4 szint (kb. 820-onkent egy lepes)
// Beepitett LED-ek: LD1..LD3, kulso LED-ek (opcionalis): HMI_LED_1..4 (PD7..PD4)
static void Leds_Level(uint16_t value)
{
    uint8_t n = (uint8_t)(((uint32_t)value * 5u) / (ADC_MAX + 1u)); // 0..4

    // beepitett LED-ek
    HAL_GPIO_WritePin(LD1_PORT, LD1_PIN, (n >= 1) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LD2_PORT, LD2_PIN, (n >= 2) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LD3_PORT, LD3_PIN, (n >= 3) ? GPIO_PIN_SET : GPIO_PIN_RESET);

    // kulso LED-ek (ha be vannak kotve, ellenallassal!)
    HAL_GPIO_WritePin(HMI_LED_1_GPIO_Port, HMI_LED_1_Pin, (n >= 1) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(HMI_LED_2_GPIO_Port, HMI_LED_2_Pin, (n >= 2) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(HMI_LED_3_GPIO_Port, HMI_LED_3_Pin, (n >= 3) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(HMI_LED_4_GPIO_Port, HMI_LED_4_Pin, (n >= 4) ? GPIO_PIN_SET : GPIO_PIN_RESET);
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
  MX_ADC1_Init();
  MX_I2C2_Init();
  /* USER CODE BEGIN 2 */

  Leds_Init();
  OLED_Init();

  // Indulo kepernyo
  OLED_Fill(BLACK);
  OLED_SetCursor(10, 10);
  OLED_WriteString("Mini projekt", Font_7x10, WHITE);
  OLED_SetCursor(10, 30);
  OLED_WriteString("OLED+POT+GOMB", Font_7x10, WHITE);
  OLED_UpdateScreen();
  HAL_Delay(1500);

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */

    // 1) ADC meres inditasa megszakitassal -> HAL_ADC_ConvCpltCallback
    HAL_ADC_Start_IT(&hadc1);

    // 2) Ertek es mod kiolvasasa (lokalis masolat)
    uint16_t value = adc_raw;
    Display_Mode current = mode;

    // 3) Kijelzes a modtol fuggoen
    OLED_Fill(BLACK);
    switch (current)
    {
        case MODE_RAW:     Display_Raw(value);     break;
        case MODE_VOLTAGE: Display_Voltage(value); break;
        case MODE_BAR:     Display_Bar(value);     break;
        default:           break;
    }
    OLED_UpdateScreen();

    // 4) LED szintjelzo
    Leds_Level(value);

    HAL_Delay(REFRESH_MS);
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

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE3);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_BYPASS;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 4;
  RCC_OscInitStruct.PLL.PLLN = 64;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 7;
  RCC_OscInitStruct.PLL.PLLR = 2;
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
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV4;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

// ADC konverzio vege: egyszeru szures (mozgo atlag kozelites, 1/4 suly)
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef* hadc)
{
    if (hadc->Instance == ADC1)
    {
        uint16_t sample = (uint16_t)HAL_ADC_GetValue(hadc);
        adc_raw = (uint16_t)((adc_raw * 3u + sample) / 4u);
    }
}

// Gomb megszakitas (EXTI): B1 (USER_Btn, PC13) lepteti a modot
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == USER_Btn_Pin)
    {
        uint32_t now = HAL_GetTick();
        if ((now - last_press_tick) > DEBOUNCE_MS)   // pergesmentesites
        {
            last_press_tick = now;
            mode = (Display_Mode)((mode + 1) % MODE_COUNT);
        }
    }
}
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

#ifdef  USE_FULL_ASSERT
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
