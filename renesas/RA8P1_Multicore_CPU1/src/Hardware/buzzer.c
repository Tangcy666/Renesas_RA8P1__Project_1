#include "buzzer.h"

#include "SysTick.h"

// volatile uint8_t g_buzzer_on_flag = 0;
extern volatile uint8_t g_buzzer_on_flag;

void Buzzer_Off(void)
{
  R_IOPORT_PinWrite(&g_ioport_ctrl, BSP_IO_PORT_11_PIN_04, BSP_IO_LEVEL_LOW);
}
void Buzzer_On(void)
{
  R_IOPORT_PinWrite(&g_ioport_ctrl, BSP_IO_PORT_11_PIN_04, BSP_IO_LEVEL_HIGH);
}

#define BUZZER_ON_TIME_MS 300
#define BUZZER_COUNT 4

void Buzzer_On_Loop(void)
{

  static uint32_t count = BUZZER_COUNT;
  uint32_t current_time_buzzer_on = SysTick_GetMsCounter();
  static uint32_t start_time_buzzer_on = 0;
  static uint8_t buzzer_state = 0;
  if (current_time_buzzer_on - start_time_buzzer_on >= BUZZER_ON_TIME_MS)
  {
    R_IPC_MessageSend(&g_ipc1_ctrl, IPC_EVENT_Buzzer_On);
    start_time_buzzer_on = current_time_buzzer_on;
    if (buzzer_state == 0)
    {
      buzzer_state = 1;
      Buzzer_On();
    }
    else
    {
      buzzer_state = 0;
      Buzzer_Off();
    }
    count--;
    if (count <= 0)
    {
      count = BUZZER_COUNT;
      Buzzer_Off();
      R_BSP_SoftwareDelay(5, BSP_DELAY_UNITS_MILLISECONDS);
      g_buzzer_on_flag = 0;
    }
  }
}