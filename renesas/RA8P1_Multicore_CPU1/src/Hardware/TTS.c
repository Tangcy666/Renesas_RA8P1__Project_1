#include "TTS.h"
#include "uart.h"
#include <string.h>

/*******************************************************************************************************************
 * @brief  发送UTF-8编码文本进行TTS合成
 *         帧格式: 帧头(FD) + 数据长度(2字节, 大端) + 命令字 + 编码参数 + 文本
 * @param  data: UTF-8文本字符串(以'\0'结尾)
 * @retval 无
 ******************************************************************************************************************/
void TTS_SendData_UTF8(char *data)
{
  R_IPC_MessageSend(&g_ipc1_ctrl, IPC_EVENT_Buzzer_On);
  uint16_t text_len;
  uint16_t frame_len;
  uint8_t  buf[TTS_TEXT_MAX_LEN + 5]; /* 帧头1 + 长度2 + 命令1 + 参数1 + 文本 */
  uint16_t offset = 0;

  if (data == NULL)
  {
    return;
  }

  text_len = (uint16_t)strlen(data);
  if (text_len == 0 || text_len > TTS_TEXT_MAX_LEN)
  {
    return;
  }

  /* 数据长度 = 文本字节长度 + 命令字(1) + 编码参数(1) */
  frame_len = text_len + 2;

  /* 组帧 */
  buf[offset++] = TTS_FRAME_HEAD;          /* 帧头 0xFD */
  buf[offset++] = (uint8_t)(frame_len >> 8); /* 数据长度高字节 */
  buf[offset++] = (uint8_t)(frame_len & 0xFF); /* 数据长度低字节 */
  buf[offset++] = TTS_CMD_START;           /* 命令字: 开始合成 */
  buf[offset++] = TTS_ENCODE_UTF8;         /* 编码参数: UTF-8 */
  memcpy(&buf[offset], data, text_len);    /* 文本内容 */
  offset += text_len;

  UART_SendData(&UART_TTS, buf, offset);
}

/*******************************************************************************************************************
 * @brief  发送TTS控制命令(无文本)
 *         用于暂停/继续/停止/查询状态等
 * @param  cmd: 命令字 (TTS_CMD_STOP / TTS_CMD_PAUSE / TTS_CMD_RESUME / TTS_CMD_QUERY_STATUS)
 * @retval 无
 ******************************************************************************************************************/
void TTS_SendCmd(uint8_t cmd)
{
  uint8_t buf[5];

  buf[0] = TTS_FRAME_HEAD;        /* 帧头 0xFD */
  buf[1] = 0x00;                  /* 数据长度高字节 */
  buf[2] = 0x02;                  /* 数据长度低字节 (命令字1 + 编码参数1) */
  buf[3] = cmd;                   /* 命令字 */
  buf[4] = TTS_ENCODE_UTF8;       /* 编码参数 (控制命令不涉及文本, 字段保留) */

  UART_SendData(&UART_TTS, buf, sizeof(buf));
}
