#include "logging.h"

// 全局变量定义
// QueueHandle_t g_log_queue = NULL;
// SemaphoreHandle_t g_log_mutex = NULL;
log_level_t g_current_log_level = LOG_LEVEL_DEBUG;

// 日志系统初始化
void Logging_Init(void)
{
    // 创建互斥锁用于保护日志资源
    // g_log_mutex = xSemaphoreCreateMutex();
    // if (g_log_mutex == NULL)
    // {
    //     // 互斥锁创建失败，无法继续
    //     while (1)
    //         ;
    // }

    // 创建日志消息队列
    // g_log_queue = xQueueCreate(LOG_QUEUE_SIZE, sizeof(log_message_t));
    // if (g_log_queue == NULL)
    // {
    //     // 队列创建失败，无法继续
    //     while(1);
    // }

    // 初始化日志级别为INFO
    g_current_log_level = LOG_LEVEL_DEBUG;
}

// 设置日志级别
void logging_set_level(log_level_t level)
{
    // if (xSemaphoreTake(g_log_mutex, portMAX_DELAY) == pdTRUE)
    // {
    g_current_log_level = level;
    //     xSemaphoreGive(g_log_mutex);
    // }
}

// 获取当前日志级别
log_level_t logging_get_level(void)
{
    log_level_t level;

    // if (xSemaphoreTake(g_log_mutex, portMAX_DELAY) == pdTRUE)
    // {
    level = g_current_log_level;
    // xSemaphoreGive(g_log_mutex);
    // }
    // else
    // {
    level = LOG_LEVEL_ERROR; // 默认错误级别
    // }

    return level;
}

// 主要的日志打印函数
void vLoggingPrint(log_level_t level, const char *format, ...)
{
    // 检查日志级别是否允许输出
    if (level > g_current_log_level)
    {
        return;
    }

    // 创建日志消息
    log_message_t log_msg;
    log_msg.level = level;

     log_msg.timestamp = SysTick_GetMsCounter();

    // 格式化消息
    va_list args;
    va_start(args, format);
    vsnprintf(log_msg.message, sizeof(log_msg.message), format, args);
    va_end(args);

    // 确保字符串以null结尾
    log_msg.message[sizeof(log_msg.message) - 1] = '\0';

    // 格式化时间戳和日志级别
    const char *level_str;
    switch (log_msg.level)
    {
    case LOG_LEVEL_ERROR:
        level_str = "ERROR";
        break;
    case LOG_LEVEL_WARN:
        level_str = "WARN";
        break;
    case LOG_LEVEL_INFO:
        level_str = "INFO";
        break;
    case LOG_LEVEL_DEBUG:
        level_str = "DEBUG";
        break;
    case LOG_LEVEL_TRACE:
        level_str = "TRACE";
        break;
    default:
        level_str = "UNKNOWN";
        break;
    }

    char formatted_message[LOG_MESSAGE_MAX_LENGTH + 50];
    // 创建带时间戳和级别的完整消息
    snprintf(formatted_message, sizeof(formatted_message),
             "[%8u] [%s] %s\n",
             (unsigned int)log_msg.timestamp, level_str, log_msg.message);
    // snprintf(formatted_message, sizeof(formatted_message),
    //          "[%s] %s\n",
    //          level_str, log_msg.message);
    // 使用互斥锁保护UART访问
    // if (xSemaphoreTake(g_log_mutex, portMAX_DELAY) == pdTRUE)
    // {
    // 发送到UART_Debug
    // UART_SendStringAsync(&UART_Debug, (uint8_t *)formatted_message);
    Print_WriteSharedData(formatted_message);
    // xSemaphoreGive(g_log_mutex);
    // }

    // 发送消息到日志队列（非阻塞方式）
    // if (g_log_queue != NULL)
    // {
    //     BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    //     // 尝试发送消息到队列
    //     if (xQueueSend(g_log_queue, &log_msg, portMAX_DELAY) != pdTRUE)
    //     {
    //         // 队列已满，无法记录日志
    //         // 可以选择丢弃消息或采取其他措施
    //     }

    //     // 如果需要，执行上下文切换
    //     // portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    // }
}

// 日志任务函数
// void logging_task(void *pvParameters)
// {
//     FSP_PARAMETER_NOT_USED(pvParameters);

//     log_message_t log_msg;
//     char formatted_message[LOG_MESSAGE_MAX_LENGTH + 50];

//     // 初始化UART_Debug
//     // UART_Init(&UART_Debug);

//     // 发送启动消息
//     UART_SendString(&UART_Debug, (uint8_t*)"\r\n=== FreeRTOS Logging System Started ===\r\n");

//     while (1)
//     {
//         // 等待日志消息
//         if (xQueueReceive(g_log_queue, &log_msg, portMAX_DELAY) == pdTRUE)
//         {
//             // 格式化时间戳和日志级别
//             const char* level_str;
//             switch (log_msg.level)
//             {
//                 case LOG_LEVEL_ERROR: level_str = "ERROR"; break;
//                 case LOG_LEVEL_WARN:  level_str = "WARN";  break;
//                 case LOG_LEVEL_INFO:  level_str = "INFO";  break;
//                 case LOG_LEVEL_DEBUG: level_str = "DEBUG"; break;
//                 case LOG_LEVEL_TRACE: level_str = "TRACE"; break;
//                 default:              level_str = "UNKNOWN"; break;
//             }

//             // 创建带时间戳和级别的完整消息
//             snprintf(formatted_message, sizeof(formatted_message),
//                      "[%8u] [%s] %s\r\n",
//                      (unsigned int)log_msg.timestamp, level_str, log_msg.message);

//             // 使用互斥锁保护UART访问
//             if (xSemaphoreTake(g_log_mutex, portMAX_DELAY) == pdTRUE)
//             {
//                 // 发送到UART_Debug
//                 UART_SendString(&UART_Debug, (uint8_t*)formatted_message);
//                 xSemaphoreGive(g_log_mutex);
//             }
//         }
//     }
// }

/**
 * @brief   简单打印函数
 * @param   format 格式化字符串
 * @param   ...    可变参数
 */
void Print(const char *format, ...)
{
    char message[LOG_MESSAGE_MAX_LENGTH];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);

    // UART_SendString(&UART_Debug, (uint8_t *)message);
    Print_WriteSharedData(message);
}
