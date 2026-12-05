#include "GPT.h"
#include "mpu6050.h"
#include "../Software/logging.h"
#include "KEY.h"

extern volatile uint8_t g_motion_detected_flag;
extern volatile uint8_t g_buzzer_on_flag;
extern volatile uint8_t g_SOS_flag;

void GPT_Init(void)
{
  R_GPT_Open(&g_timer3_10ms_ctrl, &g_timer3_10ms_cfg);
  R_GPT_Start(&g_timer3_10ms_ctrl);
}

void g_timer3_10ms_callback(timer_callback_args_t *p_args)
{
  static uint32_t counter_1 = 0;
  static uint32_t counter_2 = 0;
  counter_1++;
  counter_2++;
  /* 定时器100Hz(10ms), MPU6050_MotionDetect_Check要求20Hz(50ms), 每5次调用一次 */
  if (g_init_motion_detect_flag && (counter_1 % 5U == 0U))
  {
    // float roll, pitch;
    // int16_t accel_z;
    // MPU6050_ReadAngle(&roll, &pitch, &accel_z);
    // LOG_INFO("roll: %.2f, pitch: %.2f, accel_z: %d", roll, pitch, accel_z);
    static uint8_t fall_count = 0;
    if (g_buzzer_on_flag == 0 && MPU6050_MotionDetect_Check())
    {
      fall_count++;
      if (fall_count > 25)
      {
        g_motion_detected_flag = 1;
      }
    }
    else
    {
      fall_count = 0;
    }
  }
  if (counter_2 % 10U == 0U && g_buzzer_on_flag == 1)
  {
    Buzzer_On_Loop();
  }
  if (KEY_ReadPA07() == 0)
  {
    g_SOS_flag = 1;
    g_buzzer_on_flag = 1;
  }
}