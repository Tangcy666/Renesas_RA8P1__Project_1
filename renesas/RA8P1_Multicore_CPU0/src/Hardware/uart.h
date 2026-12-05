/**
 * @file uart.h
 * @brief UART驱动模块 - 支持环形缓冲区、阻塞收发和YMODEM-1K协议
 */

#ifndef UART_H
#define UART_H

#include "hal_data.h"
#include "../Software/ring_buffer.h"
#include <stdint.h>
#include <stdbool.h>


#define UART_RX_BUFFER_SIZE 1200
#define UART_TX_BUFFER_SIZE 220

typedef struct UART_Instance_t
{
  uint8_t uart_id;
  sci_b_uart_instance_ctrl_t *p_ctrl;
  const uart_cfg_t *p_cfg;
  const struct st_transfer_instance *p_transfer;
  uint8_t uart_rx_buffer_memory[UART_RX_BUFFER_SIZE];
  uint8_t uart_tx_buffer_memory[UART_TX_BUFFER_SIZE];
  Ring_Buffer_Instance_t uart_rx_ring_buffer;
  Ring_Buffer_Instance_t uart_tx_ring_buffer;
  uint8_t uart_tx_in_progress;
  uint8_t uart_rx_in_progress;
  uint8_t uart_OverTime_Cnt;
  uint8_t uart_rx_has_newpack;
} UART_Instance_t;

extern UART_Instance_t UART_Download;

/* ===================== 基础UART功能 ===================== */

void UART_Init(UART_Instance_t *p_uart_instance);
void UART_SendString(UART_Instance_t *p_uart_instance, uint8_t *str);
void UART_SendData(UART_Instance_t *p_uart_instance, uint8_t *data, uint16_t length);

/* ===================== YMODEM-1K 协议 ===================== */

/**
 * @brief YMODEM接收结果
 */
typedef enum
{
  YMODEM_RESULT_OK = 0,               /**< 传输成功 */
  YMODEM_RESULT_EOT,                  /**< 收到EOT (内部使用) */
  YMODEM_RESULT_ERR_TIMEOUT,          /**< 超时 */
  YMODEM_RESULT_ERR_CRC,              /**< CRC校验失败 */
  YMODEM_RESULT_ERR_SEQ,              /**< 序列号错误 */
  YMODEM_RESULT_ERR_CANCEL,           /**< 发送方取消传输 */
  YMODEM_RESULT_ERR_TOO_MANY_RETRIES, /**< 重试次数超限 */
} YModem_Result_t;

/**
 * @brief YMODEM数据块回调函数类型
 * @param offset  数据在文件中的偏移量
 * @param data    数据指针
 * @param data_len 数据长度 (1024 或 128)
 */
typedef void (*YModem_DataCallback_t)(uint32_t offset, const uint8_t *data, uint16_t data_len);

/**
 * @brief 通过YMODEM-1K协议接收文件
 * @param p_uart          UART实例指针
 * @param filename        输出文件名缓冲区 (至少64字节, NULL则不获取)
 * @param filesize        输出文件大小 (NULL则不获取)
 * @param data_callback   数据块回调函数 (NULL则不处理数据)
 * @param start_timeout_ms 等待传输启动的超时时间(毫秒)
 * @return YMODEM_RESULT_OK 成功, 其他为错误码
 */
YModem_Result_t YModem_Receive(UART_Instance_t *p_uart,
                               char *filename, uint32_t *filesize,
                               YModem_DataCallback_t data_callback,
                               uint32_t start_timeout_ms);

/**
 * @brief 轮询检查下载指令,收到'D'则通过YMODEM-1K接收模型数据存入W25Q256
 * @return 1-执行了下载流程, 0-未收到指令
 * @note  需先调用 UART_Init(&UART_Download) 和 W25Q256_Init()
 *        在主循环中持续调用本函数,发送'D'字符触发下载
 */
uint8_t YModem_PollDownload_ModelData(void);

#endif
