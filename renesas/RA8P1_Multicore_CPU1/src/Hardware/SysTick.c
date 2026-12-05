#include "SysTick.h"
#include "hal_data.h"
#include "bsp_api.h"
#include <string.h>
#include <stdio.h>
#include "HMI.h"

/* SysTick状态变量 */
systick_status_t g_systick_status = {0};

/* 系统时间变量(仅在主线程访问,无需volatile) */
static systime_t g_systime = {0};

/* 每月天数表(非闰年) */
static const uint8_t s_days_in_month[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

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

/*******************************************************************************************************************
 * @brief  判断是否为闰年
 ******************************************************************************************************************/
static int is_leap_year(uint16_t year)
{
  return ((year % 4 == 0) && (year % 100 != 0)) || (year % 400 == 0);
}

/*******************************************************************************************************************
 * @brief  获取指定月份的天数
 ******************************************************************************************************************/
static uint8_t get_days_in_month(uint16_t year, uint8_t month)
{
  if (month == 2 && is_leap_year(year))
  {
    return 29;
  }
  if (month < 1 || month > 12)
  {
    return 30;
  }
  return s_days_in_month[month - 1];
}

/*******************************************************************************************************************
 * @brief  对当前时间累加指定秒数(处理进位)
 ******************************************************************************************************************/
static void add_seconds(uint32_t secs)
{
  uint32_t total_secs;

  /* 累加到秒 */
  total_secs = (uint32_t)g_systime.second + secs;
  g_systime.second = (uint8_t)(total_secs % 60);
  total_secs /= 60;

  /* 累加到分 */
  total_secs += g_systime.minute;
  g_systime.minute = (uint8_t)(total_secs % 60);
  total_secs /= 60;

  /* 累加到时 */
  total_secs += g_systime.hour;
  g_systime.hour = (uint8_t)(total_secs % 24);
  total_secs /= 24;

  /* 累加到天 */
  total_secs += g_systime.day - 1; /* 转为0-based */
  while (1)
  {
    uint16_t days_in_month = get_days_in_month(g_systime.year, g_systime.month);
    if (total_secs < days_in_month)
    {
      break;
    }
    total_secs -= days_in_month;
    g_systime.month++;
    if (g_systime.month > 12)
    {
      g_systime.month = 1;
      g_systime.year++;
    }
  }
  g_systime.day = (uint8_t)(total_secs + 1); /* 转回1-based */
}

/*******************************************************************************************************************
 * @brief  通过UART_ESP8266同步时间
 *         发送 "time:", 返回 "time:YYYYMMDD HH:MM:SS" 格式响应
 *         例如: "time:20260807 17:08:36"
 * @retval 0: 同步成功, -1: 失败
 ******************************************************************************************************************/
int SysTick_SyncTimeFromESP8266(void)
{
  uint8_t rx_buf[64];
  uint16_t rx_len;
  char *p;
  uint32_t year, month, day, hour, minute, second;

  /* 清空接收缓冲区中的残留数据 */
  while (UART_GetAvailableData(&UART_ESP8266) > 0)
  {
    UART_ReadData(&UART_ESP8266, rx_buf, sizeof(rx_buf));
  }

  /* 发送"time:"请求 */
  UART_SendString(&UART_ESP8266, (uint8_t *)"time:");

  /* 等待响应(超时约 500ms) */
  {
    uint32_t start = g_systick_status.ms_counter;
    while ((g_systick_status.ms_counter - start) < 500)
    {
      if (UART_GetAvailableData(&UART_ESP8266) > 0)
      {
        break;
      }
    }
  }

  memset(rx_buf, 0, sizeof(rx_buf));
  rx_len = UART_ReadData_By_Timeout(&UART_ESP8266, rx_buf, sizeof(rx_buf) - 1);
  if (rx_len == 0)
  {
    return -1;
  }
  rx_buf[rx_len] = 0;

  /* 查找 "time:" 前缀 */
  p = strstr((char *)rx_buf, "time:");
  if (p == NULL)
  {
    LOG_ERROR("SysTick_SyncTimeFromESP8266:response: %s", rx_buf);
    return -1;
  }
  p += 5; /* 跳过 "time:" */

  /* 解析 "YYYYMMDD HH:MM:SS" */
  if (sscanf(p, "%4u%2u%2u %2u:%2u:%2u",
             &year, &month, &day, &hour, &minute, &second) != 6)
  {
    return -1;
  }

  /* 合法性检查 */
  if (year < 2000 || year > 2099 || month < 1 || month > 12 ||
      day < 1 || day > 31 || hour > 23 || minute > 59 || second > 59)
  {
    return -1;
  }

  g_systime.year = (uint16_t)year;
  g_systime.month = (uint8_t)month;
  g_systime.day = (uint8_t)day;
  g_systime.hour = (uint8_t)hour;
  g_systime.minute = (uint8_t)minute;
  g_systime.second = (uint8_t)second;
  g_systime.last_sync_ms = g_systick_status.ms_counter;
  g_systime.time_valid = true;

  return 0;
}

/*******************************************************************************************************************
 * @brief  获取当前时间(基于上次同步时刻 + SysTick计时推算)
 * @param  time: 输出时间结构体指针
 * @retval 0: 成功, -1: 时间未同步
 ******************************************************************************************************************/
int SysTick_GetCurrentTime(systime_t *time)
{
  uint32_t elapsed_ms;
  uint32_t elapsed_secs;

  if (time == NULL || !g_systime.time_valid)
  {
    return -1;
  }

  /* 计算自上次同步以来的秒数 */
  elapsed_ms = g_systick_status.ms_counter - g_systime.last_sync_ms;
  elapsed_secs = elapsed_ms / 1000;

  if (elapsed_secs > 0)
  {
    /* 先在 g_systime 上累加, 再前推基准, 避免重复计算 */
    add_seconds(elapsed_secs);
    g_systime.last_sync_ms += elapsed_secs * 1000;
  }

  /* 输出当前时间(基准时间字段 last_sync_ms/time_valid 对调用者无用, 但一并拷出) */
  *time = g_systime;
  time->last_sync_ms = 0;
  time->time_valid = true;

  return 0;
}

/*******************************************************************************************************************
 * @brief  格式化当前时间为字符串
 * @param  buf:  输出缓冲区
 * @param  size: 缓冲区大小
 * @retval 0: 成功, -1: 失败
 * @note   输出格式: "YYYYMMDD HH:MM:SS" (如 "20260807 17:08:36")
 ******************************************************************************************************************/
int SysTick_FormatTime(char *buf, uint16_t size)
{
  systime_t t;

  if (buf == NULL || size < 18)
  {
    return -1;
  }

  if (SysTick_GetCurrentTime(&t) != 0)
  {
    return -1;
  }

  snprintf(buf, size, "%04u%02u%02u %02u:%02u:%02u",
           t.year, t.month, t.day, t.hour, t.minute, t.second);
  return 0;
}

// 第一次同步时间时, 等待ESP8266响应时间
void TimeSync_FirstGet(void)
{
  while (1)
  {
    static int8_t count = 50;
    count--;
    if (count <= 0)
    {
      break;
    }
    /* 初始化后同步一次 */
    if (SysTick_SyncTimeFromESP8266() == 0)
    {
      LOG_INFO("Time synced");
      HMI_SendString(&HMI_System_Status, "时钟同步成功 ");
      R_BSP_SoftwareDelay(1000, BSP_DELAY_UNITS_MILLISECONDS);
      break;
    }
    else
    {
      LOG_INFO("Time sync failed");
    }
    R_BSP_SoftwareDelay(1000, BSP_DELAY_UNITS_MILLISECONDS);
  }
}