#include "ML307C.h"
#include <string.h>
#include <stdio.h>
#include "HMI.h"
/* AT命令响应超时(ms) */
#define ML307C_AT_TIMEOUT 2000U
#define ML307C_SMS_TIMEOUT 15000U

/* UCS2编码缓冲区大小(70个字符 * 4字节 + 结尾符) */
#define ML307C_UCS2_BUF_SIZE 281

/* 响应接收缓冲区 */
#define ML307C_RX_BUF_SIZE 256

/*******************************************************************************************************************
 * @brief  等待AT命令响应中包含指定字符串
 * @param  expected: 期望在响应中匹配的字符串(如"OK", ">")
 * @param  timeout_ms: 超时时间(ms)
 * @retval 0-成功匹配, 1-超时未匹配
 ******************************************************************************************************************/
static uint8_t ML307C_WaitForResponse(const char *expected, uint32_t timeout_ms)
{
  uint8_t rx_buf[ML307C_RX_BUF_SIZE];
  uint32_t start = SysTick_GetMsCounter();

  while ((SysTick_GetMsCounter() - start) < timeout_ms)
  {
    if (UART_GetAvailableData(&UART_ML307C) > 0)
    {
      R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MILLISECONDS);
      memset(rx_buf, 0, sizeof(rx_buf));
      UART_ReadData_By_Timeout(&UART_ML307C, rx_buf, sizeof(rx_buf) - 1);
      if (strstr((char *)rx_buf, expected) != NULL)
      {
        return 0;
      }
    }
    R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  }
  return 1;
}

void ML307C_Init(void)
{
  UART_SendString(&UART_ML307C, "AT\r\n");
  if (ML307C_WaitForResponse("OK", ML307C_AT_TIMEOUT) != 0)
  {
    LOG_ERROR("ML307C_Init: AT command timeout");
    HMI_SendString(&HMI_System_Status, "ML307C初始化失败 ");
    R_BSP_SoftwareDelay(500, BSP_DELAY_UNITS_MILLISECONDS);
  }
  else
  {
    LOG_INFO("ML307C_Init: AT command success");
  }
  return;
}

/*******************************************************************************************************************
 * @brief  清空接收缓冲区中的残留数据
 ******************************************************************************************************************/
static void ML307C_FlushRxBuffer(void)
{
  uint8_t tmp;
  while (UART_GetAvailableData(&UART_ML307C) > 0)
  {
    UART_ReadData(&UART_ML307C, &tmp, 1);
  }
}

/*******************************************************************************************************************
 * @brief  UTF-8字符串转换为UCS2十六进制字符串
 *         UCS2每个字符用4位大写十六进制表示, 如"你好" → "4F60597D"
 * @param  utf8_str: UTF-8编码字符串(以'\0'结尾)
 * @param  ucs2_str: 输出的UCS2十六进制字符串缓冲区
 * @param  ucs2_max_len: 输出缓冲区最大长度
 * @retval 0-成功, 1-失败
 ******************************************************************************************************************/
static uint8_t ML307C_UTF8ToUCS2(const char *utf8_str, char *ucs2_str, uint16_t ucs2_max_len)
{
  uint16_t ucs2_index = 0;
  uint16_t i = 0;

  while (utf8_str[i] != '\0')
  {
    uint32_t code_point = 0;
    uint8_t bytes = 0;

    if ((utf8_str[i] & 0x80) == 0x00)
    {
      /* 1字节: 0xxxxxxx */
      code_point = utf8_str[i];
      bytes = 1;
    }
    else if ((utf8_str[i] & 0xE0) == 0xC0)
    {
      /* 2字节: 110xxxxx 10xxxxxx */
      code_point = ((uint32_t)(utf8_str[i] & 0x1F)) << 6;
      code_point |= (uint32_t)(utf8_str[i + 1] & 0x3F);
      bytes = 2;
    }
    else if ((utf8_str[i] & 0xF0) == 0xE0)
    {
      /* 3字节: 1110xxxx 10xxxxxx 10xxxxxx */
      code_point = ((uint32_t)(utf8_str[i] & 0x0F)) << 12;
      code_point |= ((uint32_t)(utf8_str[i + 1] & 0x3F)) << 6;
      code_point |= (uint32_t)(utf8_str[i + 2] & 0x3F);
      bytes = 3;
    }
    else
    {
      /* 4字节UTF-8(超出UCS2/BMP范围), 不支持 */
      return 1;
    }

    if (ucs2_index + 4 >= ucs2_max_len)
    {
      return 1;
    }

    snprintf(&ucs2_str[ucs2_index], 5, "%04X", (unsigned int)code_point);
    ucs2_index += 4;
    i += bytes;
  }

  ucs2_str[ucs2_index] = '\0';
  return 0;
}

/*******************************************************************************************************************
 * @brief  发送短信(支持UTF-8中文)
 *         流程: 设置文本模式 → 设置UCS2编码 → 发送AT+CMGS → 发送UCS2内容+Ctrl+Z
 * @param  phone: 目标手机号(ASCII字符串, 如"13800138000")
 * @param  utf8_text: 短信内容(UTF-8编码字符串)
 * @retval 0-发送成功, 1-发送失败
 ******************************************************************************************************************/
uint8_t ML307C_SendSMS(const char *phone, const char *utf8_text)
{
  char cmd_buf[48];
  char ucs2_buf[ML307C_UCS2_BUF_SIZE];
  uint8_t tx_buf[ML307C_UCS2_BUF_SIZE + 1];
  uint16_t ucs2_len;

  if (phone == NULL || utf8_text == NULL)
  {
    return 1;
  }

  /* 1. 配置文本模式 */
  ML307C_FlushRxBuffer();
  UART_SendString(&UART_ML307C, (uint8_t *)"AT+CMGF=1\r\n");
  if (ML307C_WaitForResponse("OK", ML307C_AT_TIMEOUT) != 0)
  {
    LOG_INFO("SMS: CMGF failed");
    return 1;
  }

  /* 2. 设置文本模式参数为UCS2编码 */
  ML307C_FlushRxBuffer();
  UART_SendString(&UART_ML307C, (uint8_t *)"AT+CSMP=33,167,0,8\r\n");
  if (ML307C_WaitForResponse("OK", ML307C_AT_TIMEOUT) != 0)
  {
    LOG_INFO("SMS: CSMP failed");
    return 1;
  }

  /* 3. UTF-8转UCS2十六进制字符串 */
  if (ML307C_UTF8ToUCS2(utf8_text, ucs2_buf, sizeof(ucs2_buf)) != 0)
  {
    LOG_INFO("SMS: UTF8 to UCS2 failed");
    return 1;
  }

  /* 4. 发送AT+CMGS命令, 等待">"提示符 */
  ML307C_FlushRxBuffer();
  snprintf(cmd_buf, sizeof(cmd_buf), "AT+CMGS=\"%s\"\r\n", phone);
  UART_SendString(&UART_ML307C, (uint8_t *)cmd_buf);
  if (ML307C_WaitForResponse(">", ML307C_AT_TIMEOUT) != 0)
  {
    LOG_INFO("SMS: CMGS prompt failed");
    return 1;
  }

  /* 5. 发送UCS2编码内容 + Ctrl+Z(0x1A) */
  ucs2_len = (uint16_t)strlen(ucs2_buf);
  memcpy(tx_buf, ucs2_buf, ucs2_len);
  tx_buf[ucs2_len] = 0x1A;
  UART_SendData(&UART_ML307C, tx_buf, ucs2_len + 1);

  /* 等待发送完成确认(+CMGS: xx 后跟 OK) */
  if (ML307C_WaitForResponse("OK", ML307C_SMS_TIMEOUT) != 0)
  {
    LOG_INFO("SMS: send confirm failed");
    return 1;
  }

  LOG_INFO("SMS: sent to %s", phone);
  return 0;
}
