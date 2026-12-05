#ifndef LED_H_
#define LED_H_

#include "hal_data.h"

typedef struct
{
  ioport_ctrl_t *const p_ctrl; // pointer to the ioport control structure
  bsp_io_port_pin_t pin;       // pin number
  uint8_t state;               // 0:off, 1:on
} LED_Instance_t;

extern LED_Instance_t LED1;
extern LED_Instance_t LED2;



void LED_On(LED_Instance_t *p_LED_Instance);
void LED_Off(LED_Instance_t *p_LED_Instance);
void LED_Toggle(LED_Instance_t *p_LED_Instance);

#endif /* LED_H_ */