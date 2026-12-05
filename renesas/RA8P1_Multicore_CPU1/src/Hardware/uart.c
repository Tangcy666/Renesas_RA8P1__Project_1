/**
 * @file uart.c
 * @brief UART驱动实现 - 支持环形缓冲区和异步通信
 */

#include "uart.h"
#include <string.h>

UART_Instance_t UART_Debug = {
    .uart_id = 9,
    .p_ctrl = &g_uart9_ctrl,
    .p_cfg = &g_uart9_cfg,
    .p_transfer = &g_transfer_uart9_tx,
    .uart_rx_buffer_memory = {0},
    .uart_tx_buffer_memory = {0},
    .uart_rx_ring_buffer = {0},
    .uart_tx_ring_buffer = {0},
    .uart_tx_in_progress = 0,
    .uart_rx_in_progress = 0,
    .uart_OverTime_Cnt = 0,
    .uart_rx_has_newpack = 0};


UART_Instance_t UART_ESP8266 = {
    .uart_id = 5,
    .p_ctrl = &g_uart5_ctrl,
    .p_cfg = &g_uart5_cfg,
    .p_transfer = &g_transfer_uart5_tx,
    .uart_rx_buffer_memory = {0},
    .uart_tx_buffer_memory = {0},
    .uart_rx_ring_buffer = {0},
    .uart_tx_ring_buffer = {0},
    .uart_tx_in_progress = 0,
    .uart_rx_in_progress = 0,
    .uart_OverTime_Cnt = 0,
    .uart_rx_has_newpack = 0};

UART_Instance_t UART_ML307C = {
    .uart_id = 2,
    .p_ctrl = &g_uart2_ctrl,
    .p_cfg = &g_uart2_cfg,
    .p_transfer = &g_transfer_uart2_tx,
    .uart_rx_buffer_memory = {0},
    .uart_tx_buffer_memory = {0},
    .uart_rx_ring_buffer = {0},
    .uart_tx_ring_buffer = {0},
    .uart_tx_in_progress = 0,
    .uart_rx_in_progress = 0,
    .uart_OverTime_Cnt = 0,
    .uart_rx_has_newpack = 0};

UART_Instance_t UART_HMI = {
    .uart_id = 4,
    .p_ctrl = &g_uart4_ctrl,
    .p_cfg = &g_uart4_cfg,
    .p_transfer = &g_transfer_uart4_tx,
    .uart_rx_buffer_memory = {0},
    .uart_tx_buffer_memory = {0},
    .uart_rx_ring_buffer = {0},
    .uart_tx_ring_buffer = {0},
    .uart_tx_in_progress = 0,
    .uart_rx_in_progress = 0,
    .uart_OverTime_Cnt = 0,
    .uart_rx_has_newpack = 0};

UART_Instance_t UART_TTS = {
    .uart_id = 6,
    .p_ctrl = &g_uart6_ctrl,
    .p_cfg = &g_uart6_cfg,
    .p_transfer = &g_transfer_uart6_tx,
    .uart_rx_buffer_memory = {0},
    .uart_tx_buffer_memory = {0},
    .uart_rx_ring_buffer = {0},
    .uart_tx_ring_buffer = {0},
    .uart_tx_in_progress = 0,
    .uart_rx_in_progress = 0,
    .uart_OverTime_Cnt = 0,
    .uart_rx_has_newpack = 0};







/**
 * @brief 初始化UART实例
 * @param p_uart_instance UART实例指针
 * @note 初始化UART外设、环形缓冲区，并启用DTC传输
 */
void UART_Init(UART_Instance_t *p_uart_instance)
{
  fsp_err_t err = R_SCI_B_UART_Open(p_uart_instance->p_ctrl, p_uart_instance->p_cfg);
  if (FSP_SUCCESS != err)
  {
    while (1)
      ;
  }

  Ring_Buffer_Init(&(p_uart_instance->uart_rx_ring_buffer), p_uart_instance->uart_rx_buffer_memory, UART_RX_BUFFER_SIZE);
  Ring_Buffer_Init(&(p_uart_instance->uart_tx_ring_buffer), p_uart_instance->uart_tx_buffer_memory, UART_TX_BUFFER_SIZE);

  p_uart_instance->uart_tx_in_progress = 0;
  R_DTC_Enable(p_uart_instance->p_transfer->p_ctrl);
}

/**
 * @brief 同步发送字符串（阻塞）
 * @param p_uart_instance UART实例指针
 * @param str 要发送的字符串
 */
void UART_SendString(UART_Instance_t *p_uart_instance, uint8_t *str)
{
  p_uart_instance->uart_tx_in_progress = 1;
  if (str == NULL)
    return;

  uint16_t len = (uint16_t)strlen((char *)str);
  if (len > 0)
  {
    R_SCI_B_UART_Write(p_uart_instance->p_ctrl, (uint8_t *)str, len);
  }

  /* 等待发送完成, 超时保护 (2000 * 1ms = 2s) */
  uint16_t timeout = 2000;
  while (p_uart_instance->uart_tx_in_progress && timeout > 0)
  {
    R_BSP_SoftwareDelay(1, BSP_DELAY_UNITS_MILLISECONDS);
    timeout--;
  }
  if (timeout == 0)
  {
    p_uart_instance->uart_tx_in_progress = 0;
  }
}

/**
 * @brief 同步发送数据（阻塞）
 * @param p_uart_instance UART实例指针
 * @param data 数据指针
 * @param length 数据长度
 */
void UART_SendData(UART_Instance_t *p_uart_instance, uint8_t *data, uint16_t length)
{
  if (data == NULL || length == 0)
    return;

  p_uart_instance->uart_tx_in_progress = true;
  R_SCI_B_UART_Write(p_uart_instance->p_ctrl, (uint8_t *)data, length);

  /* 等待发送完成, 超时保护 (2000 * 0.1ms = 200ms) */
  uint16_t timeout = 2000;
  while (p_uart_instance->uart_tx_in_progress && timeout > 0)
  {
    R_BSP_SoftwareDelay(1, 100);
    timeout--;
  }
  if (timeout == 0)
  {
    p_uart_instance->uart_tx_in_progress = false;
  }
}

/**
 * @brief 检查接收缓冲区是否有数据
 * @param p_uart_instance UART实例指针
 * @return 1-有数据，0-无数据
 */
uint8_t UART_IsDataReceived(UART_Instance_t *p_uart_instance)
{
  return !Ring_Buffer_Is_Empty(&(p_uart_instance->uart_rx_ring_buffer));
}

/**
 * @brief 异步发送字符串（非阻塞）
 * @param p_uart_instance UART实例指针
 * @param str 要发送的字符串
 * @return 成功写入缓冲区的字节数
 */
uint16_t UART_SendStringAsync(UART_Instance_t *p_uart_instance, uint8_t *str)
{
  if (str == NULL)
    return 0;

  uint16_t len = (uint16_t)strlen((char *)str);
  return UART_SendDataAsync(p_uart_instance, (uint8_t *)str, len);
}

/**
 * @brief 异步发送数据（非阻塞）
 * @param p_uart_instance UART实例指针
 * @param data 数据指针
 * @param length 数据长度
 * @return 成功写入缓冲区的字节数
 * @note 数据写入环形缓冲区后立即返回，由中断自动发送
 */
uint16_t UART_SendDataAsync(UART_Instance_t *p_uart_instance, uint8_t *data, uint16_t length)
{
  if (data == NULL || length == 0)
    return 0;

  uint16_t written = Ring_Buffer_Put_Multiple(&(p_uart_instance->uart_tx_ring_buffer), data, length);

  // SCB_CleanDCache_by_Addr(p_uart_instance->uart_tx_buffer_memory, length);
  if (!p_uart_instance->uart_tx_in_progress && written > 0)
  {
    UART_ProcessTxBuffer(p_uart_instance);
  }

  return (written == length);
}

/**
 * @brief 检查是否有新数据帧到达
 * @param p_uart_instance UART实例指针
 * @return 1-有新数据帧，0-无新数据帧
 */
uint8_t UART_IsNewPackage(UART_Instance_t *p_uart_instance)
{
  uint8_t ret = p_uart_instance->uart_rx_has_newpack;
  p_uart_instance->uart_rx_has_newpack = 0;
  return ret;
}

/**
 * @brief 获取接收缓冲区中的数据数量
 * @param p_uart_instance UART实例指针
 * @return 可读取的数据字节数
 */
uint16_t UART_GetAvailableData(UART_Instance_t *p_uart_instance)
{
  return Ring_Buffer_Count(&(p_uart_instance->uart_rx_ring_buffer));
}

/**
 * @brief 从接收缓冲区读取数据
 * @param p_uart_instance UART实例指针
 * @param buffer 接收缓冲区
 * @param max_length 最大读取长度
 * @return 实际读取的字节数
 */
uint16_t UART_ReadData(UART_Instance_t *p_uart_instance, uint8_t *buffer, uint16_t max_length)
{
  if (buffer == NULL || max_length == 0)
    return 0;

  return Ring_Buffer_Get_Multiple(&(p_uart_instance->uart_rx_ring_buffer), buffer, max_length);
}

/**
 * @brief 带超时的数据读取
 * @param p_uart_instance UART实例指针
 * @param buffer 接收缓冲区
 * @param read_max_length 最大读取长度
 * @return 实际读取的字节数
 * @note 等待数据直到超时，适用于不定长数据接收
 */
uint16_t UART_ReadData_By_Timeout(UART_Instance_t *p_uart_instance, uint8_t *buffer, uint16_t read_max_length)
{
  uint16_t len = 0;
  int16_t count = 0;
  uint16_t buffer_index = 0;

  while (1)
  {
    len = UART_GetAvailableData(p_uart_instance);
    if (len + buffer_index >= read_max_length)
    {
      break;
    }

    if (len > 0)
    {
      UART_ReadData(p_uart_instance, buffer + buffer_index, len);
      buffer_index += len;
      count = 5;
    }
    else
    {
      count--;
      if (count <= 0)
      {
        break;
      }
    }
    R_BSP_SoftwareDelay(1, BSP_DELAY_UNITS_MILLISECONDS);
  }

  return buffer_index;
}

/**
 * @brief 查看数据但不移除
 * @param p_uart_instance UART实例指针
 * @param data 数据存储指针
 * @param offset 偏移量
 * @return 1-成功，0-失败
 */
uint8_t UART_PeekData(UART_Instance_t *p_uart_instance, uint8_t *data, uint16_t offset)
{
  if (data == NULL)
    return 0;

  return Ring_Buffer_Peek(&(p_uart_instance->uart_rx_ring_buffer), data, offset);
}

/**
 * @brief 处理发送缓冲区
 * @param p_uart_instance UART实例指针
 * @note 从环形缓冲区取数据并发送，由TX完成中断调用
 */
void UART_ProcessTxBuffer(UART_Instance_t *p_uart_instance)
{
  if (p_uart_instance->uart_tx_in_progress)
    return;

  uint8_t tx_buffer[1];
  uint16_t data_to_send = Ring_Buffer_Get_Multiple(&(p_uart_instance->uart_tx_ring_buffer), tx_buffer, sizeof(tx_buffer));

  if (data_to_send > 0)
  {
    p_uart_instance->uart_tx_in_progress = 1;
    R_SCI_B_UART_Write(p_uart_instance->p_ctrl, tx_buffer, data_to_send);
  }
}

/**
 * @brief 处理接收缓冲区
 * @param p_uart_instance UART实例指针
 * @note 预留接口，用于协议解析或命令处理
 */
void UART_ProcessRxBuffer(UART_Instance_t *p_uart_instance)
{
  (void)p_uart_instance;
}

/**
 * @brief 写入发送缓冲区
 * @param p_uart_instance UART实例指针
 * @param buffer 数据缓冲区（字符串）
 * @return 写入的字节数
 */
uint16_t UART_Write_Buffer(UART_Instance_t *p_uart_instance, uint8_t *buffer)
{
  return Ring_Buffer_Put_Multiple(&(p_uart_instance->uart_tx_ring_buffer), buffer, (uint16_t)strlen((char *)buffer));
}

/**
 * @brief UART9中断回调函数
 * @param p_args UART回调参数
 * @note 处理接收字符和发送完成事件
 */
void uart9_callback(uart_callback_args_t *p_args)
{
  if (p_args->event == UART_EVENT_RX_CHAR)
  {
    // UART_Debug.uart_rx_in_progress = 1;
    Ring_Buffer_Put(&(UART_Debug.uart_rx_ring_buffer), (uint8_t)p_args->data);
  }
  else if (p_args->event == UART_EVENT_TX_COMPLETE)
  {
    UART_Debug.uart_tx_in_progress = 0;
    if (!Ring_Buffer_Is_Empty(&(UART_Debug.uart_tx_ring_buffer)))
    {
      UART_ProcessTxBuffer(&UART_Debug);
    }
  }
}


void uart5_callback(uart_callback_args_t *p_args)
{
  if (p_args->event == UART_EVENT_RX_CHAR)
  {
    // UART_ESP8266.uart_rx_in_progress = 1;
    Ring_Buffer_Put(&(UART_ESP8266.uart_rx_ring_buffer), (uint8_t)p_args->data);
  }
  else if (p_args->event == UART_EVENT_TX_COMPLETE)
  {
    UART_ESP8266.uart_tx_in_progress = 0;
    if (!Ring_Buffer_Is_Empty(&(UART_ESP8266.uart_tx_ring_buffer)))
    {
      UART_ProcessTxBuffer(&UART_ESP8266);
    }
  }
}

void uart2_callback(uart_callback_args_t *p_args)
{
  if (p_args->event == UART_EVENT_RX_CHAR)
  {
    // UART_ML307C.uart_rx_in_progress = 1;
    Ring_Buffer_Put(&(UART_ML307C.uart_rx_ring_buffer), (uint8_t)p_args->data);
  }
  else if (p_args->event == UART_EVENT_TX_COMPLETE)
  {
    UART_ML307C.uart_tx_in_progress = 0;
    if (!Ring_Buffer_Is_Empty(&(UART_ML307C.uart_tx_ring_buffer)))
    {
      UART_ProcessTxBuffer(&UART_ML307C);
    }
  }
}

void uart4_callback(uart_callback_args_t *p_args)
{
  if (p_args->event == UART_EVENT_RX_CHAR)
  {
    // UART_HMI.uart_rx_in_progress = 1;
    Ring_Buffer_Put(&(UART_HMI.uart_rx_ring_buffer), (uint8_t)p_args->data);
  }
  else if (p_args->event == UART_EVENT_TX_COMPLETE)
  {
    UART_HMI.uart_tx_in_progress = 0;
    if (!Ring_Buffer_Is_Empty(&(UART_HMI.uart_tx_ring_buffer)))
    {
      UART_ProcessTxBuffer(&UART_HMI);
    }
  }
}

void uart6_callback(uart_callback_args_t *p_args)
{
  if (p_args->event == UART_EVENT_RX_CHAR)
  {
    // UART_TTS.uart_rx_in_progress = 1;
    Ring_Buffer_Put(&(UART_TTS.uart_rx_ring_buffer), (uint8_t)p_args->data);
  }
  else if (p_args->event == UART_EVENT_TX_COMPLETE)
  {
    UART_TTS.uart_tx_in_progress = 0;
    if (!Ring_Buffer_Is_Empty(&(UART_TTS.uart_tx_ring_buffer)))
    {
      UART_ProcessTxBuffer(&UART_TTS);
    }
  }
}



