#ifndef HMI_H
#define HMI_H
#include "string.h"
#include "stdio.h"
#include "uart.h"
#include <stdarg.h>
#include "../Software/g_data.h"

typedef struct
{
  char id[10];
} HMI_String_t;

extern HMI_String_t HMI_Time;
extern HMI_String_t HMI_System_Status;
extern HMI_String_t HMI_Message;


void HMI_Init(void);

void HMI_Update(void);
void HMI_SetDim(uint8_t dim);
int8_t HMI_SendString(HMI_String_t *HMI_String, char *str);
void HMI_Print(HMI_String_t *HMI_String, const char *format, ...);

int8_t HMI_ReceiveHandle(uint8_t *RxData);

#endif
