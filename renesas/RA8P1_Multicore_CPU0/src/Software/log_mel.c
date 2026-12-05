/* log_mel.c
 * Log-Mel 特征提取, 参考自 example/log_mel.c
 *
 * 处理流程 (每帧 480 点, 由外部 g_data 环形缓冲提供):
 *   1) 每帧减均值
 *   2) 480 点周期 Hann 窗
 *   3) 尾部补零到 512 点
 *   4) CMSIS 512 点实数 FFT (arm_rfft_fast_f32)
 *   5) 功率谱 Re^2 + Im^2
 *   6) 40 路 Slaney Mel 滤波器 (面积归一化)
 *   7) ln(E + 1e-6)
 *   8) 98 x 40 环形特征窗口
 *   9) mean/std 标准化 (可选)
 *
 * 注意: 本模块不再维护内部音频环形缓冲, 由调用方 (g_data.c) 提供 480 点帧
 */

#include "log_mel.h"

#include <limits.h>
#include <math.h>
#include <string.h>

#define LOGMEL_PI_F                 (3.14159265358979323846f)
#define LOGMEL_SLANEY_F_SP          (200.0f / 3.0f)
#define LOGMEL_SLANEY_MIN_LOG_HZ    (1000.0f)
#define LOGMEL_SLANEY_MIN_LOG_MEL   (15.0f)
#define LOGMEL_SLANEY_LOGSTEP       (0.06875177742094912f) /* ln(6.4) / 27 */

/* ====== Slaney Mel 标度转换 ====== */
static float32_t logmel_hz_to_mel_slaney(float32_t hz)
{
    if (hz < LOGMEL_SLANEY_MIN_LOG_HZ)
    {
        return hz / LOGMEL_SLANEY_F_SP;
    }

    return LOGMEL_SLANEY_MIN_LOG_MEL
         + logf(hz / LOGMEL_SLANEY_MIN_LOG_HZ) / LOGMEL_SLANEY_LOGSTEP;
}

static float32_t logmel_mel_to_hz_slaney(float32_t mel)
{
    if (mel < LOGMEL_SLANEY_MIN_LOG_MEL)
    {
        return LOGMEL_SLANEY_F_SP * mel;
    }

    return LOGMEL_SLANEY_MIN_LOG_HZ
         * expf(LOGMEL_SLANEY_LOGSTEP * (mel - LOGMEL_SLANEY_MIN_LOG_MEL));
}

/* ====== 周期 Hann 窗 (与 librosa "hann" 周期版本一致) ====== */
/* w[n] = 0.5 - 0.5 * cos(2*pi*n / N), N = FRAME_LENGTH (非 N-1) */
static void logmel_build_periodic_hann(logmel_context_t *ctx)
{
    const float32_t n_inv = 1.0f / (float32_t)LOGMEL_FRAME_LENGTH;

    for (uint32_t n = 0U; n < LOGMEL_FRAME_LENGTH; ++n)
    {
        const float32_t phase = 2.0f * LOGMEL_PI_F * (float32_t)n * n_inv;
        ctx->hann[n] = 0.5f - 0.5f * cosf(phase);
    }
}

/* ====== 构建 Slaney Mel 滤波器组 (40 路, 面积归一化) ====== */
static logmel_status_t logmel_build_slaney_filterbank(logmel_context_t *ctx)
{
    float32_t mel_points[LOGMEL_MEL_BINS + 2U];
    float32_t hz_points[LOGMEL_MEL_BINS + 2U];

    if ((LOGMEL_FMIN_HZ < 0.0f)
        || (LOGMEL_FMAX_HZ <= LOGMEL_FMIN_HZ)
        || (LOGMEL_FMAX_HZ > ((float32_t)LOGMEL_SAMPLE_RATE * 0.5f)))
    {
        return LOGMEL_ERROR_CONFIG;
    }

    const float32_t mel_min = logmel_hz_to_mel_slaney(LOGMEL_FMIN_HZ);
    const float32_t mel_max = logmel_hz_to_mel_slaney(LOGMEL_FMAX_HZ);
    const float32_t mel_step = (mel_max - mel_min) / (float32_t)(LOGMEL_MEL_BINS + 1U);

    for (uint32_t i = 0U; i < LOGMEL_MEL_BINS + 2U; ++i)
    {
        mel_points[i] = mel_min + mel_step * (float32_t)i;
        hz_points[i] = logmel_mel_to_hz_slaney(mel_points[i]);
    }

    memset(ctx->mel_filterbank, 0, sizeof(ctx->mel_filterbank));

    for (uint32_t m = 0U; m < LOGMEL_MEL_BINS; ++m)
    {
        const float32_t left = hz_points[m];
        const float32_t center = hz_points[m + 1U];
        const float32_t right = hz_points[m + 2U];
        const float32_t lower_width = center - left;
        const float32_t upper_width = right - center;
        const float32_t area_norm = 2.0f / (right - left);

        if ((lower_width <= 0.0f) || (upper_width <= 0.0f))
        {
            return LOGMEL_ERROR_CONFIG;
        }

        for (uint32_t k = 0U; k < LOGMEL_FFT_BINS; ++k)
        {
            const float32_t hz = ((float32_t)LOGMEL_SAMPLE_RATE * (float32_t)k)
                               / (float32_t)LOGMEL_FFT_LENGTH;
            const float32_t lower = (hz - left) / lower_width;
            const float32_t upper = (right - hz) / upper_width;
            float32_t weight = fminf(lower, upper);

            if (weight < 0.0f)
            {
                weight = 0.0f;
            }

            /* 与 librosa norm="slaney" 相同的近似常能量归一化 */
            ctx->mel_filterbank[m][k] = weight * area_norm;
        }
    }

    return LOGMEL_OK;
}

/* ====== 计算 257 点功率谱 Re^2 + Im^2 ====== */
/* CMSIS RFFT 输出布局: [Re(0), Re(N/2), Re(1), Im(1), Re(2), Im(2), ...] */
static void logmel_compute_power_spectrum(logmel_context_t *ctx)
{
    const float32_t dc = ctx->fft_output[0];
    const float32_t nyquist = ctx->fft_output[1];

    ctx->power[0] = dc * dc;

    for (uint32_t k = 1U; k < (LOGMEL_FFT_LENGTH / 2U); ++k)
    {
        const float32_t re = ctx->fft_output[2U * k];
        const float32_t im = ctx->fft_output[2U * k + 1U];
        ctx->power[k] = re * re + im * im;
    }

    ctx->power[LOGMEL_FFT_LENGTH / 2U] = nyquist * nyquist;
}

/* ====== 完整计算一帧 Log-Mel (40 维) ====== */
/* frame: 外部提供的 480 点 float 输入 */
static void logmel_compute_one_frame(logmel_context_t *ctx,
                                     const float32_t frame[LOGMEL_FRAME_LENGTH],
                                     float32_t out_logmel[LOGMEL_MEL_BINS])
{
    float32_t mean = 0.0f;

    /* 每帧减均值 */
    for (uint32_t i = 0U; i < LOGMEL_FRAME_LENGTH; ++i)
    {
        mean += frame[i];
    }
    mean /= (float32_t)LOGMEL_FRAME_LENGTH;

    /* 减均值后乘周期 Hann, 尾部补零到 512 点 */
    for (uint32_t i = 0U; i < LOGMEL_FRAME_LENGTH; ++i)
    {
        ctx->fft_input[i] = (frame[i] - mean) * ctx->hann[i];
    }
    for (uint32_t i = LOGMEL_FRAME_LENGTH; i < LOGMEL_FFT_LENGTH; ++i)
    {
        ctx->fft_input[i] = 0.0f;
    }

    /* CMSIS 512 点实数 FFT */
    arm_rfft_fast_f32(&ctx->rfft,
                      ctx->fft_input,
                      ctx->fft_output,
                      0U);

    /* 功率谱 */
    logmel_compute_power_spectrum(ctx);

    /* 40 路 Mel 滤波 + ln(E + 1e-6) */
    for (uint32_t m = 0U; m < LOGMEL_MEL_BINS; ++m)
    {
        float32_t energy = 0.0f;

        for (uint32_t k = 0U; k < LOGMEL_FFT_BINS; ++k)
        {
            energy += ctx->power[k] * ctx->mel_filterbank[m][k];
        }

        out_logmel[m] = logf(energy + LOGMEL_EPSILON);
    }
}

/* ====== 将一帧写入 98 x 40 环形特征窗口 ====== */
static void logmel_store_frame(logmel_context_t *ctx,
                               const float32_t frame[LOGMEL_MEL_BINS])
{
    memcpy(ctx->feature_ring[ctx->feature_write],
           frame,
           sizeof(ctx->feature_ring[ctx->feature_write]));

    ++ctx->feature_write;
    if (ctx->feature_write >= LOGMEL_FRAME_COUNT)
    {
        ctx->feature_write = 0U;
    }

    if (ctx->feature_count < LOGMEL_FRAME_COUNT)
    {
        ++ctx->feature_count;
    }

    ++ctx->total_feature_frames;

    /* 每积累 98 帧置位标志 (从第 98 帧起, 之后每 98 帧触发一次) */
    if ((ctx->total_feature_frames % LOGMEL_FRAME_COUNT) == 0U)
    {
        ctx->window_ready_flag = true;
    }
}

/* ====== mean/std 标准化 ====== */
static float32_t logmel_apply_normalization(const logmel_context_t *ctx,
                                            uint32_t mel_index,
                                            float32_t value)
{
    if (!ctx->normalization_enabled)
    {
        return value;
    }

    return (value - ctx->norm_mean[mel_index]) * ctx->norm_inv_std[mel_index];
}

/* ====== INT8 量化: q = round(x/scale) + zero_point, 饱和到 [-128, 127] ====== */
static int8_t logmel_quantize_int8(float32_t value,
                                   float32_t scale,
                                   int32_t zero_point)
{
    long q = lroundf(value / scale) + (long)zero_point;

    if (q > INT8_MAX)
    {
        q = INT8_MAX;
    }
    else if (q < INT8_MIN)
    {
        q = INT8_MIN;
    }

    return (int8_t)q;
}

/* ===================================================================== *
 *                          公共 API 实现
 * ===================================================================== */

logmel_status_t LogMel_Init(logmel_context_t *ctx)
{
    if (ctx == NULL)
    {
        return LOGMEL_ERROR_NULL;
    }

    memset(ctx, 0, sizeof(*ctx));

    if ((LOGMEL_FRAME_LENGTH > LOGMEL_FFT_LENGTH)
        || (LOGMEL_HOP_LENGTH == 0U))
    {
        return LOGMEL_ERROR_CONFIG;
    }

    if (arm_rfft_fast_init_f32(&ctx->rfft, LOGMEL_FFT_LENGTH) != ARM_MATH_SUCCESS)
    {
        return LOGMEL_ERROR_FFT_INIT;
    }

    logmel_build_periodic_hann(ctx);

    const logmel_status_t mel_status = logmel_build_slaney_filterbank(ctx);
    if (mel_status != LOGMEL_OK)
    {
        return mel_status;
    }

    for (uint32_t m = 0U; m < LOGMEL_MEL_BINS; ++m)
    {
        ctx->norm_mean[m] = 0.0f;
        ctx->norm_inv_std[m] = 1.0f;
    }

    ctx->initialized = true;
    LogMel_ResetStream(ctx);
    return LOGMEL_OK;
}

void LogMel_ResetStream(logmel_context_t *ctx)
{
    if ((ctx == NULL) || !ctx->initialized)
    {
        return;
    }

    memset(ctx->fft_input, 0, sizeof(ctx->fft_input));
    memset(ctx->fft_output, 0, sizeof(ctx->fft_output));
    memset(ctx->power, 0, sizeof(ctx->power));
    memset(ctx->feature_ring, 0, sizeof(ctx->feature_ring));

    ctx->feature_write = 0U;
    ctx->feature_count = 0U;
    ctx->total_feature_frames = 0U;
    ctx->window_ready_flag = false;
}

logmel_status_t LogMel_SetNormalization(logmel_context_t *ctx,
                                        const float32_t mean[LOGMEL_MEL_BINS],
                                        const float32_t std[LOGMEL_MEL_BINS])
{
    if ((ctx == NULL) || (mean == NULL) || (std == NULL))
    {
        return LOGMEL_ERROR_NULL;
    }
    if (!ctx->initialized)
    {
        return LOGMEL_ERROR_CONFIG;
    }

    for (uint32_t m = 0U; m < LOGMEL_MEL_BINS; ++m)
    {
        if (!isfinite(mean[m]) || !isfinite(std[m]) || (std[m] <= 0.0f))
        {
            return LOGMEL_ERROR_NORMALIZATION;
        }
    }

    for (uint32_t m = 0U; m < LOGMEL_MEL_BINS; ++m)
    {
        ctx->norm_mean[m] = mean[m];
        ctx->norm_inv_std[m] = 1.0f / std[m];
    }

    ctx->normalization_enabled = true;
    return LOGMEL_OK;
}

void LogMel_DisableNormalization(logmel_context_t *ctx)
{
    if (ctx != NULL)
    {
        ctx->normalization_enabled = false;
    }
}

size_t LogMel_ProcessFrame(logmel_context_t *ctx,
                           const float32_t frame[LOGMEL_FRAME_LENGTH])
{
    if ((ctx == NULL) || (frame == NULL) || !ctx->initialized)
    {
        return 0U;
    }

    float32_t logmel_out[LOGMEL_MEL_BINS];
    logmel_compute_one_frame(ctx, frame, logmel_out);
    logmel_store_frame(ctx, logmel_out);
    return 1U;
}

bool LogMel_WindowReady(const logmel_context_t *ctx)
{
    return (ctx != NULL)
        && ctx->initialized
        && (ctx->feature_count >= LOGMEL_FRAME_COUNT);
}

bool LogMel_PollWindowReady(logmel_context_t *ctx)
{
    if ((ctx == NULL) || !ctx->initialized)
    {
        return false;
    }

    /* 读取并清除标志 */
    bool ready = ctx->window_ready_flag;
    ctx->window_ready_flag = false;
    return ready;
}

logmel_status_t LogMel_CopyWindowF32(const logmel_context_t *ctx,
                                     float32_t *dst,
                                     size_t dst_elements,
                                     bool normalized)
{
    if ((ctx == NULL) || (dst == NULL))
    {
        return LOGMEL_ERROR_NULL;
    }
    if (dst_elements < LOGMEL_FEATURE_ELEMENTS)
    {
        return LOGMEL_ERROR_BUFFER_TOO_SMALL;
    }
    if (!LogMel_WindowReady(ctx))
    {
        return LOGMEL_ERROR_NOT_READY;
    }

    /* 窗口已满时 feature_write 正好指向最旧帧 */
    uint32_t source_time = ctx->feature_write;

    for (uint32_t t = 0U; t < LOGMEL_FRAME_COUNT; ++t)
    {
        for (uint32_t m = 0U; m < LOGMEL_MEL_BINS; ++m)
        {
            float32_t value = ctx->feature_ring[source_time][m];
            if (normalized)
            {
                value = logmel_apply_normalization(ctx, m, value);
            }
            dst[t * LOGMEL_MEL_BINS + m] = value;
        }

        ++source_time;
        if (source_time >= LOGMEL_FRAME_COUNT)
        {
            source_time = 0U;
        }
    }

    return LOGMEL_OK;
}

logmel_status_t LogMel_CopyWindowInt8(const logmel_context_t *ctx,
                                      int8_t *dst,
                                      size_t dst_elements,
                                      float32_t scale,
                                      int32_t zero_point)
{
    if ((ctx == NULL) || (dst == NULL))
    {
        return LOGMEL_ERROR_NULL;
    }
    if (dst_elements < LOGMEL_FEATURE_ELEMENTS)
    {
        return LOGMEL_ERROR_BUFFER_TOO_SMALL;
    }
    if (!LogMel_WindowReady(ctx))
    {
        return LOGMEL_ERROR_NOT_READY;
    }
    if (!isfinite(scale) || (scale <= 0.0f)
        || (zero_point < INT8_MIN) || (zero_point > INT8_MAX))
    {
        return LOGMEL_ERROR_QUANTIZATION;
    }

    uint32_t source_time = ctx->feature_write;

    for (uint32_t t = 0U; t < LOGMEL_FRAME_COUNT; ++t)
    {
        for (uint32_t m = 0U; m < LOGMEL_MEL_BINS; ++m)
        {
            const float32_t raw = ctx->feature_ring[source_time][m];
            const float32_t value = logmel_apply_normalization(ctx, m, raw);
            dst[t * LOGMEL_MEL_BINS + m] =
                logmel_quantize_int8(value, scale, zero_point);
        }

        ++source_time;
        if (source_time >= LOGMEL_FRAME_COUNT)
        {
            source_time = 0U;
        }
    }

    return LOGMEL_OK;
}

const float32_t *LogMel_GetLatestRawFrame(const logmel_context_t *ctx)
{
    if ((ctx == NULL) || !ctx->initialized || (ctx->feature_count == 0U))
    {
        return NULL;
    }

    const uint32_t latest = (ctx->feature_write == 0U)
                          ? (LOGMEL_FRAME_COUNT - 1U)
                          : (ctx->feature_write - 1U);
    return ctx->feature_ring[latest];
}




int LogMel_SelfTest(void)
{

}
