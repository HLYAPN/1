/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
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

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
TIM_HandleTypeDef htim1;
TIM_HandleTypeDef htim2;

/* USER CODE BEGIN PV */
/* 当前运行状态 */
uint8_t g_mode = 0;                      /* 当前显示/蜂鸣器模式，0~2 循环 */

/* 按键1软件消抖状态 */
uint8_t g_key1_sample = GPIO_PIN_SET;    /* 当前采样值 */
uint8_t g_key1_filtered = GPIO_PIN_SET;  /* 已稳定输出值 */
uint8_t g_key1_prev = GPIO_PIN_SET;      /* 上一次读取状态，用于边沿检测 */

/* 按键2 EXTI 和软件消抖状态 */
uint8_t g_key2_sample = GPIO_PIN_SET;    /* 预留旧消抖逻辑使用 */
uint8_t g_key2_filtered = GPIO_PIN_SET;  /* 最终稳定按键值 */
uint8_t g_key2_prev = GPIO_PIN_SET;      /* 上一次稳定值，用于按键长按检测 */
uint8_t g_key2_long_hold = 0;            /* 长按优先状态标志 */
volatile uint8_t g_key2_exti_state = GPIO_PIN_SET; /* EXTI 读取到的按键2电平 */
volatile uint8_t g_key2_exti_pending = 0; /* 是否有待处理的 EXTI 消抖事件 */

/* 外设控制状态 */
uint8_t g_buzzer_pwm_on = 0;             /* 蜂鸣器 PWM 当前是否输出 */

/* 时间标志 */
uint32_t g_key1_debounce_ms = 0;         /* 按键1消抖计时 */
uint32_t g_key2_debounce_ms = 0;         /* 旧逻辑保留 */
uint32_t g_key2_exti_debounce_ms = 0;    /* 按键2 EXTI 消抖计时 */
uint32_t g_key2_press_ms = 0;            /* 按键2按下计时 */
uint32_t g_buzzer_toggle_ms = 0;         /* 蜂鸣器断续鸣响切换计时 */
uint32_t g_breath_ms = 0;                /* 呼吸灯 PWM 更新计时 */
int16_t g_breath_duty = 0;               /* 呼吸灯 PWM 当前占空比 */
int8_t g_breath_dir = 1;                 /* 呼吸灯亮度方向，1 递增，-1 递减 */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_TIM1_Init(void);
static void MX_TIM2_Init(void);
/* USER CODE BEGIN PFP */
static void SetRGBState(uint8_t state);
static void SetBuzzerState(uint8_t state);
static void ApplyMode(uint8_t mode);
static void HandleKey1ShortPress(uint8_t key1);
static void HandleKey2LongPress(uint8_t key2, uint32_t now);
static void UpdateDebouncedKeys(uint32_t now);
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin);
/* USER CODE END PFP */

/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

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
  MX_TIM1_Init();
  MX_TIM2_Init();
  /* USER CODE BEGIN 2 */
  HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
  HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1);
  HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_1);
  g_buzzer_pwm_on = 0;
  ApplyMode(g_mode);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    /* 当前系统时间，用于消抖、长按判断和呼吸灯/蜂鸣器定时控制。 */
    uint32_t now = HAL_GetTick();
    UpdateDebouncedKeys(now);

    /* 读取已消抖的按键状态，避免在一次循环中多次读取原始 GPIO。 */
    uint8_t key1 = g_key1_filtered;
    uint8_t key2 = g_key2_filtered;

    /* 按键1短按：从高电平到低电平的下降沿触发模式切换。 */
    HandleKey1ShortPress(key1);

    /* 按键2长按：按住 500 ms 后进入优先显示绿灯状态，松手后恢复原模式。 */
    HandleKey2LongPress(key2, now);

    /* 普通模式刷新：只有未处于按键2长按优先状态时，才按当前模式设置 RGB 和蜂鸣器。 */
    if (g_key2_long_hold == 0)
    {
      if (g_mode == 2)
      {
        /* 呼吸灯模式：每 10 ms 更新一次 PWM 占空比，形成平滑亮度变化。 */
        if ((HAL_GetTick() - g_breath_ms) > 10)
        {
          g_breath_ms = HAL_GetTick();
          g_breath_duty += g_breath_dir * 10;
          if (g_breath_duty >= 1000)
          {
            /* 达到最大亮度后开始减小。 */
            g_breath_duty = 1000;
            g_breath_dir = -1;
          }
          else if (g_breath_duty <= 0)
          {
            /* 达到最小亮度后开始增大。 */
            g_breath_duty = 0;
            g_breath_dir = 1;
          }
          __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, g_breath_duty);
        }
        /* 呼吸灯模式下，蜂鸣器应进入间断鸣响，以配合模式效果。 */
        SetBuzzerState(2);
      }
      else
      {
        /* 模式 0 和 1 在每次循环中保持对应的 RGB/蜂鸣器状态。 */
        SetRGBState(g_mode);
        SetBuzzerState(g_mode);
      }
    }

    /* 休眠 5 ms，降低主循环占用，仍然保证按键和呼吸灯响应及时。 */
    HAL_Delay(5);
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

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief TIM1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM1_Init(void)
{

  /* USER CODE BEGIN TIM1_Init 0 */

  /* USER CODE END TIM1_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};
  TIM_BreakDeadTimeConfigTypeDef sBreakDeadTimeConfig = {0};

  /* USER CODE BEGIN TIM1_Init 1 */

  /* USER CODE END TIM1_Init 1 */
  htim1.Instance = TIM1;
  htim1.Init.Prescaler = 7;
  htim1.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim1.Init.Period = 999;
  htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim1.Init.RepetitionCounter = 0;
  htim1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
  if (HAL_TIM_Base_Init(&htim1) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim1, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_Init(&htim1) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim1, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCNPolarity = TIM_OCNPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  sConfigOC.OCIdleState = TIM_OCIDLESTATE_RESET;
  sConfigOC.OCNIdleState = TIM_OCNIDLESTATE_RESET;
  if (HAL_TIM_PWM_ConfigChannel(&htim1, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  sBreakDeadTimeConfig.OffStateRunMode = TIM_OSSR_DISABLE;
  sBreakDeadTimeConfig.OffStateIDLEMode = TIM_OSSI_DISABLE;
  sBreakDeadTimeConfig.LockLevel = TIM_LOCKLEVEL_OFF;
  sBreakDeadTimeConfig.DeadTime = 0;
  sBreakDeadTimeConfig.BreakState = TIM_BREAK_DISABLE;
  sBreakDeadTimeConfig.BreakPolarity = TIM_BREAKPOLARITY_HIGH;
  sBreakDeadTimeConfig.AutomaticOutput = TIM_AUTOMATICOUTPUT_DISABLE;
  if (HAL_TIMEx_ConfigBreakDeadTime(&htim1, &sBreakDeadTimeConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM1_Init 2 */

  /* USER CODE END TIM1_Init 2 */
  HAL_TIM_MspPostInit(&htim1);

}

/**
  * @brief TIM2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM2_Init(void)
{

  /* USER CODE BEGIN TIM2_Init 0 */

  /* USER CODE END TIM2_Init 0 */

  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};

  /* USER CODE BEGIN TIM2_Init 1 */

  /* USER CODE END TIM2_Init 1 */
  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 7;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 999;
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
  if (HAL_TIM_PWM_Init(&htim2) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  if (HAL_TIM_PWM_ConfigChannel(&htim2, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM2_Init 2 */

  /* USER CODE END TIM2_Init 2 */
  HAL_TIM_MspPostInit(&htim2);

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

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(RGB_R_GPIO_Port, RGB_R_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : key_2_Pin */
  /* 按键2使用外部中断触发，PA7 上拉，检测上升沿和下降沿变化 */
  GPIO_InitStruct.Pin = key_2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING_FALLING;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(key_2_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : RGB_R_Pin */
  GPIO_InitStruct.Pin = RGB_R_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(RGB_R_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : key_1_Pin */
  GPIO_InitStruct.Pin = key_1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(key_1_GPIO_Port, &GPIO_InitStruct);

  /* EXTI interrupt init*/
  HAL_NVIC_SetPriority(EXTI9_5_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
/*
 * @brief  将当前模式应用到 RGB 与蜂鸣器。
 * @param  mode: 0=绿常亮+鸣响, 1=红常亮+静音, 2=绿呼吸+间断鸣响
 *
 * 该函数主要用于初始化和模式切换时一次性设置 RGB 与蜂鸣器的目标状态，
 * 由具体状态函数负责处理 GPIO/PWM 控制细节。
 */
static void ApplyMode(uint8_t mode)
{
  if (mode == 0)
  {
    SetRGBState(0);      /* 绿 灯 常 亮 */
    SetBuzzerState(0);   /* 蜂鸣器持续鸣响 */
  }
  else if (mode == 1)
  {
    SetRGBState(1);      /* 红灯常亮 */
    SetBuzzerState(1);   /* 蜂鸣器静音 */
  }
  else
  {
    SetRGBState(2);      /* 绿灯呼吸 */
    SetBuzzerState(2);   /* 蜂鸣器间断鸣响 */
  }
}

/*
 * @brief  读取按键1的边沿，并在短按时切换模式。
 * @param  key1: 消抖后的按键1电平
 *
 * 仅在按键从未按下状态（高电平）变为按下状态（低电平）时
 * 才触发模式加一，并将模式编号循环到 0~2。
 */
static void HandleKey1ShortPress(uint8_t key1)
{
  if ((key1 == GPIO_PIN_RESET) && (g_key1_prev == GPIO_PIN_SET))
  {
    g_mode++;
    if (g_mode > 2)
    {
      g_mode = 0;
    }
    ApplyMode(g_mode);
  }
  g_key1_prev = key1;
}

/*
 * @brief  处理按键2的长按与松手动作。
 * @param  key2: 消抖后的按键2电平
 * @param  now : 当前系统时间（ms）
 *
 * 按键2按下时开始计时，超过 500 ms 进入“长按优先”状态；
 * 松手时退出长按状态并立即关闭 RGB 与蜂鸣器输出。
 */
static void HandleKey2LongPress(uint8_t key2, uint32_t now)
{
  if (key2 == GPIO_PIN_RESET)
  {
    if (g_key2_prev == GPIO_PIN_SET)
    {
      /* 检测到按键刚刚按下，记录按下时间。 */
      g_key2_press_ms = now;
    }

    if ((now - g_key2_press_ms) > 500)
    {
      g_key2_long_hold = 1;
      /* 长按优先：只保持绿灯常亮，红灯熄灭，蜂鸣器静音。 */
      __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, 900);
      HAL_GPIO_WritePin(RGB_R_GPIO_Port, RGB_R_Pin, GPIO_PIN_RESET);
      HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_1);
      g_buzzer_pwm_on = 0;
    }
  }
  else
  {
    if (g_key2_long_hold)
    {
      g_key2_long_hold = 0;
    }
    g_key2_press_ms = 0;
    /* 松手后立即关闭 RGB ，保证长按释放时恢复空闲状态。 */
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, 0);
    HAL_GPIO_WritePin(RGB_R_GPIO_Port, RGB_R_Pin, GPIO_PIN_RESET);
    HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_1);
    g_buzzer_pwm_on = 0;
  }
  g_key2_prev = key2;
}

/*
 * @brief  对两个按键做软件消抖。
 * @param  now: 当前系统时间（ms）
 *
 * 采用 20 ms 的稳定时间窗口，只有连续 20 ms 内采样值不变时，
 * 才认为按键状态稳定并更新过滤后的按键值。
 */
static void UpdateDebouncedKeys(uint32_t now)
{
  /* 按键1继续使用软件消抖读取 */
  uint8_t key1_raw = HAL_GPIO_ReadPin(key_1_GPIO_Port, key_1_Pin);

  if (key1_raw != g_key1_sample)
  {
    g_key1_sample = key1_raw;
    g_key1_debounce_ms = now;
  }
  if ((now - g_key1_debounce_ms) >= 20)
  {
    g_key1_filtered = g_key1_sample;
  }

  /* 按键2使用 EXTI 触发后再做 20 ms 软件消抖，避免机械抖动误判 */
  if (g_key2_exti_pending)
  {
    if ((now - g_key2_exti_debounce_ms) >= 20)
    {
      g_key2_filtered = g_key2_exti_state;
      g_key2_exti_pending = 0;
    }
  }
}

/**
 * @brief  External interrupt callback for key2.
 * @param  GPIO_Pin: Pin that triggered the interrupt
 */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin == key_2_Pin)
  {
    g_key2_exti_state = HAL_GPIO_ReadPin(key_2_GPIO_Port, key_2_Pin);
    g_key2_exti_debounce_ms = HAL_GetTick();
    g_key2_exti_pending = 1;
  }
}

/*
 * @brief  根据模式设置 RGB 灯状态。
 * @param  state: 0=绿常亮, 1=红常亮, 2=绿呼吸
 *
 * 注意：本设计中绿灯由 TIM1 PWM 控制，红灯由 PA9 推挽输出控制。
 * 当 GPIO 置位为 GPIO_PIN_SET 时，红灯点亮；置为 GPIO_PIN_RESET 时，红灯熄灭。

 */
static void SetRGBState(uint8_t state)
{
  /* 红灯高电平点亮、低电平熄灭 */
  if (state == 0)
  {
    /* 绿灯常亮：PWM 占空比高；红灯强制熄灭。 */
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, 900);
    HAL_GPIO_WritePin(RGB_R_GPIO_Port, RGB_R_Pin, GPIO_PIN_RESET);
  }
  else if (state == 1)
  {
    /* 红灯常亮：PWM 置零；红灯强制点亮。 */
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, 0);
    HAL_GPIO_WritePin(RGB_R_GPIO_Port, RGB_R_Pin, GPIO_PIN_SET);
  }
  else
  {
    /* 绿灯呼吸：从暗到亮再回到暗；红灯保持熄灭。 */
    g_breath_duty = 0;
    g_breath_dir = 1;
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, 0);
    HAL_GPIO_WritePin(RGB_R_GPIO_Port, RGB_R_Pin, GPIO_PIN_RESET);
  }
}

/*
 * @brief  根据模式设置蜂鸣器状态。
 * @param  state: 0=持续鸣响, 1=静音, 2=间断鸣响
 *
 * 这里使用 TIM2 PWM 输出驱动被动蜂鸣器，确保音调稳定。
 */
static void SetBuzzerState(uint8_t state)
{
  if (state == 0)
  {
    /* 采用 TIM2 PWM 驱动 PA0，被动蜂鸣器才能发出稳定音调。 */
    HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, 500);
    g_buzzer_pwm_on = 1;
  }
  else if (state == 1)
  {
    /* 静音：停止 PWM 输出。 */
    HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_1);
    g_buzzer_pwm_on = 0;
  }
  else
  {
    /* 间断鸣响：每 250 ms 切换一次 PWM 输出。 */
    if ((HAL_GetTick() - g_buzzer_toggle_ms) > 250)
    {
      g_buzzer_toggle_ms = HAL_GetTick();
      g_buzzer_pwm_on = !g_buzzer_pwm_on;
      if (g_buzzer_pwm_on)
      {
        HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1);
        __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, 500);
      }
      else
      {
        HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_1);
      }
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
