#ifndef __SYS_TICK_H__
#define __SYS_TICK_H__

#include <stdint.h>
#include <stdbool.h>
#include "uart.h"
#include "../Software/logging.h"

/* SysTick配置宏定义 */
#define SYSTICK_RELOAD_VALUE    (SystemCoreClock/1000)  /* 1ms中断 */
// #define SYSTICK_PRIORITY        7                           /* 最低优先级 */

/* SysTick状态结构体 */
typedef struct {
    volatile uint32_t ms_counter;     /* 毫秒计数器 */
    volatile bool     overflow_flag;   /* 溢出标志 */
} systick_status_t;

/* 系统时间结构体 */
typedef struct {
    uint16_t year;          /* 年 (如 2026) */
    uint8_t  month;         /* 月 1-12 */
    uint8_t  day;           /* 日 1-31 */
    uint8_t  hour;          /* 时 0-23 */
    uint8_t  minute;        /* 分 0-59 */
    uint8_t  second;        /* 秒 0-59 */
    uint32_t last_sync_ms;  /* 上次同步时刻的 ms_counter */
    bool     time_valid;    /* 时间是否已成功同步 */
} systime_t;

/* 全局变量 */
extern systick_status_t g_systick_status;

/* 函数声明 */
void SysTick_Init(void);
void SysTick_Handler(void);
uint32_t SysTick_GetMsCounter(void);
void SysTick_DelayMs(uint32_t ms);
bool SysTick_CheckOverflow(void);
void SysTick_ClearOverflow(void);

/* 系统时间相关函数 */
int  SysTick_SyncTimeFromESP8266(void);   /* 通过UART_ESP8266发送"time:"同步时间 */
int  SysTick_GetCurrentTime(systime_t *time); /* 获取当前时间(基于上次同步+SysTick计时推算) */
int  SysTick_FormatTime(char *buf, uint16_t size); /* 格式化为 "YYYY-MM-DD HH:MM:SS" */

// 第一次同步时间时, 等待ESP8266响应时间
void TimeSync_FirstGet(void);

#endif /* __SYS_TICK_H__ */