/**
 * @file uart.h
 * @brief UART驱动模块 - 支持多实例、环形缓冲区、异步收发
 * @author
 * @date
 */

#ifndef UART_H
#define UART_H

#include "hal_data.h"
#include "../Software/ring_buffer.h"
#include "LED.h"
#include <stdint.h>
#include <stdbool.h>


#define UART_RX_BUFFER_SIZE 200
#define UART_TX_BUFFER_SIZE 2048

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

extern UART_Instance_t UART_Debug;
extern UART_Instance_t UART_ESP8266;
extern UART_Instance_t UART_HMI;
extern UART_Instance_t UART_ML307C;
extern UART_Instance_t UART_TTS;





void UART_Init(UART_Instance_t *p_uart_instance);

void UART_SendString(UART_Instance_t *p_uart_instance, uint8_t *str);
void UART_SendData(UART_Instance_t *p_uart_instance, uint8_t *data, uint16_t length);

uint16_t UART_SendStringAsync(UART_Instance_t *p_uart_instance, uint8_t *str);
uint16_t UART_SendDataAsync(UART_Instance_t *p_uart_instance, uint8_t *data, uint16_t length);

uint8_t UART_IsDataReceived(UART_Instance_t *p_uart_instance);
uint16_t UART_ReadData_By_Timeout(UART_Instance_t *p_uart_instance, uint8_t *buffer, uint16_t read_max_length);

uint8_t UART_IsNewPackage(UART_Instance_t *p_uart_instance);

uint16_t UART_GetAvailableData(UART_Instance_t *p_uart_instance);
uint16_t UART_ReadData(UART_Instance_t *p_uart_instance, uint8_t *buffer, uint16_t max_length);
uint8_t UART_PeekData(UART_Instance_t *p_uart_instance, uint8_t *data, uint16_t offset);

void UART_ProcessTxBuffer(UART_Instance_t *p_uart_instance);
void UART_ProcessRxBuffer(UART_Instance_t *p_uart_instance);

uint16_t UART_Write_Buffer(UART_Instance_t *p_uart_instance, uint8_t *buffer);

#endif
