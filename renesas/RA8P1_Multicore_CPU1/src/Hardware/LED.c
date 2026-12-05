#include "LED.h"

LED_Instance_t LED1 = {&g_ioport_ctrl, BSP_IO_PORT_01_PIN_10, 0};
LED_Instance_t LED2 = {&g_ioport_ctrl, BSP_IO_PORT_11_PIN_01, 0};




void LED_Off(LED_Instance_t *p_LED_Instance)
{
  p_LED_Instance->state = 0;
  if (p_LED_Instance == &LED1)
  {
    R_IOPORT_PinWrite(p_LED_Instance->p_ctrl, p_LED_Instance->pin, BSP_IO_LEVEL_HIGH);
  }
  else if (p_LED_Instance == &LED2)
  {
    R_IOPORT_PinWrite(p_LED_Instance->p_ctrl, p_LED_Instance->pin, BSP_IO_LEVEL_LOW);
  }
}
void LED_On(LED_Instance_t *p_LED_Instance)
{
  p_LED_Instance->state = 1;
  if (p_LED_Instance == &LED1)
  {
    R_IOPORT_PinWrite(p_LED_Instance->p_ctrl, p_LED_Instance->pin, BSP_IO_LEVEL_LOW);
  }
  else if (p_LED_Instance == &LED2)
  {
    R_IOPORT_PinWrite(p_LED_Instance->p_ctrl, p_LED_Instance->pin, BSP_IO_LEVEL_HIGH);
  }
}

void LED_Toggle(LED_Instance_t *p_LED_Instance)
{
  if (p_LED_Instance->state == 1)
  {
    p_LED_Instance->state = 0;
    LED_Off(p_LED_Instance);
  }
  else
  {
    p_LED_Instance->state = 1;
    LED_On(p_LED_Instance);
  }
}