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
#include "menu.h"
#include "Pedometer.h"
#include "Bluetooth.h"
#include "Debug.h"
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
/* Definitions for defaultTask */
osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for CreateTasks */
osThreadId_t CreateTasksHandle;
const osThreadAttr_t CreateTasks_attributes = {
  .name = "CreateTasks",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for CreateTask */
osThreadId_t CreateTaskHandle;
const osThreadAttr_t CreateTask_attributes = {
  .name = "CreateTask",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityHigh2,
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void *argument);
void WatchUI(void *argument);
void TaskBT(void *argument);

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
  /* creation of defaultTask */
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  /* creation of CreateTasks */
  CreateTasksHandle = osThreadNew(WatchUI, NULL, &CreateTasks_attributes);

  /* creation of CreateTask */
  CreateTaskHandle = osThreadNew(TaskBT, NULL, &CreateTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
  /* Infinite loop */
  for(;;)
  {
	 
    osDelay(1);
  }
  /* USER CODE END StartDefaultTask */
}

/* USER CODE BEGIN Header_WatchUI */
/**
* @brief Function implementing the CreateTasks thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_WatchUI */
void WatchUI(void *argument)
{
  /* USER CODE BEGIN WatchUI */
  /* Infinite loop */
  int clkflag1;
  for(;;)
  {
	clkflag1=First_Page_Clock();
	if(clkflag1==1){Menu();}
	else if(clkflag1==2){SettingPage();}
    osDelay(1);
  }
  /* USER CODE END WatchUI */
}

/* USER CODE BEGIN Header_TaskBT */
/**
* @brief Function implementing the CreateTask thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_TaskBT */
void TaskBT(void *argument)
{
  /* USER CODE BEGIN TaskBT */
  /* Infinite loop */
 TickType_t last = xTaskGetTickCount();

    

#if BT_KEEP_AWAKE

    extern volatile uint8_t prevent_stop1_flag;
    prevent_stop1_flag = 1;
#endif

    for (;;)
    {
        BT_PushHeartRate(HeartRate_BPM, HeartRate_Valid);
        BT_PushSpO2(SpO2, SpO2_Valid);
        BT_Report();                                  

        DBG_LOG("[BT] step=%lu heart rate=%ld spo2=%ld\r\n",   
                (unsigned long)Pedometer_GetStepCount(),
                (long)BT_GetHeartRate(),
                (long)BT_GetSpO2());

      osDelay(BT_REPORT_PERIOD_MS);
    }
  /* USER CODE END TaskBT */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/* USER CODE END Application */

