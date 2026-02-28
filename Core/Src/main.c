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
#include "eth.h"
#include "i2c.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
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

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MPU_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

#define PCF8574_WRITE_ADDR 0x40
#define PCF8574_READ_ADDR  0x41

// LAN8720 硬件复位函数
void LAN8720_HardwareReset(void) {
    uint8_t port_data = 0;

    // 1. 读取当前 PCF8574 的端口状态
    // 参数：I2C句柄, 设备读地址, 数据存放地址, 数据长度, 超时时间
    HAL_I2C_Master_Receive(&hi2c2, PCF8574_READ_ADDR, &port_data, 1, HAL_MAX_DELAY);

    // 2. 让 P4 输出 1：三极管导通，拉低 ETH_RESET，开始复位
    port_data |= (1 << 4);  // 将第 4 位置 1，其他位保持不变
    HAL_I2C_Master_Transmit(&hi2c2, PCF8574_WRITE_ADDR, &port_data, 1, HAL_MAX_DELAY);
    
    // 3. 保持复位状态至少 50 毫秒
    HAL_Delay(50);

    // 4. 让 P4 输出 0：三极管截止，ETH_RESET 被拉高，结束复位
    port_data &= ~(1 << 4); // 将第 4 位清 0，其他位保持不变
    HAL_I2C_Master_Transmit(&hi2c2, PCF8574_WRITE_ADDR, &port_data, 1, HAL_MAX_DELAY);
    
    // 5. 等待 LAN8720 内部逻辑初始化完成
    HAL_Delay(50);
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

  /* MPU Configuration--------------------------------------------------------*/
  MPU_Config();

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
  MX_ETH_Init();
  MX_I2C2_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
uint32_t phy_id1 = 0;
  uint32_t reg_value = 0;
  uint32_t timeout = 0;
  uint32_t phy_addr = 0; // 如果读不到，记得尝试改成 1
  char tx_buffer[64];    

  // 1. 硬件复位（拉低引脚再拉高，你之前已经写好了）
  LAN8720_HardwareReset();
  
  // 2. 第一层校验：检查接口是否活着
  HAL_ETH_ReadPHYRegister(&heth, phy_addr, 0x02, &phy_id1);
  if(phy_id1 != 0x0007) {
      Debug_SendStringToUsart1("Error: LAN8720 Dead! (Check Hardware Reset or 50Mhz Clock)\r\n");
      while(1); // 芯片没醒，直接死循环停机
  }
  Debug_SendStringToUsart1("Step 1 OK: LAN8720 Alive!\r\n");

  // 3. 第二层校验：触发软复位并等待它完成
  // 读取 0x00 寄存器当前的值
  HAL_ETH_ReadPHYRegister(&heth, phy_addr, 0x00, &reg_value);
  // 将 Bit 15 置 1，触发软复位
  reg_value |= 0x8000; 
  HAL_ETH_WritePHYRegister(&heth, phy_addr, 0x00, reg_value);

  Debug_SendStringToUsart1("Waiting for internal init...\r\n");

  // 4. 轮询等待 Bit 15 变成 0
  timeout = 0;
  do {
      HAL_ETH_ReadPHYRegister(&heth, phy_addr, 0x00, &reg_value);
      timeout++;
      HAL_Delay(1); // 每次等 1 毫秒
  } while((reg_value & 0x8000) && (timeout < 500)); // 最多等 500 毫秒

  // 5. 判断启动结果
  if(timeout >= 500) {
      Debug_SendStringToUsart1("Error: LAN8720 Init Timeout! (Is the 50MHz clock running?)\r\n");
  } else {
      sprintf(tx_buffer, "Step 2 OK: LAN8720 Ready! (Took %u ms)\r\n", (unsigned int)timeout);
      Debug_SendStringToUsart1(tx_buffer);
  }

  if (HAL_ETH_Start(&heth) == HAL_OK) {
      Debug_SendStringToUsart1("STM32 MAC and DMA Started! Listening to the network...\r\n");
  } else {
      Debug_SendStringToUsart1("Failed to start MAC!\r\n");
  }
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */
    // 声明一个空指针，HAL库如果抓到数据，会自动让这个指针指向数据存放的内存地址
      void *pRxData = NULL; 

      // 调用 ReadData，传入 pRxData 的地址
      if (HAL_ETH_ReadData(&heth, &pRxData) == HAL_OK)
      {
          // F7/H7 的新版 API，长度存放在 RxDescList.RxDataLength 里
          uint32_t framelength = heth.RxDescList.RxDataLength;
          uint8_t *rx_buffer = (uint8_t *)pRxData; // 把 void* 转成可以按字节读取的 uint8_t*

          // 确保指针不为空，且以太网帧头至少有 14 个字节
          if (rx_buffer != NULL && framelength >= 14) {
              char msg[128];
              sprintf(msg, "\r\n--- 抓到一只野生数据包! (长度: %u 字节) ---\r\n", (unsigned int)framelength);
              Debug_SendStringToUsart1(msg);

              // 打印目标 MAC 地址 (前6个字节)
              sprintf(msg, "目标 MAC : %02X:%02X:%02X:%02X:%02X:%02X\r\n", 
                      rx_buffer[0], rx_buffer[1], rx_buffer[2], rx_buffer[3], rx_buffer[4], rx_buffer[5]);
              Debug_SendStringToUsart1(msg);

              // 打印源 MAC 地址 (第7到12个字节)
              sprintf(msg, "源 MAC   : %02X:%02X:%02X:%02X:%02X:%02X\r\n", 
                      rx_buffer[6], rx_buffer[7], rx_buffer[8], rx_buffer[9], rx_buffer[10], rx_buffer[11]);
              Debug_SendStringToUsart1(msg);

              // 打印以太网类型/协议 (第13和14个字节)
              uint16_t eth_type = (rx_buffer[12] << 8) | rx_buffer[13];
              sprintf(msg, "协议类型 : 0x%04X ", eth_type);
              Debug_SendStringToUsart1(msg);

              // 简单判断一下是什么包
              if (eth_type == 0x0806)      Debug_SendStringToUsart1("(这是 ARP 广播包!)\r\n");
              else if (eth_type == 0x0800) Debug_SendStringToUsart1("(这是 IPv4 包!)\r\n");
              else if (eth_type == 0x86DD) Debug_SendStringToUsart1("(这是 IPv6 包!)\r\n");
              else                         Debug_SendStringToUsart1("(其他类型包)\r\n");
          }
          
          // 注意：F7/H7 的驱动在处理完数据后，通常需要主动释放描述符或构建新的描述符交还给 DMA
          // 这里为了简单抓包测试先忽略，只要能抓出第一个包就是胜利！
      }
      
      // 歇一会儿，防止疯狂刷新
      HAL_Delay(50);
    Debug_SendStringToUsart1("\r\nMain while!");
    /* USER CODE BEGIN 3 */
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
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 216;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 2;
  RCC_OscInitStruct.PLL.PLLR = 2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Activate the Over-Drive mode
  */
  if (HAL_PWREx_EnableOverDrive() != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_7) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

 /* MPU Configuration */

void MPU_Config(void)
{
  MPU_Region_InitTypeDef MPU_InitStruct = {0};

  /* Disables the MPU */
  HAL_MPU_Disable();

  /** Initializes and configures the Region and the memory to be protected
  */
  MPU_InitStruct.Enable = MPU_REGION_ENABLE;
  MPU_InitStruct.Number = MPU_REGION_NUMBER0;
  MPU_InitStruct.BaseAddress = 0x0;
  MPU_InitStruct.Size = MPU_REGION_SIZE_4GB;
  MPU_InitStruct.SubRegionDisable = 0x87;
  MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL0;
  MPU_InitStruct.AccessPermission = MPU_REGION_NO_ACCESS;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  MPU_InitStruct.IsShareable = MPU_ACCESS_SHAREABLE;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);
  /* Enables the MPU */
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

}

/**
  * @brief  Period elapsed callback in non blocking mode
  * @note   This function is called  when TIM4 interrupt took place, inside
  * HAL_TIM_IRQHandler(). It makes a direct call to HAL_IncTick() to increment
  * a global variable "uwTick" used as application time base.
  * @param  htim : TIM handle
  * @retval None
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  /* USER CODE BEGIN Callback 0 */

  /* USER CODE END Callback 0 */
  if (htim->Instance == TIM4)
  {
    HAL_IncTick();
  }
  /* USER CODE BEGIN Callback 1 */

  /* USER CODE END Callback 1 */
}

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
