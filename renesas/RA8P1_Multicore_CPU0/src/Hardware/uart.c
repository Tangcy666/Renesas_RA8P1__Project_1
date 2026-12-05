/**
 * @file uart.c
 * @brief UART驱动实现 - 支持环形缓冲区、阻塞收发和YMODEM-1K协议
 */

#include "uart.h"
#include "SysTick.h"
#include "W25Q256.h"
#include "../Software/logging.h"
#include <string.h>
#include <stdlib.h>

/* ============================================================
 *  UART实例定义
 * ============================================================ */

UART_Instance_t UART_Download = {
    .uart_id = 1,
    .p_ctrl = &g_uart1_ctrl,
    .p_cfg = &g_uart1_cfg,
    .p_transfer = &g_transfer_uart1_tx,
    .uart_rx_buffer_memory = {0},
    .uart_tx_buffer_memory = {0},
    .uart_rx_ring_buffer = {0},
    .uart_tx_ring_buffer = {0},
    .uart_tx_in_progress = 0,
    .uart_rx_in_progress = 0,
    .uart_OverTime_Cnt = 0,
    .uart_rx_has_newpack = 0};

/* ============================================================
 *  UART基础功能
 * ============================================================ */

/**
 * @brief 初始化UART实例
 * @param p_uart_instance UART实例指针
 */
void UART_Init(UART_Instance_t *p_uart_instance)
{
  fsp_err_t err = R_SCI_B_UART_Open(p_uart_instance->p_ctrl, p_uart_instance->p_cfg);
  if (FSP_SUCCESS != err)
  {
    while (1)
      ;
  }

  Ring_Buffer_Init(&p_uart_instance->uart_rx_ring_buffer,
                   p_uart_instance->uart_rx_buffer_memory, UART_RX_BUFFER_SIZE);
  Ring_Buffer_Init(&p_uart_instance->uart_tx_ring_buffer,
                   p_uart_instance->uart_tx_buffer_memory, UART_TX_BUFFER_SIZE);

  p_uart_instance->uart_tx_in_progress = 0;
  R_DTC_Enable(p_uart_instance->p_transfer->p_ctrl);
}

/**
 * @brief 同步发送字符串 (阻塞)
 * @param p_uart_instance UART实例指针
 * @param str 要发送的字符串
 */
void UART_SendString(UART_Instance_t *p_uart_instance, uint8_t *str)
{
  if (str == NULL)
    return;
  UART_SendData(p_uart_instance, str, (uint16_t)strlen((char *)str));
}

/**
 * @brief 同步发送数据 (阻塞)
 * @param p_uart_instance UART实例指针
 * @param data 数据指针
 * @param length 数据长度
 */
void UART_SendData(UART_Instance_t *p_uart_instance, uint8_t *data, uint16_t length)
{
  if (data == NULL || length == 0)
    return;

  p_uart_instance->uart_tx_in_progress = 1;
  R_SCI_B_UART_Write(p_uart_instance->p_ctrl, data, length);

  uint32_t start = SysTick_GetMsCounter();
  while (p_uart_instance->uart_tx_in_progress)
  {
    if (SysTick_GetMsCounter() - start > 5000)
    {
      p_uart_instance->uart_tx_in_progress = 0;
      break;
    }
  }
}

/* ============================================================
 *  UART1中断回调
 * ============================================================ */

/**
 * @brief UART1中断回调函数
 * @param p_args UART回调参数
 * @note 接收字符存入环形缓冲区, 发送完成时清除标志
 */
void g_uart1_callback(uart_callback_args_t *p_args)
{
  if (p_args->event == UART_EVENT_RX_CHAR)
  {
    Ring_Buffer_Put(&UART_Download.uart_rx_ring_buffer, (uint8_t)p_args->data);
  }
  else if (p_args->event == UART_EVENT_TX_COMPLETE)
  {
    UART_Download.uart_tx_in_progress = 0;
  }
}

/* ============================================================
 *  YMODEM-1K 协议实现
 * ============================================================ */

#define YMODEM_SOH    0x01  /* 128字节块头 */
#define YMODEM_STX    0x02  /* 1024字节块头 (1K) */
#define YMODEM_EOT    0x04  /* 传输结束 */
#define YMODEM_ACK    0x06  /* 确认 */
#define YMODEM_NAK    0x15  /* 否认 */
#define YMODEM_CAN    0x18  /* 取消 */
#define YMODEM_C      0x43  /* 'C' - CRC模式请求 */

#define YMODEM_BLOCK_128_SIZE   128     /* 128字节块数据大小 */
#define YMODEM_BLOCK_1K_SIZE    1024    /* 1024字节块数据大小 */
#define YMODEM_MAX_RETRIES      10      /* 最大重试次数 */
#define YMODEM_BYTE_TIMEOUT_MS  1000    /* 单字节接收超时 1秒 */
#define YMODEM_BLOCK_TIMEOUT_MS 10000   /* 块头等待超时 10秒 */

/**
 * @brief CRC16-CCITT校验 (多项式 0x1021, 初始值 0x0000)
 * @param data 数据指针
 * @param length 数据长度
 * @return CRC16校验值
 */
static uint16_t YModem_CRC16(const uint8_t *data, uint16_t length)
{
  uint16_t crc = 0x0000;
  for (uint16_t i = 0; i < length; i++)
  {
    crc ^= ((uint16_t)data[i] << 8);
    for (uint8_t j = 0; j < 8; j++)
    {
      if (crc & 0x8000)
        crc = (uint16_t)((crc << 1) ^ 0x1021);
      else
        crc = (uint16_t)(crc << 1);
    }
  }
  return crc;
}

/**
 * @brief 从环形缓冲区接收一个字节 (带超时)
 * @param p_uart UART实例指针
 * @param data 接收数据存储指针
 * @param timeout_ms 超时时间(毫秒)
 * @return 1-成功, 0-超时
 */
static uint8_t YModem_ReceiveByte(UART_Instance_t *p_uart, uint8_t *data, uint32_t timeout_ms)
{
  uint32_t start = SysTick_GetMsCounter();
  while (SysTick_GetMsCounter() - start < timeout_ms)
  {
    if (Ring_Buffer_Get(&p_uart->uart_rx_ring_buffer, data))
      return 1;
  }
  return 0;
}

/**
 * @brief 接收一个完整的YMODEM数据块
 * @param p_uart UART实例指针
 * @param block_data 数据块缓冲区 (至少1024字节)
 * @param block_size 输出: 数据块大小 (128 或 1024)
 * @param seq 输出: 块序列号
 * @return YMODEM_RESULT_OK-成功, YMODEM_RESULT_EOT-收到EOT, 其他-错误
 */
static YModem_Result_t YModem_ReceiveBlock(UART_Instance_t *p_uart,
                                           uint8_t *block_data, uint16_t *block_size,
                                           uint8_t *seq)
{
  uint8_t rx_byte;
  uint16_t data_size = 0;
  uint16_t i;
  uint16_t crc_calc, crc_recv;
  uint8_t seq_cmp;
  uint8_t got_header = 0;

  /* 等待块头: SOH / STX / EOT / CAN */
  uint32_t start = SysTick_GetMsCounter();
  while (SysTick_GetMsCounter() - start < YMODEM_BLOCK_TIMEOUT_MS)
  {
    if (YModem_ReceiveByte(p_uart, &rx_byte, YMODEM_BYTE_TIMEOUT_MS))
    {
      if (rx_byte == YMODEM_SOH)
      {
        data_size = YMODEM_BLOCK_128_SIZE;
        got_header = 1;
        break;
      }
      else if (rx_byte == YMODEM_STX)
      {
        data_size = YMODEM_BLOCK_1K_SIZE;
        got_header = 1;
        break;
      }
      else if (rx_byte == YMODEM_EOT)
      {
        return YMODEM_RESULT_EOT;
      }
      else if (rx_byte == YMODEM_CAN)
      {
        /* 连续两个CAN表示取消 */
        if (YModem_ReceiveByte(p_uart, &rx_byte, YMODEM_BYTE_TIMEOUT_MS) &&
            rx_byte == YMODEM_CAN)
          return YMODEM_RESULT_ERR_CANCEL;
      }
      /* 其他字节, 继续等待有效块头 */
    }
  }

  if (!got_header)
    return YMODEM_RESULT_ERR_TIMEOUT;

  /* 接收序列号 */
  if (!YModem_ReceiveByte(p_uart, seq, YMODEM_BYTE_TIMEOUT_MS))
    return YMODEM_RESULT_ERR_TIMEOUT;

  /* 接收~序列号 */
  if (!YModem_ReceiveByte(p_uart, &seq_cmp, YMODEM_BYTE_TIMEOUT_MS))
    return YMODEM_RESULT_ERR_TIMEOUT;

  /* 验证序列号: seq ^ ~seq == 0xFF */
  if ((*seq ^ seq_cmp) != 0xFF)
    return YMODEM_RESULT_ERR_SEQ;

  /* 接收数据 */
  for (i = 0; i < data_size; i++)
  {
    if (!YModem_ReceiveByte(p_uart, &block_data[i], YMODEM_BYTE_TIMEOUT_MS))
      return YMODEM_RESULT_ERR_TIMEOUT;
  }

  /* 接收CRC16 (高位在前, 低位在后) */
  uint8_t crc_h, crc_l;
  if (!YModem_ReceiveByte(p_uart, &crc_h, YMODEM_BYTE_TIMEOUT_MS))
    return YMODEM_RESULT_ERR_TIMEOUT;
  if (!YModem_ReceiveByte(p_uart, &crc_l, YMODEM_BYTE_TIMEOUT_MS))
    return YMODEM_RESULT_ERR_TIMEOUT;

  crc_recv = (uint16_t)(((uint16_t)crc_h << 8) | crc_l);
  crc_calc = YModem_CRC16(block_data, data_size);

  if (crc_calc != crc_recv)
    return YMODEM_RESULT_ERR_CRC;

  *block_size = data_size;
  return YMODEM_RESULT_OK;
}

/**
 * @brief 发送单个控制字节
 */
static void YModem_SendByte(UART_Instance_t *p_uart, uint8_t byte)
{
  UART_SendData(p_uart, &byte, 1);
}

/**
 * @brief 通过YMODEM-1K协议接收文件
 *
 * 协议流程 (接收端):
 *  1. 发送 'C' 请求CRC模式, 等待块0 (文件名块)
 *  2. 接收块0, 回复 ACK + 'C', 进入数据接收
 *  3. 逐块接收数据, 每块回复 ACK
 *  4. 收到 EOT, 回复 NAK; 再收到 EOT, 回复 ACK
 *  5. 发送 'C', 等待空块0 (结束标志), 回复 ACK
 *
 * @param p_uart UART实例指针
 * @param filename 输出文件名缓冲区 (至少64字节, NULL则不获取)
 * @param filesize 输出文件大小 (NULL则不获取)
 * @param data_callback 数据块回调函数 (NULL则不处理数据)
 * @param start_timeout_ms 等待传输启动的超时时间(毫秒)
 * @return YMODEM_RESULT_OK 成功, 其他为错误码
 */
YModem_Result_t YModem_Receive(UART_Instance_t *p_uart,
                               char *filename, uint32_t *filesize,
                               YModem_DataCallback_t data_callback,
                               uint32_t start_timeout_ms)
{
  static uint8_t block_data[YMODEM_BLOCK_1K_SIZE];
  uint8_t expected_seq;
  uint8_t seq = 0;
  uint16_t block_size = 0;
  uint32_t data_offset = 0;
  uint8_t retries;
  YModem_Result_t result;
  uint32_t start_time;

  /* 清空接收缓冲区, 丢弃残留数据 */
  Ring_Buffer_Clear(&p_uart->uart_rx_ring_buffer);

  /* === 阶段1: 接收块0 (文件名块) === */
  retries = 0;
  start_time = SysTick_GetMsCounter();

  /* 发送 'C' 请求CRC模式 */
  YModem_SendByte(p_uart, YMODEM_C);

  while (SysTick_GetMsCounter() - start_time < start_timeout_ms)
  {
    result = YModem_ReceiveBlock(p_uart, block_data, &block_size, &seq);

    if (result == YMODEM_RESULT_OK)
    {
      if (seq == 0)
        break; /* 块0接收成功 */
      /* 序列号不是0, 发送NAK */
      YModem_SendByte(p_uart, YMODEM_NAK);
      retries++;
    }
    else if (result == YMODEM_RESULT_ERR_CANCEL)
    {
      return YMODEM_RESULT_ERR_CANCEL;
    }
    else if (result == YMODEM_RESULT_ERR_CRC || result == YMODEM_RESULT_ERR_SEQ)
    {
      /* CRC或序列号错误, 发送NAK请求重发 */
      YModem_SendByte(p_uart, YMODEM_NAK);
      retries++;
    }
    else
    {
      /* 超时, 重新发送 'C' */
      YModem_SendByte(p_uart, YMODEM_C);
      retries++;
    }

    if (retries >= YMODEM_MAX_RETRIES)
      return YMODEM_RESULT_ERR_TOO_MANY_RETRIES;
  }

  if (result != YMODEM_RESULT_OK || seq != 0)
    return YMODEM_RESULT_ERR_TIMEOUT;

  /* 检查是否为空文件名 (无文件传输, 直接结束) */
  if (block_data[0] == '\0')
  {
    YModem_SendByte(p_uart, YMODEM_ACK);
    return YMODEM_RESULT_OK;
  }

  /* 解析文件名 */
  if (filename)
  {
    uint16_t name_len = 0;
    while (name_len < block_size && block_data[name_len] != '\0')
      name_len++;
    uint16_t copy_len = (name_len < 63) ? name_len : 63;
    memcpy(filename, block_data, copy_len);
    filename[copy_len] = '\0';
  }

  /* 解析文件大小 (文件名后的十进制字符串) */
  if (filesize)
  {
    *filesize = 0;
    uint16_t name_len = 0;
    while (name_len < block_size && block_data[name_len] != '\0')
      name_len++;
    if (name_len < block_size - 1)
    {
      char *size_str = (char *)&block_data[name_len + 1];
      *filesize = (uint32_t)strtoul(size_str, NULL, 10);
    }
  }

  /* 块0确认: ACK + 'C' (开始数据传输) */
  YModem_SendByte(p_uart, YMODEM_ACK);
  YModem_SendByte(p_uart, YMODEM_C);

  /* === 阶段2: 接收数据块 === */
  expected_seq = 1;
  retries = 0;

  while (1)
  {
    result = YModem_ReceiveBlock(p_uart, block_data, &block_size, &seq);

    if (result == YMODEM_RESULT_OK)
    {
      if (seq == expected_seq)
      {
        /* 正常数据块: 回调处理 + ACK */
        if (data_callback)
          data_callback(data_offset, block_data, block_size);
        data_offset += block_size;
        expected_seq++;
        retries = 0;
        YModem_SendByte(p_uart, YMODEM_ACK);
      }
      else if (seq == (uint8_t)(expected_seq - 1))
      {
        /* 重复块 (ACK丢失), 重新发送ACK, 不回调 */
        YModem_SendByte(p_uart, YMODEM_ACK);
      }
      else
      {
        /* 序列号错误 */
        retries++;
        if (retries >= YMODEM_MAX_RETRIES)
        {
          YModem_SendByte(p_uart, YMODEM_CAN);
          YModem_SendByte(p_uart, YMODEM_CAN);
          return YMODEM_RESULT_ERR_SEQ;
        }
        YModem_SendByte(p_uart, YMODEM_NAK);
      }
    }
    else if (result == YMODEM_RESULT_EOT)
    {
      /* === 阶段3: EOT处理 === */
      /* 第一个EOT: 回复NAK (要求重发EOT) */
      YModem_SendByte(p_uart, YMODEM_NAK);

      /* 等待第二个EOT */
      uint8_t rx_byte;
      if (!YModem_ReceiveByte(p_uart, &rx_byte, YMODEM_BYTE_TIMEOUT_MS))
        return YMODEM_RESULT_ERR_TIMEOUT;

      if (rx_byte != YMODEM_EOT)
        return YMODEM_RESULT_ERR_SEQ;

      /* 第二个EOT: 回复ACK */
      YModem_SendByte(p_uart, YMODEM_ACK);

      /* === 阶段4: 等待结束块0 (空文件名) === */
      YModem_SendByte(p_uart, YMODEM_C);

      retries = 0;
      while (retries < YMODEM_MAX_RETRIES)
      {
        result = YModem_ReceiveBlock(p_uart, block_data, &block_size, &seq);

        if (result == YMODEM_RESULT_OK && seq == 0)
        {
          /* 收到空块0, 传输完成 */
          YModem_SendByte(p_uart, YMODEM_ACK);
          return YMODEM_RESULT_OK;
        }
        else if (result == YMODEM_RESULT_ERR_CANCEL)
        {
          return YMODEM_RESULT_ERR_CANCEL;
        }
        else
        {
          YModem_SendByte(p_uart, YMODEM_NAK);
          retries++;
        }
      }

      /* 结束块重试超限, 取消传输 */
      YModem_SendByte(p_uart, YMODEM_CAN);
      YModem_SendByte(p_uart, YMODEM_CAN);
      return YMODEM_RESULT_ERR_TOO_MANY_RETRIES;
    }
    else if (result == YMODEM_RESULT_ERR_CANCEL)
    {
      return YMODEM_RESULT_ERR_CANCEL;
    }
    else
    {
      /* 超时 / CRC错误 / 序列号错误 */
      retries++;
      if (retries >= YMODEM_MAX_RETRIES)
      {
        YModem_SendByte(p_uart, YMODEM_CAN);
        YModem_SendByte(p_uart, YMODEM_CAN);

        if (result == YMODEM_RESULT_ERR_CRC)
          return YMODEM_RESULT_ERR_CRC;
        if (result == YMODEM_RESULT_ERR_SEQ)
          return YMODEM_RESULT_ERR_SEQ;
        return YMODEM_RESULT_ERR_TOO_MANY_RETRIES;
      }

      /* 发送NAK请求重发 */
      YModem_SendByte(p_uart, YMODEM_NAK);
    }
  }
}

/* ============================================================
 *  模型数据下载 (YMODEM-1K → W25Q256)
 * ============================================================ */

/* sub_0000_model_data 数组大小: 2,923,200 字节 (来自sub_0000_model_data.c) */
#define MODEL_DATA_FLASH_ADDR   0x00000000UL   /* W25Q256存储起始地址 */
#define MODEL_DATA_SIZE         2923200UL      /* sub_0000_model_data数组大小 */

/* 保存接收数据的前1KB和最后1KB (用于写入后回读校验) */
static uint8_t s_first_1k_rx[1024];            /* 接收到的首1KB */
static uint8_t s_last_1k_rx[1024];             /* 接收到的末1KB */
static uint32_t s_last_block_offset;           /* 最后一个数据块的文件偏移 */
static uint16_t s_last_block_len;              /* 最后一个数据块长度 */

/**
 * @brief YMODEM数据块回调: 将数据写入W25Q256, 并保存首/末1KB
 * @param offset 数据在文件中的偏移量
 * @param data   数据指针
 * @param data_len 数据长度 (1024 或 128)
 */
static void YModem_ModelData_Callback(uint32_t offset, const uint8_t *data, uint16_t data_len)
{
  fsp_err_t err = W25Q256_WriteData(MODEL_DATA_FLASH_ADDR + offset, data, data_len);
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("W25Q256 write failed at 0x%08lX: 0x%08X",
              (unsigned long)(MODEL_DATA_FLASH_ADDR + offset), (unsigned int)err);
  }

  /* 保存首1KB (首个数据块, offset==0) */
  if (offset == 0)
  {
    uint16_t n = (data_len > 1024) ? 1024 : data_len;
    memcpy(s_first_1k_rx, data, n);
  }

  /* 持续更新末1KB (保存最新数据块, 末块覆盖前一帧) */
  {
    uint16_t n = (data_len > 1024) ? 1024 : data_len;
    memcpy(s_last_1k_rx, data, n);
    s_last_block_offset = offset;
    s_last_block_len = n;
  }
}

/**
 * @brief 轮询检查下载指令,收到'D'则通过YMODEM-1K接收模型数据存入W25Q256
 * @return 1-执行了下载流程, 0-未收到指令
 * @note  需先调用 UART_Init(&UART_Download) 和 W25Q256_Init()
 *        在主循环中持续调用本函数,发送'D'字符触发下载
 */
uint8_t YModem_PollDownload_ModelData(void)
{
  /* 非阻塞检查是否收到 'D' (Download) 指令 */
  uint8_t cmd;
  if (!Ring_Buffer_Get(&UART_Download.uart_rx_ring_buffer, &cmd))
    return 0;

  if (cmd != 'D')
    return 0; /* 丢弃其他字符 */

  /* 收到下载指令 */
  LOG_INFO("Download command 'D' received, starting YMODEM...");

  char filename[64];
  uint32_t filesize = 0;

  /* 清空接收缓冲区,丢弃残留数据 (避免指令字符干扰YMODEM) */
  Ring_Buffer_Clear(&UART_Download.uart_rx_ring_buffer);

  /* YMODEM传输前擦除W25Q256中模型数据所需的区域 (避免传输过程中ACK超时) */
  LOG_INFO("Erasing W25Q256 for model data (%lu bytes)...", (unsigned long)MODEL_DATA_SIZE);
  uint32_t end_addr = MODEL_DATA_FLASH_ADDR + MODEL_DATA_SIZE;
  for (uint32_t addr = MODEL_DATA_FLASH_ADDR; addr < end_addr; addr += W25Q256_BLOCK_64K_SIZE)
  {
    fsp_err_t err = W25Q256_EraseBlock64K(addr);
    if (err != FSP_SUCCESS)
    {
      LOG_ERROR("W25Q256 erase failed at 0x%08lX: 0x%08X",
                (unsigned long)addr, (unsigned int)err);
      return 1;
    }
    R_BSP_SoftwareDelay(1, BSP_DELAY_UNITS_MILLISECONDS);
  }
  LOG_INFO("W25Q256 erase done");

  /* 等待YMODEM传输 (60秒超时等待发送方启动) */
  LOG_INFO("Waiting for YMODEM model data on UART1...");
  YModem_Result_t ret = YModem_Receive(&UART_Download, filename, &filesize,
                                       YModem_ModelData_Callback, 60000);

  if (ret != YMODEM_RESULT_OK)
  {
    LOG_ERROR("YMODEM failed: %d", (int)ret);
    return 1;
  }

  LOG_INFO("YMODEM OK: %s, %lu bytes", filename, (unsigned long)filesize);
  if (filesize == MODEL_DATA_SIZE)
    LOG_INFO("Size matches expected %lu", (unsigned long)MODEL_DATA_SIZE);
  else
    LOG_ERROR("Size mismatch! expected=%lu, got=%lu",
              (unsigned long)MODEL_DATA_SIZE, (unsigned long)filesize);

  /* 写入后回读前1KB和最后1KB */
  uint8_t readback_first[1024];
  uint8_t readback_last[1024];
  uint32_t rb_first_len = (filesize < 1024) ? filesize : 1024;
  uint32_t last_block_size = s_last_block_len;
  uint32_t rb_last_len  = (last_block_size > 1024) ? 1024 : last_block_size;

  fsp_err_t err;
  err = W25Q256_ReadData(MODEL_DATA_FLASH_ADDR + 0, readback_first, rb_first_len);
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("W25Q256 read back first 1K failed: 0x%08X", (unsigned int)err);
    return 1;
  }
  err = W25Q256_ReadData(MODEL_DATA_FLASH_ADDR + s_last_block_offset, readback_last, rb_last_len);
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("W25Q256 read back last 1K failed: 0x%08X", (unsigned int)err);
    return 1;
  }

  /* 通过LOG打印4KB数据 (前1KB_rx + 前1KB_rb + 末1KB_rx + 末1KB_rb) */
  R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  LOG_INFO("===== Received First 1KB (%lu bytes) =====", (unsigned long)rb_first_len);
  for (uint32_t i = 0; i < rb_first_len; i += 16)
  {
    LOG_INFO("%08lX: %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
             (unsigned long)i,
             s_first_1k_rx[i+0],  s_first_1k_rx[i+1],  s_first_1k_rx[i+2],  s_first_1k_rx[i+3],
             s_first_1k_rx[i+4],  s_first_1k_rx[i+5],  s_first_1k_rx[i+6],  s_first_1k_rx[i+7],
             s_first_1k_rx[i+8],  s_first_1k_rx[i+9],  s_first_1k_rx[i+10], s_first_1k_rx[i+11],
             s_first_1k_rx[i+12], s_first_1k_rx[i+13], s_first_1k_rx[i+14], s_first_1k_rx[i+15]);
    R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  }

  R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  LOG_INFO("===== Readback First 1KB (%lu bytes) =====", (unsigned long)rb_first_len);
  for (uint32_t i = 0; i < rb_first_len; i += 16)
  {
    LOG_INFO("%08lX: %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
             (unsigned long)i,
             readback_first[i+0],  readback_first[i+1],  readback_first[i+2],  readback_first[i+3],
             readback_first[i+4],  readback_first[i+5],  readback_first[i+6],  readback_first[i+7],
             readback_first[i+8],  readback_first[i+9],  readback_first[i+10], readback_first[i+11],
             readback_first[i+12], readback_first[i+13], readback_first[i+14], readback_first[i+15]);
    R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  }

  R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  LOG_INFO("===== Received Last 1KB (offset=0x%08lX, %lu bytes) =====",
           (unsigned long)s_last_block_offset, (unsigned long)rb_last_len);
  for (uint32_t i = 0; i < rb_last_len; i += 16)
  {
    LOG_INFO("%08lX: %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
             (unsigned long)(s_last_block_offset + i),
             s_last_1k_rx[i+0],  s_last_1k_rx[i+1],  s_last_1k_rx[i+2],  s_last_1k_rx[i+3],
             s_last_1k_rx[i+4],  s_last_1k_rx[i+5],  s_last_1k_rx[i+6],  s_last_1k_rx[i+7],
             s_last_1k_rx[i+8],  s_last_1k_rx[i+9],  s_last_1k_rx[i+10], s_last_1k_rx[i+11],
             s_last_1k_rx[i+12], s_last_1k_rx[i+13], s_last_1k_rx[i+14], s_last_1k_rx[i+15]);
    R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  }

  R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  LOG_INFO("===== Readback Last 1KB (offset=0x%08lX, %lu bytes) =====",
           (unsigned long)s_last_block_offset, (unsigned long)rb_last_len);
  for (uint32_t i = 0; i < rb_last_len; i += 16)
  {
    LOG_INFO("%08lX: %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
             (unsigned long)(s_last_block_offset + i),
             readback_last[i+0],  readback_last[i+1],  readback_last[i+2],  readback_last[i+3],
             readback_last[i+4],  readback_last[i+5],  readback_last[i+6],  readback_last[i+7],
             readback_last[i+8],  readback_last[i+9],  readback_last[i+10], readback_last[i+11],
             readback_last[i+12], readback_last[i+13], readback_last[i+14], readback_last[i+15]);
    R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  }

  LOG_INFO("===== Dump Complete (4KB) =====");

  return 1;
}
