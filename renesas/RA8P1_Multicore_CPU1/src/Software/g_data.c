#include "g_data.h"

G_Data_t g_data = {0};

Config_t g_config = {0};

void G_Data_Init(void)
{
  g_config.update_interval = 2;
  g_config.smoke_threshold = 300;                 // 默认烟雾触发上限 300 PPM
  g_config.temp_L = 20.0f;                        // 默认温度下限 20 ℃
  g_config.temp_H = 40.0f;                        // 默认温度上限 40 ℃
  g_config.temp_fire = 50.0f;                     // 默认火警温度下限 50 ℃
  strcpy(g_config.telephone_send, "13100000000"); // 默认发送短信的电话号码为13100000000

  g_data.Is_System_Alarm_Flag_By_Sound = 1; // 默认系统报警
  strcpy(g_data.time, "--:--");
  strcpy(g_data.system_status, "正常 ");
  g_data.temp = 25.0f;
  g_data.humidity = 50.0f;
  g_data.gas = 0.0f;
  g_data.light = 0.0f;
}
