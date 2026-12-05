#ifndef INMP441_I2S_H
#define INMP441_I2S_H
#include "hal_data.h"
#include "Software/log_mel.h"
#define INMP441_I2S_BUFFER_NUM 160 // 每次采集点数 (10ms @16kHz)
#define INMP441_I2S_BUFFER_SIZE INMP441_I2S_BUFFER_NUM * 2


extern float g_feature_3[LOGMEL_FRAME_COUNT * LOGMEL_MEL_BINS * 3];
extern volatile uint8_t g_feature_3_flag;

extern int8_t g_feature_1[LOGMEL_FRAME_COUNT * LOGMEL_MEL_BINS];





/* 初始化 I2S + DTC */
uint8_t INMP441_I2S_Init(void);

/* 手动启动一次采集 (通常仅 Init 后或 Stop 后需要) */
uint8_t INMP441_I2S_Start(void);
uint8_t INMP441_I2S_Stop(void);

/* 是否有缓冲区填满待取 */
uint8_t INMP441_I2S_IsRxFull(void);

/* 取出填满的缓冲区指针 (同时清除标志), 返回 NULL 表示无新数据
 * 主循环处理此缓冲区期间, DMA 正在写入另一个缓冲区, 互不干扰
 * 处理必须在下一帧到来前完成 (10ms @16kHz), 否则丢帧 */
uint32_t *INMP441_I2S_GetFullBuffer(void);

int32_t convert24bitTo32bit(const uint8_t pcm24[3]);

int16_t pcm24_to_pcm16(uint32_t in_pcm24);

/* 初始化音频处理模块 (GCC-PHAT, g_data 环形缓冲, Log-Mel) */
void i2s_audio_data_handler_init(void);

/* I2S 回调中调用: 处理刚填满的音频数据 (GCC-PHAT + Log-Mel) */
void i2s_audio_data_handler(void);

uint8_t i2s_audio_data_get_feature_1_flag(void);

#endif // INMP441_I2S_H
