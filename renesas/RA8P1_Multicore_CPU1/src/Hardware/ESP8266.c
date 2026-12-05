#include "ESP8266.h"
#include "../Software/g_data.h"
#include "storage.h"
#include "ML307C.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "HMI.h"
#include "Hardware/BH1750.h"
#include "Hardware/AHT20.h"
#include "Hardware/MQ2.h"
#include "Hardware/TTS.h"

extern volatile uint8_t g_gas_leak_flag;
extern volatile uint8_t g_fire_flag;
extern volatile uint8_t g_light_high_flag;
extern volatile uint8_t g_temp_outside_flag;

/* 每帧最大原始数据字节数 (2.4KB = 2400 字节, 3的倍数便于base64编码无padding) */
#define ESP8266_JPEG_FRAME_MAX_BYTES 2400U
/* 等待ESP8266响应OK的超时时间(ms) */
#define ESP8266_OK_TIMEOUT 1500U
/* 响应接收缓冲区 */
#define ESP8266_RX_BUF_SIZE 128
/* 帧头最大长度 */
#define ESP8266_FRAME_HEADER_SIZE 160
/* 帧尾最大长度 */
#define ESP8266_FRAME_TAIL_SIZE 64
/* 一帧完整发送缓冲区(帧头 + 原始数据*4/3向上取整+padding + 帧尾)
 * base64 编码: 每3字节产生4字符, 不足补'='; 缓冲区按最大膨胀(4/3)计算并留余量 */
#define ESP8266_FRAME_TX_BUF_SIZE (ESP8266_JPEG_FRAME_MAX_BYTES * 4U / 3U + 8U + ESP8266_FRAME_HEADER_SIZE + ESP8266_FRAME_TAIL_SIZE)

/* Base64 编码表 */
static const char s_base64_table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/*******************************************************************************************************************
 * @brief  Base64 编码 (标准, 含 '=' 填充)
 * @param  src:  原始数据指针
 * @param  len:  原始数据长度
 * @param  out:  输出缓冲区 (至少 4*((len+2)/3) + 1 字节)
 * @retval 编码后字符数(不含结尾'\0')
 ******************************************************************************************************************/
static uint32_t base64_encode(const uint8_t *src, uint32_t len, char *out)
{
  uint32_t i = 0;
  uint32_t o = 0;
  uint32_t j;

  while (i + 2 < len)
  {
    uint32_t v = ((uint32_t)src[i] << 16) | ((uint32_t)src[i + 1] << 8) | src[i + 2];
    out[o++] = s_base64_table[(v >> 18) & 0x3F];
    out[o++] = s_base64_table[(v >> 12) & 0x3F];
    out[o++] = s_base64_table[(v >> 6) & 0x3F];
    out[o++] = s_base64_table[v & 0x3F];
    i += 3;
  }

  /* 处理剩余 1~2 字节 */
  j = len - i;
  if (j == 1)
  {
    uint32_t v = (uint32_t)src[i] << 16;
    out[o++] = s_base64_table[(v >> 18) & 0x3F];
    out[o++] = s_base64_table[(v >> 12) & 0x3F];
    out[o++] = '=';
    out[o++] = '=';
  }
  else if (j == 2)
  {
    uint32_t v = ((uint32_t)src[i] << 16) | ((uint32_t)src[i + 1] << 8);
    out[o++] = s_base64_table[(v >> 18) & 0x3F];
    out[o++] = s_base64_table[(v >> 12) & 0x3F];
    out[o++] = s_base64_table[(v >> 6) & 0x3F];
    out[o++] = '=';
  }
  out[o] = '\0';
  return o;
}

/*******************************************************************************************************************
 * @brief  清空接收缓冲区中的残留数据
 ******************************************************************************************************************/
static void ESP8266_FlushRxBuffer(void)
{
  uint8_t tmp;
  while (UART_GetAvailableData(&UART_ESP8266) > 0)
  {
    UART_ReadData(&UART_ESP8266, &tmp, 1);
  }
}

/*******************************************************************************************************************
 * @brief  等待ESP8266响应中包含指定字符串
 * @param  expected: 期望匹配的字符串(如"OK")
 * @param  timeout_ms: 超时时间(ms)
 * @retval 0-成功匹配, 1-超时未匹配
 ******************************************************************************************************************/
static uint8_t ESP8266_WaitForResponse(const char *expected, uint32_t timeout_ms)
{
  uint8_t rx_buf[ESP8266_RX_BUF_SIZE];
  uint32_t start = SysTick_GetMsCounter();

  while ((SysTick_GetMsCounter() - start) < timeout_ms)
  {
    if (UART_GetAvailableData(&UART_ESP8266) > 0)
    {
      R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MILLISECONDS);
      memset(rx_buf, 0, sizeof(rx_buf));
      UART_ReadData_By_Timeout(&UART_ESP8266, rx_buf, sizeof(rx_buf) - 1);
      if (strstr((char *)rx_buf, expected) != NULL)
      {
        return 0;
      }
    }
    R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  }
  HMI_SendString(&HMI_System_Status, "ESP8266响应失败 ");
  R_BSP_SoftwareDelay(500, BSP_DELAY_UNITS_MILLISECONDS);
  return 1;
}

/*******************************************************************************************************************
 * @brief  发送JPEG图像数据(分帧JSON格式, 每帧前加"mqtt:")
 *         每帧最大2.4KB原始数据, content字段为 Base64 编码字符串
 *         帧头+base64内容+帧尾拼接到一个缓冲区后一次UART_SendData发送
 *         时间使用 jpeg_image_info_t.timestamp 字符串, 格式 "YYYYMMDD HH:MM:SS"
 *         每发一帧后等待ESP8266返回OK再发下一帧
 * @param  data: JPEG数据指针
 * @param  data_len: 数据总长度(字节)
 * @param  timestamp: JPEG结构体中的时间戳字符串 "YYYYMMDD HH:MM:SS"
 * @retval 0-成功, 1-失败(参数错误或某帧未收到OK)
 ******************************************************************************************************************/
uint8_t ESP8266_SendJPEG(const uint8_t *data, uint32_t data_len, const char *timestamp)
{
  static uint8_t tx_buf[ESP8266_FRAME_TX_BUF_SIZE];
  char time_str[24];
  char header[ESP8266_FRAME_HEADER_SIZE];
  char tail[ESP8266_FRAME_TAIL_SIZE];
  uint32_t frame_total;
  uint32_t offset = 0;
  uint32_t frame_index = 0;

  if (data == NULL || data_len == 0)
  {
    return 1;
  }

  /* 使用JPEG结构体中的时间戳字符串, 无效则使用占位时间 */
  if (timestamp != NULL && timestamp[0] != '\0')
  {
    strncpy(time_str, timestamp, sizeof(time_str) - 1);
    time_str[sizeof(time_str) - 1] = '\0';
  }
  else
  {
    strcpy(time_str, "00000000 00:00:00");
  }

  /* 计算总帧数 */
  frame_total = (data_len + ESP8266_JPEG_FRAME_MAX_BYTES - 1) / ESP8266_JPEG_FRAME_MAX_BYTES;

  while (offset < data_len)
  {
    uint32_t remaining = data_len - offset;
    uint32_t frame_len = (remaining > ESP8266_JPEG_FRAME_MAX_BYTES) ? ESP8266_JPEG_FRAME_MAX_BYTES : remaining;
    uint16_t pos = 0;

    /* 发送前清空残留数据 */
    ESP8266_FlushRxBuffer();

    /* 1. 拼接帧头(含 mqtt: 前缀) */
    int hlen = snprintf(header, sizeof(header),
                        "mqtt:{\"cmd\":\"jpeg\",\"frame_index\":%u,\"frame_total\":%u,\"frame_len\":%u,\"data_len_total\":%u,\"content\":\"",
                        (unsigned int)frame_index, (unsigned int)frame_total,
                        (unsigned int)frame_len, (unsigned int)data_len);
    memcpy(&tx_buf[pos], header, (size_t)hlen);
    pos += (uint16_t)hlen;

    /* 2. 拼接 Base64 编码内容 */
    uint32_t b64_len = base64_encode(&data[offset], frame_len, (char *)&tx_buf[pos]);
    pos += (uint16_t)b64_len;

    /* 3. 拼接帧尾(含 time 字段) */
    int tlen = snprintf(tail, sizeof(tail), "\",\"time\":\"%s\"}\n", time_str);
    memcpy(&tx_buf[pos], tail, (size_t)tlen);
    pos += (uint16_t)tlen;

    /* 4. 一次性发送整帧 */
    UART_SendData(&UART_ESP8266, tx_buf, pos);

    /* 5. 等待ESP8266返回OK, 超时重发本帧, 最多5次 */
    uint8_t retry;
    for (retry = 0; retry < 5; retry++)
    {
      if (ESP8266_WaitForResponse("OK", 6000) == 0)
      {
        break; /* 收到OK */
      }
      /* 超时重发 */
      ESP8266_FlushRxBuffer();
      UART_SendData(&UART_ESP8266, tx_buf, pos);
    }
    if (retry >= 5)
    {
      LOG_INFO("JPEG: frame %u wait OK timeout after 5 retries", (unsigned int)frame_index);
      return 1;
    }

    offset += frame_len;
    frame_index++;
    R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MILLISECONDS);
  }

  LOG_INFO("JPEG sent: total=%u bytes, frames=%u", (unsigned int)data_len, (unsigned int)frame_total);
  return 0;
}

/*******************************************************************************************************************
 * @brief  发送环境数据(温湿度/光照/气体浓度)
 *         JSON格式: mqtt:{"cmd":"env","temp":26.6,"humi":65.5,"light":100,"gas":30}
 *         发送后等待ESP8266返回OK
 * @param  temp:  温度(℃)
 * @param  humi:  湿度(%RH)
 * @param  light: 光照(lux)
 * @param  gas:   气体浓度(PPM)
 * @retval 0-成功, 1-失败(未收到OK)
 ******************************************************************************************************************/
uint8_t ESP8266_SendEnvData(float temp, float humi, float light, float gas)
{
  static char tx_buf[128];

  ESP8266_FlushRxBuffer();

  int len = snprintf(tx_buf, sizeof(tx_buf),
                     "mqtt:{\"cmd\":\"env\",\"temp\":%.1f,\"humi\":%.1f,\"light\":%d,\"gas\":%d}\n",
                     temp, humi, (int)light, (int)gas);

  UART_SendData(&UART_ESP8266, (uint8_t *)tx_buf, (uint16_t)len);

  if (ESP8266_WaitForResponse("OK", ESP8266_OK_TIMEOUT) != 0)
  {
    LOG_INFO("Env: wait OK timeout");
    return 1;
  }

  return 0;
}

/*******************************************************************************************************************
 * @brief  发送事件数据
 *         JSON格式: mqtt:{"cmd":"event","content":"alarm","time":"YYYYMMDD HH:MM:SS"}
 *         时间通过 SysTick_FormatTime 获取当前时间, 失败则使用占位时间
 *         发送后等待ESP8266返回OK
 * @param  content: 事件内容字符串(如 "alarm")
 * @retval 0-成功, 1-失败(参数错误或未收到OK)
 ******************************************************************************************************************/
uint8_t ESP8266_SendEvent(const char *content)
{
  static char tx_buf[128];
  char time_str[24];

  if (content == NULL)
  {
    return 1;
  }

  /* 获取当前时间, 失败则使用占位时间 */
  if (SysTick_FormatTime(time_str, sizeof(time_str)) != 0)
  {
    strcpy(time_str, "00000000 00:00:00");
  }

  ESP8266_FlushRxBuffer();

  int len = snprintf(tx_buf, sizeof(tx_buf),
                     "mqtt:{\"cmd\":\"event\",\"content\":\"%s\",\"time\":\"%s\"}\n",
                     content, time_str);

  UART_SendData(&UART_ESP8266, (uint8_t *)tx_buf, (uint16_t)len);

  if (ESP8266_WaitForResponse("OK", ESP8266_OK_TIMEOUT) != 0)
  {
    LOG_INFO("Event: wait OK timeout");
    return 1;
  }

  /* 发送成功后保存事件到 MRAM (循环存储) */
  Storage_EventSave(content, time_str);

  return 0;
}

void ESP8266_ReceiveData_Handler(uint8_t *data)
{
  if (data[0] != 'm' || data[1] != 'q' || data[2] != 't' || data[3] != 't')
  {
    return;
  }
  if (data[5] == 'g' && data[6] == 'e' && data[7] == 't')
  {
    if (data[9] == 'L' && data[10] == 'A' && data[11] == 'S' && data[12] == 'T')
    {
      LOG_INFO("Last fall image request");
      // R_IPC_MessageSend(&g_ipc1_ctrl, IPC_EVENT_GET_LAST_ERR_IMG);
      UART_SendString(&UART_ESP8266, (uint8_t *)"mqtt:{\"cmd\":\"OK\"}");
      ESP8266_WaitForResponse("OK", ESP8266_OK_TIMEOUT);
      ESP8266_SendJPEG(g_jpeg_shared_mem.fall.image_data, g_jpeg_shared_mem.fall.info.data_len, g_jpeg_shared_mem.fall.info.timestamp);
    }
    else if (data[9] == 'I' && data[10] == 'M' && data[11] == 'G')
    {
      R_IPC_MessageSend(&g_ipc1_ctrl, IPC_EVENT_GET_IMG_CURRENT);
      UART_SendString(&UART_ESP8266, (uint8_t *)"mqtt:{\"cmd\":\"OK\"}");
      ESP8266_WaitForResponse("OK", ESP8266_OK_TIMEOUT);
    }
    else if (data[9] == 'U' && data[10] == 'p' && data[11] == 'T' &&
             data[12] == 'i' && data[13] == 'm' && data[14] == 'e')
    {
      /* 查询数据更新间隔, 回送当前 g_config.update_interval (秒) */
      char resp[64];
      snprintf(resp, sizeof(resp),
               "mqtt:{\"cmd\":\"Up_Time\",\"up_time\":%d}\n",
               g_config.update_interval);
      UART_SendString(&UART_ESP8266, (uint8_t *)resp);
      LOG_INFO("UpTime query: %d s", g_config.update_interval);
    }
    else if (data[9] == 'T' && data[10] == 'H' && data[11] == 'R')
    {
      /* 查询阈值配置, 回送 temp_L / temp_H / gas_H / temp_fire */
      char resp[160];
      snprintf(resp, sizeof(resp),
               "mqtt:{\"cmd\":\"THR\",\"temp_L\":%.1f,\"temp_H\":%.1f,\"gas_H\":%d,\"temp_fire\":%.1f}\n",
               g_config.temp_L, g_config.temp_H,
               g_config.smoke_threshold, g_config.temp_fire);
      UART_SendString(&UART_ESP8266, (uint8_t *)resp);
      LOG_INFO("THR query: temp_L=%.1f temp_H=%.1f gas_H=%d temp_fire=%.1f",
               g_config.temp_L, g_config.temp_H,
               g_config.smoke_threshold, g_config.temp_fire);
    }
    else if (data[9] == 'S' && data[10] == 'M' && data[11] == 'S')
    {
      /* 查询短信接收号码, 回送当前 g_config.telephone_send */
      char resp[64];
      snprintf(resp, sizeof(resp),
               "mqtt:{\"cmd\":\"SMS\",\"phone\":\"%s\"}\n",
               g_config.telephone_send);
      UART_SendString(&UART_ESP8266, (uint8_t *)resp);
      LOG_INFO("SMS query: phone=%s", g_config.telephone_send);
    }
    else if (data[9] == 'e' && data[10] == 'v' && data[11] == 'e' &&
             data[12] == 'n' && data[13] == 't')
    {
      UART_SendString(&UART_ESP8266, (uint8_t *)"mqtt:{\"cmd\":\"OK\"}");
      ESP8266_WaitForResponse("OK", ESP8266_OK_TIMEOUT);
      /* get.event: 发送所有存储的事件, 粘包发送, 每包不大于 2KB
       * 仅首个事件带 "mqtt:" 前缀, 后续事件直接拼接 JSON, 粘包中间不加 "mqtt:" */
      static char pkt_buf[2048];
      char event_buf[128];
      char ev_content[40];
      char ev_time[20];
      uint32_t total = Storage_EventCount();
      uint32_t pkt_len = 0;
      uint8_t first_of_packet = 1;

      ESP8266_FlushRxBuffer();

      for (uint32_t i = 0; i < total; i++)
      {
        if (Storage_EventRead(i, ev_content, ev_time) != 0)
        {
          continue;
        }
        int n;
        if (first_of_packet)
        {
          n = snprintf(event_buf, sizeof(event_buf),
                       "mqtt:{\"cmd\":\"event\",\"content\":\"%s\",\"time\":\"%s\"}\n",
                       ev_content, ev_time);
        }
        else
        {
          n = snprintf(event_buf, sizeof(event_buf),
                       "{\"cmd\":\"event\",\"content\":\"%s\",\"time\":\"%s\"}\n",
                       ev_content, ev_time);
        }
        if (n < 0)
        {
          continue;
        }
        /* 即将超出 2KB, 先发送当前缓冲区 */
        if (pkt_len + (uint32_t)n > 2000U && pkt_len > 0)
        {
          UART_SendData(&UART_ESP8266, (uint8_t *)pkt_buf, (uint16_t)pkt_len);
          ESP8266_WaitForResponse("OK", 6000);
          pkt_len = 0;
          first_of_packet = 1;
          /* 本条事件需以 mqtt: 开头重新格式化 */
          n = snprintf(event_buf, sizeof(event_buf),
                       "mqtt:{\"cmd\":\"event\",\"content\":\"%s\",\"time\":\"%s\"}\n",
                       ev_content, ev_time);
        }
        memcpy(pkt_buf + pkt_len, event_buf, (size_t)n);
        pkt_len += (uint32_t)n;
        first_of_packet = 0;
      }

      /* 发送剩余事件 */
      if (pkt_len > 0)
      {
        UART_SendData(&UART_ESP8266, (uint8_t *)pkt_buf, (uint16_t)pkt_len);
        ESP8266_WaitForResponse("OK", 6000);
      }

      LOG_INFO("Event query: sent %lu events", (unsigned long)total);
    }
  }
  else if (data[5] == 's' && data[6] == 'e' && data[7] == 't')
  {
    /* 解析 set.UpTime(N) 设置数据更新间隔(秒) */
    if (data[9] == 'U' && data[10] == 'p' && data[11] == 'T' &&
        data[12] == 'i' && data[13] == 'm' && data[14] == 'e')
    {
      /* 查找 '(' 后的数字 */
      char *p = strchr((char *)data + 15, '(');
      if (p != NULL)
      {
        int val = atoi(p + 1);
        if (val > 0)
        {
          g_config.update_interval = val;
          LOG_INFO("Update interval set to %d s", val);
          UART_SendString(&UART_ESP8266, (uint8_t *)"mqtt:{\"cmd\":\"OK\"}");
          Storage_Save();
        }
        else
        {
          LOG_INFO("Invalid UpTime value: %d", val);
        }
      }
    }
    else if (data[9] == 'T' && data[10] == 'H' && data[11] == 'R')
    {
      /* 解析 set.THR(temp_L, temp_H, temp_fire, smoke_threshold) */
      char *p = strchr((char *)data + 12, '(');
      if (p != NULL)
      {
        float t_l, t_h, t_f;
        int gas;
        if (sscanf(p + 1, "%f,%f,%f,%d", &t_l, &t_h, &t_f, &gas) == 4)
        {
          g_config.temp_L = t_l;
          g_config.temp_H = t_h;
          g_config.temp_fire = t_f;
          g_config.smoke_threshold = gas;
          LOG_INFO("THR set: temp_L=%.1f temp_H=%.1f temp_fire=%.1f gas_H=%d",
                   t_l, t_h, t_f, gas);
          UART_SendString(&UART_ESP8266, (uint8_t *)"mqtt:{\"cmd\":\"OK\"}");
          Storage_Save();
        }
        else
        {
          LOG_INFO("THR set: parse failed");
        }
      }
    }
    else if (data[9] == 'S' && data[10] == 'M' && data[11] == 'S' &&
             data[12] == '.' && data[13] == 't' && data[14] == 'e' &&
             data[15] == 's' && data[16] == 't')
    {
      /* 解析 set.SMS.test 发送测试短信到 g_config.telephone_send */
      uint8_t ret = ML307C_SendSMS(g_config.telephone_send, "测试短信 from RA8P1");
      if (ret == 0)
      {
        LOG_INFO("SMS test sent to %s", g_config.telephone_send);
        // UART_SendString(&UART_ESP8266, (uint8_t *)"mqtt:{\"cmd\":\"OK\"}");
      }
      else
      {
        LOG_INFO("SMS test failed: %d", ret);
      }
    }
    else if (data[9] == 'S' && data[10] == 'M' && data[11] == 'S')
    {
      /* 解析 set.SMS(phone) 设置短信接收号码 */
      char *p = strchr((char *)data + 12, '(');
      if (p != NULL)
      {
        char phone[16] = {0};
        /* 提取括号内到 ')' 或字符串尾的号码 */
        size_t i = 0;
        p++;
        while (*p != ')' && *p != '\0' && *p != '\n' && *p != '\r' && i < sizeof(phone) - 1)
        {
          phone[i++] = *p++;
        }
        phone[i] = '\0';
        if (i > 0)
        {
          strncpy(g_config.telephone_send, phone, sizeof(g_config.telephone_send) - 1);
          g_config.telephone_send[sizeof(g_config.telephone_send) - 1] = '\0';
          LOG_INFO("SMS set: phone=%s", g_config.telephone_send);
          UART_SendString(&UART_ESP8266, (uint8_t *)"mqtt:{\"cmd\":\"OK\"}");
          Storage_Save();
        }
        else
        {
          LOG_INFO("SMS set: empty phone");
        }
      }
    }
    else if (data[9] == 'c' && data[10] == 'l' && data[11] == 'e' &&
             data[12] == 'a' && data[13] == 'n')
    {
      /* set.clean: 清空所有存储的事件 */
      if (Storage_EventClear() == 0)
      {
        LOG_INFO("Events cleared by set.clean");
        UART_SendString(&UART_ESP8266, (uint8_t *)"mqtt:{\"cmd\":\"OK\"}");
      }
      else
      {
        LOG_INFO("Event clear failed");
      }
    }
    else if (data[9] == 'A' && data[10] == 'l' && data[11] == 'a' &&
             data[12] == 'r' && data[13] == 'm' && data[14] == '_' &&
             data[15] == 'F' && data[16] == 'l' && data[17] == 'a' &&
             data[18] == 'g' && data[19] == '_' && data[20] == 'B' &&
             data[21] == 'y' && data[22] == '_' && data[23] == 'S' &&
             data[24] == 'o' && data[25] == 'u' && data[26] == 'n' &&
             data[27] == 'd')
    {
      /* 解析 set.Alarm_Flag_By_Sound(N) 设置系统声音报警开关 */
      char *p = strchr((char *)data + 28, '(');
      if (p != NULL)
      {
        int val = atoi(p + 1);
        g_data.Is_System_Alarm_Flag_By_Sound = (val != 0) ? 1 : 0;
        LOG_INFO("Alarm_Flag_By_Sound set to %d", g_data.Is_System_Alarm_Flag_By_Sound);
        UART_SendString(&UART_ESP8266, (uint8_t *)"mqtt:{\"cmd\":\"OK\"}");
      }
    }
    else if (data[9] == 'm' && data[10] == 'e' && data[11] == 's' &&
             data[12] == 's' && data[13] == 'a' && data[14] == 'g' &&
             data[15] == 'e')
    {
      /* 解析 set.message(内容) 通过 TTS 朗读, 前缀 "收到消息："
       * 中文内容为 UTF-8 编码, 提取括号内到 ')' 的内容
       * 同时通过 HMI 显示原始数据 */
      char *p_start = strchr((char *)data + 16, '(');
      if (p_start != NULL)
      {
        p_start++;
        char *p_end = strchr(p_start, ')');
        size_t msg_len;
        if (p_end != NULL)
        {
          msg_len = (size_t)(p_end - p_start);
        }
        else
        {
          msg_len = strlen(p_start);
        }
        /* TTS 单帧最大 253 字节, 减去前缀 "收到消息："(UTF-8 15字节) */
        if (msg_len > 0 && msg_len <= (253 - 15))
        {
          static char tts_buf[253];
          memcpy(tts_buf, "收到消息：", 15);
          memcpy(tts_buf + 15, p_start, msg_len);
          tts_buf[15 + msg_len] = '\0';
          TTS_SendData_UTF8(tts_buf);
          HMI_Print(&HMI_Message, "%.*s", (int)msg_len, p_start);
          LOG_INFO("TTS message: %s", tts_buf);
          UART_SendString(&UART_ESP8266, (uint8_t *)"mqtt:{\"cmd\":\"OK\"}");
        }
        else
        {
          LOG_INFO("Message length invalid: %u", (unsigned)msg_len);
        }
      }
    }
  }
}

void ESP8266_Sensor_Update(void)
{
  static uint32_t last_time_sensor_update = 0;
  static uint32_t current_time_sensor_update = 0;
  current_time_sensor_update = SysTick_GetMsCounter();
  if (current_time_sensor_update - last_time_sensor_update >= g_config.update_interval * 1000)
  {
    last_time_sensor_update = current_time_sensor_update;

    // float roll, pitch;
    // int16_t accel_z;
    // MPU6050_ReadAngle(&roll, &pitch, &accel_z);
    // LOG_INFO("roll: %.2f, pitch: %.2f, accel_z: %d", roll, pitch, accel_z);

    g_data.gas = MQ2_ReadPPM();
    g_data.light = BH1750_ReadLight();
    AHT20_Read(&g_data.temp, &g_data.humidity);
    // LOG_INFO("temp: %.1f, hum: %.1f, ppm: %.1f, light: %.0f", temp, hum, ppm, light);
    ESP8266_SendEnvData(g_data.temp, g_data.humidity, g_data.light, g_data.gas);
    if (g_data.temp < g_config.temp_L || g_data.temp > g_config.temp_H)
    {
      g_temp_outside_flag = 1;
    }
    if (g_data.gas > g_config.smoke_threshold)
    {
      if (g_data.temp >= g_config.temp_fire)
      {
        g_fire_flag = 1;
        g_temp_outside_flag = 0;
      }
      else
      {
        g_gas_leak_flag = 1;
      }
    }
    if (g_data.light > 1000.0)
    {
      g_light_high_flag = 1;
      LED_Off(&LED2);
    }
  }
}