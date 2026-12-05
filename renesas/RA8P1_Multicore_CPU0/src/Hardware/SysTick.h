#ifndef __SYS_TICK_H__
#define __SYS_TICK_H__

#include <stdint.h>
#include <stdbool.h>


/* SysTick配置宏定义 */
#define SYSTICK_RELOAD_VALUE    (SystemCoreClock/1000)  /* 1ms中断 */
#define SYSTICK_PRIORITY        0                       /* 最高优先级 */

/* SysTick状态结构体 */
typedef struct {
    volatile uint32_t ms_counter;     /* 毫秒计数器 */
    volatile bool     overflow_flag;   /* 溢出标志 */
} systick_status_t;

/* 全局变量 */
extern systick_status_t g_systick_status;

/* 函数声明 */
void SysTick_Init(void);
void SysTick_Handler(void);
uint32_t SysTick_GetMsCounter(void);
void SysTick_DelayMs(uint32_t ms);
bool SysTick_CheckOverflow(void);
void SysTick_ClearOverflow(void);

#endif /* __SYS_TICK_H__ */
