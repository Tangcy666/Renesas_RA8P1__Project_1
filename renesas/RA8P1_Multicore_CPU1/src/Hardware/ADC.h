#ifndef ADC_H
#define ADC_H

#include "../Software/logging.h"
#include "hal_data.h"

// 初始化ADC模块
void ADC_Init(void);

// 软件触发ADC采样，等待完成并返回结果
uint16_t ADC_Read(adc_channel_t channel);

// 多次采样取平均值
uint16_t ADC_ReadAverage(adc_channel_t channel, uint8_t count);

#endif /* ADC_H */
