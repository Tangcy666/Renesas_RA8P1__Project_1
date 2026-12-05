#ifndef __MQ2_H__
#define __MQ2_H__

#include "../Software/logging.h"
#include "ADC.h"

/* 模块供电电压(V) */
#define MQ2_MODULE_VCC     5.0f
/* ADC参考电压(V) */
#define MQ2_ADC_VREF       3.3f
/* ADC分辨率(12位) */
#define MQ2_ADC_RES        4095.0f
/* 负载电阻RL(kΩ) */
#define MQ2_RL             10.0f
/* 采样次数(均值滤波) */
#define MQ2_SAMPLE_COUNT   30
/* MQ2使用的ADC通道 */
#define MQ2_ADC_CHANNEL    ADC_CHANNEL_0

/* 初始化MQ2(依赖ADC, 需先调用ADC_Init) */
void MQ2_Init(void);

/* 读取ADC原始值(均值滤波) */
uint16_t MQ2_ReadADC(void);

/* 读取ADC电压值(V) */
float MQ2_ReadVoltage(void);

/* 读取PPM值(首次调用自动校准R0) */
float MQ2_ReadPPM(void);

#endif /* __MQ2_H__ */
