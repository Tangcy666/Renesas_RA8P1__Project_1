#ifndef LOGGING_H
#define LOGGING_H

#include "hal_data.h"
#include "../Hardware/SysTick.h"

// #include "FreeRTOS.h"
// #include "semphr.h"
// #include "task.h"
// #include "queue.h"
//#include "../Hardware/uart.h"
// #include "../Hardware/SysTick.h"

#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "shared_data.h"

// 日志级别定义
typedef enum
{
    LOG_LEVEL_ERROR = 0,
    LOG_LEVEL_WARN = 1,
    LOG_LEVEL_INFO = 2,
    LOG_LEVEL_DEBUG = 3,
    LOG_LEVEL_TRACE = 4
} log_level_t;

// 日志配置
#define LOG_QUEUE_SIZE 32
#define LOG_MESSAGE_MAX_LENGTH 1024
// #define LOG_TASK_STACK_SIZE 1024
// #define LOG_TASK_PRIORITY 2

// 日志消息结构
typedef struct
{
    log_level_t level;
    char message[LOG_MESSAGE_MAX_LENGTH];
    // TickType_t timestamp;
    uint32_t timestamp;
} log_message_t;

// 全局变量声明
// extern QueueHandle_t g_log_queue;
// extern SemaphoreHandle_t g_log_mutex;
extern log_level_t g_current_log_level;

// 函数声明
void Logging_Init(void);
void vLoggingPrint(log_level_t level, const char *format, ...);
void logging_task(void *pvParameters);
void logging_set_level(log_level_t level);
log_level_t logging_get_level(void);
// 简单打印函数
void Print(const char *format, ...);

// 便捷宏定义
#define LOG_ERROR(format, ...) vLoggingPrint(LOG_LEVEL_ERROR, format, ##__VA_ARGS__)
#define LOG_WARN(format, ...) vLoggingPrint(LOG_LEVEL_WARN, format, ##__VA_ARGS__)
#define LOG_INFO(format, ...) vLoggingPrint(LOG_LEVEL_INFO, format, ##__VA_ARGS__)
#define LOG_DEBUG(format, ...) vLoggingPrint(LOG_LEVEL_DEBUG, format, ##__VA_ARGS__)
#define LOG_TRACE(format, ...) vLoggingPrint(LOG_LEVEL_TRACE, format, ##__VA_ARGS__)

#endif // LOGGING_H
