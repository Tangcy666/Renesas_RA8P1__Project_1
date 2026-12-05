#ifndef __BUZZER_H__
#define __BUZZER_H__
#include "hal_data.h"
#include "../Software/shared_data.h"

void Buzzer_Off(void);
void Buzzer_On(void);

extern volatile uint8_t g_buzzer_on_flag;
void Buzzer_On_Loop(void);

#endif