#ifndef LOG_MEL_H
#define LOG_MEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "arm_math.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 固定特征规范:
 *   16 kHz 单声道
 *   30 ms = 480 点分析帧 (由外部 g_data 环形缓冲提供)
 *   10 ms = 160 点帧移 (每推入 160 点产生一帧)
 *   512 点实数 FFT (480 点周期 Hann 后尾部补零)
 *   40 路 Slaney Mel, 20 Hz ~ 7600 Hz, Slaney 面积归一化
 *   自然对数 ln(E + 1e-6)
 *   98 x 40 环形特征窗口, 布局为 [time][mel]
 *
 * 注意: 本模块不再维护内部音频环形缓冲, 由调用方 (g_data.c) 提供 480 点帧
 */
#define LOGMEL_SAMPLE_RATE          (16000U)
#define LOGMEL_CLIP_SAMPLES         (16000U)
#define LOGMEL_FRAME_LENGTH         (480U)
#define LOGMEL_HOP_LENGTH           (160U)
#define LOGMEL_FFT_LENGTH           (512U)
#define LOGMEL_FFT_BINS             (LOGMEL_FFT_LENGTH / 2U + 1U)
#define LOGMEL_MEL_BINS             (40U)
#define LOGMEL_FRAME_COUNT          (98U)
#define LOGMEL_FEATURE_ELEMENTS     (LOGMEL_FRAME_COUNT * LOGMEL_MEL_BINS)

#define LOGMEL_FMIN_HZ              (20.0f)
#define LOGMEL_FMAX_HZ              (7600.0f)
#define LOGMEL_EPSILON              (1.0e-6f)

typedef enum
{
    LOGMEL_OK = 0,
    LOGMEL_ERROR_NULL,
    LOGMEL_ERROR_CONFIG,
    LOGMEL_ERROR_FFT_INIT,
    LOGMEL_ERROR_BUFFER_TOO_SMALL,
    LOGMEL_ERROR_NOT_READY,
    LOGMEL_ERROR_NORMALIZATION,
    LOGMEL_ERROR_QUANTIZATION
} logmel_status_t;

typedef struct
{
    arm_rfft_fast_instance_f32 rfft;

    /* 初始化后不再变化的系数 */
    float32_t hann[LOGMEL_FRAME_LENGTH];
    float32_t mel_filterbank[LOGMEL_MEL_BINS][LOGMEL_FFT_BINS];

    /* FFT 工作区, arm_rfft_fast_f32 会修改 fft_input */
    float32_t fft_input[LOGMEL_FFT_LENGTH];
    float32_t fft_output[LOGMEL_FFT_LENGTH];
    float32_t power[LOGMEL_FFT_BINS];

    /* 保存原始 Log-Mel, 按 [time][mel] 的环形帧缓存组织 */
    float32_t feature_ring[LOGMEL_FRAME_COUNT][LOGMEL_MEL_BINS];
    uint16_t feature_write;
    uint16_t feature_count;
    uint32_t total_feature_frames;

    /* 满 98 帧标志: 每积累 98 帧置位, 由 PollWindowReady 清除 */
    bool window_ready_flag;

    /* 可选: 训练集导出的每个 Mel 频带均值和标准差倒数 */
    float32_t norm_mean[LOGMEL_MEL_BINS];
    float32_t norm_inv_std[LOGMEL_MEL_BINS];
    bool normalization_enabled;

    bool initialized;
} logmel_context_t;

/* 初始化 FFT、周期 Hann 和 Slaney Mel 矩阵。上下文应定义为 static/global */
logmel_status_t LogMel_Init(logmel_context_t *ctx);

/* 清空特征窗口, 但保留 FFT/窗函数/Mel 系数及归一化参数 */
void LogMel_ResetStream(logmel_context_t *ctx);

/* 设置每个 Mel 频带的训练集 mean/std。std 必须全部大于 0 */
logmel_status_t LogMel_SetNormalization(logmel_context_t *ctx,
                                        const float32_t mean[LOGMEL_MEL_BINS],
                                        const float32_t std[LOGMEL_MEL_BINS]);

void LogMel_DisableNormalization(logmel_context_t *ctx);

/*
 * 直接处理一帧 480 点 float PCM, 产生一帧 40 维 Log-Mel 并存入特征环形窗口
 * frame: 长度 LOGMEL_FRAME_LENGTH (480) 的 float 输入, 推荐范围 [-1, 1)
 * 返回 1 表示产生了一帧新特征, 0 表示失败
 * 调用方应每 160 点 (HOP_LENGTH) 调用一次, 帧数据由 g_data 提供
 */
size_t LogMel_ProcessFrame(logmel_context_t *ctx,
                           const float32_t frame[LOGMEL_FRAME_LENGTH]);

/* 最近 1 秒的 98 帧是否已经就绪 */
bool LogMel_WindowReady(const logmel_context_t *ctx);

/* 轮询满 98 帧标志: 返回 true 表示自上次轮询后新积满 98 帧, 同时清除标志
 * 每 98 帧触发一次, 适合周期性提取特征窗口 */
bool LogMel_PollWindowReady(logmel_context_t *ctx);

/*
 * 复制最近 98 x 40 到 dst, 时间从旧到新, 布局 [time][mel]
 * normalized=true 时应用 SetNormalization() 设置的参数; 未启用时保持原值
 */
logmel_status_t LogMel_CopyWindowF32(const logmel_context_t *ctx,
                                     float32_t *dst,
                                     size_t dst_elements,
                                     bool normalized);

/*
 * 直接生成 INT8 模型输入: q = round_away_from_zero(x / scale) + zero_point
 * 默认会应用归一化参数 (如果已启用)
 */
logmel_status_t LogMel_CopyWindowInt8(const logmel_context_t *ctx,
                                      int8_t *dst,
                                      size_t dst_elements,
                                      float32_t scale,
                                      int32_t zero_point);

/* 取得最近生成的一帧原始 Log-Mel, 仅用于调试; 下一帧到来后内容可能改变 */
const float32_t *LogMel_GetLatestRawFrame(const logmel_context_t *ctx);


int LogMel_SelfTest(void);

#ifdef __cplusplus
}
#endif

#endif /* LOG_MEL_H */
