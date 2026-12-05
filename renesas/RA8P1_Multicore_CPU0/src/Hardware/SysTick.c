#include "SysTick.h"
#include "hal_data.h"
#include "bsp_api.h"

/* SysTick状态变量 */
systick_status_t g_systick_status = {0};

/*******************************************************************************************************************
 * @brief  SysTick初始化函数
 * @note   配置SysTick定时器产生1ms中断
 * @param  无
 * @retval 无
 ******************************************************************************************************************/
void SysTick_Init(void)
{
  /* 清零状态变量 */
  g_systick_status.ms_counter = 0;
  g_systick_status.overflow_flag = false;

  // /* 配置SysTick定时器 */
  // /* 设置重装载值，产生1ms中断 */
  // SysTick->LOAD = SYSTICK_RELOAD_VALUE;

  // /* 清零当前值寄存器 */
  // SysTick->VAL = 0;

  // /* 配置SysTick控制寄存器
  //  * Bit0: ENABLE = 1, 使能SysTick定时器
  //  * Bit1: TICKINT = 1, 使能SysTick中断
  //  * Bit2: CLKSOURCE = 1, 使用处理器时钟
  //  */
  // SysTick->CTRL = (SysTick_CTRL_ENABLE_Msk |
  //                  SysTick_CTRL_TICKINT_Msk |
  //                  SysTick_CTRL_CLKSOURCE_Msk);

  // /* 配置SysTick中断优先级为最低 */
  // NVIC_SetPriority(SysTick_IRQn, SYSTICK_PRIORITY);

  // /* 使能SysTick中断 */
  // NVIC_EnableIRQ(SysTick_IRQn);

  SysTick_Config(SYSTICK_RELOAD_VALUE);

  /* 覆盖 SysTick_Config() 内部设置的最低优先级, 设为最高优先级 */
  NVIC_SetPriority(SysTick_IRQn, SYSTICK_PRIORITY);
}

/*******************************************************************************************************************
 * @brief  SysTick中断处理函数
 * @note   每1ms调用一次，更新系统时间计数器
 * @param  无
 * @retval 无
 ******************************************************************************************************************/
void SysTick_Handler(void)
{
  /* 检查是否是SysTick中断 */
  if (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk)
  {
    /* 更新毫秒计数器 */
    g_systick_status.ms_counter++;

    /* 检查计数器溢出 */
    if (g_systick_status.ms_counter == 0)
    {
      g_systick_status.overflow_flag = true;
    }
  }

  // UART_ProcessRxBuffer_OverTime(&UART_Debug);
  // UART_ProcessRxBuffer_OverTime(&UART_ESP8266);
}

/*******************************************************************************************************************
 * @brief  获取毫秒计数器值
 * @note   返回系统启动后的毫秒数
 * @param  无
 * @retval 毫秒计数器值
 ******************************************************************************************************************/
uint32_t SysTick_GetMsCounter(void)
{
  return g_systick_status.ms_counter;
}

/*******************************************************************************************************************
 * @brief  毫秒延时函数
 * @note   阻塞式延时，基于SysTick计数器
 * @param  ms: 要延时的毫秒数
 * @retval 无
 ******************************************************************************************************************/
void SysTick_DelayMs(uint32_t ms)
{
  uint32_t start_time = g_systick_status.ms_counter;
  uint32_t elapsed_time = 0;

  /* 等待指定的毫秒数 */
  while (elapsed_time < ms)
  {
    elapsed_time = g_systick_status.ms_counter - start_time;
  }
}

/*******************************************************************************************************************
 * @brief  检查计数器是否溢出
 * @note   检查毫秒计数器是否发生溢出
 * @param  无
 * @retval true: 发生溢出, false: 未溢出
 ******************************************************************************************************************/
bool SysTick_CheckOverflow(void)
{
  return g_systick_status.overflow_flag;
}

/*******************************************************************************************************************
 * @brief  清除溢出标志
 * @note   清除毫秒计数器的溢出标志
 * @param  无
 * @retval 无
 ******************************************************************************************************************/
void SysTick_ClearOverflow(void)
{
  g_systick_status.overflow_flag = false;
}