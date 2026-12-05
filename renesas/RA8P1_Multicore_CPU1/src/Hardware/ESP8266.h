#ifndef __ESP8266_H__
#define __ESP8266_H__

#include "../Software/logging.h"
#include "../Software/shared_data.h"

/* 发送JPEG图像数据(分帧, 每帧最大3.5KB, JSON格式通过UART_ESP8266发送)
 * 每帧格式: mqtt:{"cmd":"jpeg","frame_index":N,"frame_total":M,"frame_len":L,"data_len_total":T,"content":"十六进制","time":"YYYYMMDD HH:MM:SS"}
 * data: JPEG数据指针
 * data_len: 数据总长度(字节)
 * timestamp: JPEG结构体中的时间戳字符串 "YYYYMMDD HH:MM:SS"
 * 返回: 0-成功, 1-失败
 */
uint8_t ESP8266_SendJPEG(const uint8_t *data, uint32_t data_len, const char *timestamp);

/* 发送环境数据(温湿度/光照/气体浓度)
 * 格式: mqtt:{"cmd":"env","temp":26.6,"humi":65.5,"light":100,"gas":30}
 * temp: 温度(℃), humi: 湿度(%RH), light: 光照(lux), gas: 气体浓度(PPM)
 * 返回: 0-成功, 1-失败
 */
uint8_t ESP8266_SendEnvData(float temp, float humi, float light, float gas);

/* 发送事件数据
 * 格式: mqtt:{"cmd":"event","content":"alarm","time":"YYYYMMDD HH:MM:SS"}
 * content: 事件内容字符串(如 "alarm")
 * 返回: 0-成功, 1-失败
 */
uint8_t ESP8266_SendEvent(const char *content);

/* 接收数据处理函数 */
void ESP8266_ReceiveData_Handler(uint8_t *data);

/* 更新传感器数据 */
void ESP8266_Sensor_Update(void);



#endif /* __ESP8266_H__ */
