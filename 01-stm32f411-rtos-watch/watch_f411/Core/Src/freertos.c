/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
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
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "MyDefine.h"
#include "app_sensor.h"
#include "app_battery.h"
#include "app_power.h"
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
/* USER CODE BEGIN Variables */

/* USER CODE END Variables */
/* Definitions for guiTask */
osThreadId_t guiTaskHandle;
const osThreadAttr_t guiTask_attributes = {
  .name = "guiTask",
  .stack_size = 1024 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for heartbeatTask */
osThreadId_t heartbeatTaskHandle;
const osThreadAttr_t heartbeatTask_attributes = {
  .name = "heartbeatTask",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityBelowNormal,
};
/* Definitions for opticalTask */
osThreadId_t opticalTaskHandle;
const osThreadAttr_t opticalTask_attributes = {
  .name = "opticalTask",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityBelowNormal1,
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

void StartGuiTask(void *argument);
void StartHeartbeatTask(void *argument);
void StartOpticalTask(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of guiTask */
  guiTaskHandle = osThreadNew(StartGuiTask, NULL, &guiTask_attributes);

  /* creation of heartbeatTask */
  heartbeatTaskHandle = osThreadNew(StartHeartbeatTask, NULL, &heartbeatTask_attributes);

  /* creation of opticalTask */
  opticalTaskHandle = osThreadNew(StartOpticalTask, NULL, &opticalTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
	  configASSERT(guiTaskHandle != NULL); // 确认GUI任务创建成功
		configASSERT(heartbeatTaskHandle != NULL); // 确认心跳任务创建成功
  if (opticalTaskHandle == NULL)
  {
    g_em7028_sample_status = APP_EM7028_TASK_ERROR;
  }
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  app_power_init();
  if (opticalTaskHandle == NULL)
  {
    app_power_sensor_offline();
  }
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartGuiTask */
/**
  * @brief  Function implementing the guiTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartGuiTask */
void StartGuiTask(void *argument)
{
  /* USER CODE BEGIN StartGuiTask */
  /* Infinite loop */
  (void)argument; // 当前任务不使用创建参数
  app_lvgl_init(); // 仅由GUI任务初始化LCD和LVGL一次
  key_init(); // 仅由GUI任务初始化按键一次
  for (;;) // 任务持续运行，不能返回
  { // GUI循环开始
    key_scan(); // 先处理实体键，再处理同轮的抬腕通知。
    app_lvgl_step(); // 处理时间推进、标签更新及像素发送
    app_task_monitor_gui_step(); // 记录循环次数和历史最小剩余栈
    osDelay(2U); // 短阻塞2个内核tick，兼顾100Hz触控轮询与后台传感器及心跳调度
		} // GUI循环结束
  /* USER CODE END StartGuiTask */
}

/* USER CODE BEGIN Header_StartHeartbeatTask */
/**
* @brief Function implementing the heartbeatTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartHeartbeatTask */
void StartHeartbeatTask(void *argument)
{
  /* USER CODE BEGIN StartHeartbeatTask */
  /* Infinite loop */
  (void)argument; // 心跳任务不使用创建参数
  for (;;) // 心跳独立循环
  { // 心跳循环开始
    app_bringup_step(); // 更新已有板级运行观察
    app_battery_step();
    app_task_monitor_heartbeat_step(); // 记录心跳次数和栈余量
    app_power_heartbeat_checkpoint();
    osDelay(500U); // 当前1000Hz下约等待500ms，不接触LVGL或SPI
  } // 心跳循环结束
  /* USER CODE END StartHeartbeatTask */
}

/* USER CODE BEGIN Header_StartOpticalTask */
/**
* @brief Function implementing the opticalTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartOpticalTask */
void StartOpticalTask(void *argument)
{
  /* USER CODE BEGIN StartOpticalTask */
  (void)argument;
  app_sensor_run(guiTaskHandle);
  /* USER CODE END StartOpticalTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/* USER CODE END Application */

