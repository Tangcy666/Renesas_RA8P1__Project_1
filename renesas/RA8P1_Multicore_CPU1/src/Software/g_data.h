#ifndef G_DATA_H
#define G_DATA_H
#include <string.h>
#include "hal_data.h"

#define SAMPLE_RATE 1
#define SAMPLE_NUM 8

typedef struct
{
  int update_interval;     // 更新间隔, 单位: 秒
  int smoke_threshold;     // 烟雾触发上限 (gas_H), 单位: PPM
  float temp_L;            // 温度下限, 单位: ℃
  float temp_H;            // 温度上限, 单位: ℃
  float temp_fire;         // 火警温度下限, 单位: ℃
  char telephone_send[14]; // 发送短信的电话号码

} Config_t;

typedef struct
{
  char time[10];
  float temp;
  float humidity;
  float gas;
  float light;
  char system_status[60];
  volatile uint8_t Is_System_Alarm_Flag_By_Sound; // 系统是否报警通过声音, 0: 不报警, 1: 报警
} G_Data_t;

extern G_Data_t g_data;

extern Config_t g_config;

void G_Data_Init(void);

#endif /* G_DATA_H */