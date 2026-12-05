/* gcc_phat.c
 * GCC-PHAT (Generalized Cross-Correlation with Phase Transform) 时延估计
 * 基于 CMSIS-DSP 的 RFFT (float32) 实现, 参考自 example/gcc_phat_cmsis.c
 *
 * 工作流程:
 *   1) 去除直流 + 静音检测
 *   2) 加 Hann 窗 + 零填充到 FFT_LEN
 *   3) 正向 RFFT
 *   4) 计算互功率谱 + PHAT 加权
 *   5) 逆 RFFT 得到互相关
 *   6) 在物理约束范围内搜索峰值
 *   7) 抛物线插值得到亚样本精度, 转换为秒
 */

#include "gcc_phat.h"
#include "logging.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "arm_math.h"
#include "arm_const_structs.h"

/* ====== 可配置参数 ====== */
#ifndef GCC_PHAT_Fs
#define GCC_PHAT_Fs 16000.0f /* 采样率 (Hz), 与 INMP441 I2S 配置一致 */
#endif

#ifndef GCC_PHAT_FRAME_LEN
#define GCC_PHAT_FRAME_LEN 480 /* 每帧样本数 (3 x 160) */
#endif

#ifndef GCC_PHAT_FFT_LEN
#define GCC_PHAT_FFT_LEN 512 /* FFT 长度, 2 的幂, >= FRAME_LEN */
#endif

#ifndef GCC_PHAT_EPS
#define GCC_PHAT_EPS 1e-6f /* PHAT 正则化器, 防止除零 */
#endif

/* 能量阈值: 帧均方能量低于此值视为静音, 跳过处理
 * 注意: 输入信号已归一化到 [-1, 1), 故阈值为浮点小数量级
 *   原 PCM16 阈值 2e4 对应归一化后 2e4 / 32768^2 ≈ 1.86e-5
 */
#ifndef GCC_PHAT_ENERGY_THRESHOLD
#define GCC_PHAT_ENERGY_THRESHOLD (2e-4f)
#endif

/* 置信度阈值: 互相关峰值过小 或 峰旁比过低 视为低置信度 */
#ifndef GCC_PHAT_MIN_PEAK_VALUE
#define GCC_PHAT_MIN_PEAK_VALUE (0.02f)   /* 互相关峰值最小值 */
#endif
#ifndef GCC_PHAT_MIN_PEAK_RATIO
#define GCC_PHAT_MIN_PEAK_RATIO (1.25f)   /* 峰旁比阈值 (峰值/次峰值) */
#endif

/* ====== 编译时完整性检查 ====== */
#if (GCC_PHAT_FFT_LEN & (GCC_PHAT_FFT_LEN - 1)) != 0
#error "GCC_PHAT_FFT_LEN must be a power of two"
#endif
#if GCC_PHAT_FFT_LEN < GCC_PHAT_FRAME_LEN
#error "GCC_PHAT_FFT_LEN must be >= GCC_PHAT_FRAME_LEN"
#endif

/* ====== 静态缓冲区 ====== */
/* 实数输入缓冲区 (零填充到 FFT_LEN) */
static float rbuf1[GCC_PHAT_FFT_LEN];
static float rbuf2[GCC_PHAT_FFT_LEN];

/* RFFT 输出 / 工作数组 (长度 FFT_LEN) */
static float fft_out1[GCC_PHAT_FFT_LEN];
static float fft_out2[GCC_PHAT_FFT_LEN];

/* 互功率谱 (复数交错, 符合 arm_rfft_fast 逆变换期望) */
static float cross_spec[GCC_PHAT_FFT_LEN];

/* 互相关 (时域实数样本) */
static float corr[GCC_PHAT_FFT_LEN];

/* Hann 窗 (长度 FRAME_LEN) */
static float hann_win[GCC_PHAT_FRAME_LEN];

/* CMSIS RFFT 实例 */
static arm_rfft_fast_instance_f32 rfft_inst;

/* 运行时参数 */
static int g_fft_len = GCC_PHAT_FFT_LEN;
static int g_frame_len = GCC_PHAT_FRAME_LEN;
static float g_fs = GCC_PHAT_Fs;
static int g_half; /* FFT_LEN / 2 */

/* 最近一次峰值置信度 (由 gcc_phat_process_frame 更新, gcc_phat_compute_angle 读取) */
static float g_peak_value = 0.0f;  /* 互相关主峰值 */
static float g_peak_ratio = 0.0f;  /* 峰旁比 (主峰/次峰) */

/* ====== 辅助函数: 初始化 Hann 窗 ====== */
static void init_hann(void)
{
  for (int n = 0; n < g_frame_len; ++n)
  {
    /* Hann: w[n] = 0.5 * (1 - cos(2*pi*n/(N-1))) */
    hann_win[n] = 0.5f * (1.0f - arm_cos_f32(2.0f * (float)PI * (float)n / (float)(g_frame_len - 1)));
  }
}

/* ====== 辅助函数: 去除均值并计算帧能量 ====== */
static float remove_mean_and_energy(const float *in, float *out, int N)
{
  float mean = 0.0f;
  for (int i = 0; i < N; ++i)
    mean += in[i];
  mean /= (float)N;

  float energy = 0.0f;
  for (int i = 0; i < N; ++i)
  {
    float v = in[i] - mean;
    out[i] = v;
    energy += v * v;
  }
  return energy / (float)N; /* 均方值 */
}

/* ====== 辅助函数: 在长度 N 的循环缓冲区中围绕索引 p 进行抛物线插值 ====== */
static float parabolic_interp_circular(const float *y, int p, int N)
{
  int pm = (p - 1 + N) % N;
  int pp = (p + 1) % N;
  float ym = y[pm];
  float y0 = y[p];
  float yp = y[pp];
  float denom = (ym - 2.0f * y0 + yp);
  if (fabsf(denom) < 1e-12f)
    return 0.0f;
  return 0.5f * (ym - yp) / denom;
}

/* ====== 公共初始化函数: 在启动时调用一次 ====== */
void gcc_phat_init(int fft_len, int frame_len, int fs)
{
  g_fft_len = fft_len;
  g_frame_len = frame_len;
  g_fs = (float)fs;
  g_half = g_fft_len / 2;

  /* 初始化 RFFT */
  arm_rfft_fast_init_f32(&rfft_inst, (uint16_t)g_fft_len);

  /* 初始化窗函数 */
  init_hann();

  /* 清空缓冲区 */
  memset(rbuf1, 0, sizeof(rbuf1));
  memset(rbuf2, 0, sizeof(rbuf2));
  memset(fft_out1, 0, sizeof(fft_out1));
  memset(fft_out2, 0, sizeof(fft_out2));
  memset(cross_spec, 0, sizeof(cross_spec));
  memset(corr, 0, sizeof(corr));
}

/* ====== 计算两路信号的时间延时 ====== */
float gcc_phat_process_frame(const float *sig1, const float *sig2)
{
  /* ==================== 步骤1: 去除直流分量 + 静音检测 ==================== */
  float energy1 = remove_mean_and_energy(sig1, rbuf1, g_frame_len);
  float energy2 = remove_mean_and_energy(sig2, rbuf2, g_frame_len);
  float frame_energy = (energy1 + energy2) * 0.5f;

  if (frame_energy < GCC_PHAT_ENERGY_THRESHOLD)
  {
    return 0.000512f; /* 静音帧返回 512ms */
  }

  /* ==================== 步骤2: 加 Hann 窗 + 零填充 ==================== */
  for (int i = 0; i < g_frame_len; ++i)
  {
    rbuf1[i] *= hann_win[i];
    rbuf2[i] *= hann_win[i];
  }
  for (int i = g_frame_len; i < g_fft_len; ++i)
  {
    rbuf1[i] = 0.0f;
    rbuf2[i] = 0.0f;
  }

  /* ==================== 步骤3: 正向实数 FFT ==================== */
  arm_rfft_fast_f32(&rfft_inst, rbuf1, fft_out1, 0);
  arm_rfft_fast_f32(&rfft_inst, rbuf2, fft_out2, 0);

  /* ==================== 步骤4: 计算互功率谱 + PHAT 加权 ==================== */
  /* CMSIS FFT 输出格式: [Re(0), Re(N/2), Re(1), Im(1), Re(2), Im(2), ..., Re(N/2-1), Im(N/2-1)] */
  /* DC 频点 (k=0, 索引0) 与 Nyquist 频点 (k=N/2, 索引1): 实部1, 虚部0 */
  cross_spec[0] = 1.0f;
  cross_spec[1] = 1.0f;

  /* 中间频点 (k=1 到 k=N/2-1) */
  for (int k = 1; k < g_half; ++k)
  {
    /* 从 FFT 输出中提取复数: 索引 2k 是 Re(k), 2k+1 是 Im(k) */
    float a_re = fft_out1[2 * k];
    float a_im = fft_out1[2 * k + 1];
    float b_re = fft_out2[2 * k];
    float b_im = fft_out2[2 * k + 1];

    /* 互功率谱: cross = FFT(sig1) * conj(FFT(sig2)) */
    float r_re = a_re * b_re + a_im * b_im;
    float r_im = a_im * b_re - a_re * b_im;

    /* PHAT 加权: 归一化到单位幅度 */
    float mag = sqrtf(r_re * r_re + r_im * r_im);
    float weight = 1.0f / (mag + GCC_PHAT_EPS);

    cross_spec[2 * k] = r_re * weight;
    cross_spec[2 * k + 1] = r_im * weight;
  }

  /* ==================== 步骤5: 逆 RFFT 得到互相关 ==================== */
  arm_rfft_fast_f32(&rfft_inst, cross_spec, corr, 1);
  /* 注意: CMSIS 逆 FFT 未做 N 倍缩放, 但峰值搜索不受影响 */

  /* ==================== 步骤6: 物理约束范围内的峰值搜索 ==================== */
  /* 根据麦克风间距计算最大合理偏移 (避免无效搜索) */
  float max_tau = 0.000256f;                     /* 最大理论延迟 (秒) */
  int max_shift = (int)ceilf(max_tau * g_fs);  /* 转换为样本数 */
  if (max_shift > g_half)
  {
    max_shift = g_half;
  }

  /* 搜索 [-max_shift, +max_shift] 范围内的峰值 */
  int best_idx = 0;
  int best_shift = 0;
  float best_val = -1e30f;
  for (int s = -max_shift; s <= max_shift; ++s)
  {
    /* 循环索引映射: 负偏移 s 对应索引 (s + FFT_LEN) % FFT_LEN */
    int idx = (s + g_fft_len) % g_fft_len;
    float val = corr[idx];
    if (val > best_val)
    {
      best_val = val;
      best_shift = s;
      best_idx = idx;
    }
  }

  /* 次峰搜索 (用于峰旁比置信度校验, 排除主峰 ±1 范围) */
  float second_val = 0.0f;
  for (int s = -max_shift; s <= max_shift; ++s)
  {
    if (abs(s - best_shift) <= 1)
      continue;
    int idx = (s + g_fft_len) % g_fft_len;
    float val = corr[idx];
    if (val > second_val)
      second_val = val;
  }

  /* 更新峰值置信度 (供 gcc_phat_compute_angle 校验) */
  g_peak_value = best_val;
  g_peak_ratio = best_val / fmaxf(second_val, GCC_PHAT_EPS);

  /* ==================== 步骤7: 亚样本插值 + 延迟计算 ==================== */
  float delta = parabolic_interp_circular(corr, best_idx, g_fft_len);

  /* 转换为有符号偏移 */
  int signed_shift = best_idx;
  if (signed_shift > g_half)
  {
    signed_shift -= g_fft_len; /* 超过一半的索引对应负延迟 */
  }
  float refined_shift = (float)signed_shift + delta;

  /* 最终时间延迟 (秒): tau = sig2 相对于 sig1 的延迟 */
  float tau = refined_shift / g_fs;

  return tau;
}

/* ====== 物理常量: 声速与麦克风间距 ====== */
#define GCC_PHAT_SOUND_SPEED  346.0f  /* 声速 (m/s, 25°C 空气) */
#define GCC_PHAT_MIC_DISTANCE 0.08f   /* 麦克风间距 (m, 8 cm) */

/* ====== 计算两路信号的入射角度 (度) ======
 * 内部直接调用 gcc_phat_process_frame 获取时延, 再由几何关系转换为角度。
 *
 * 几何模型 (远场平面波假设):
 *   - 两麦克风间距 d = 8 cm, 排列于 x 轴, 中点为原点
 *   - 声源位于远场, 入射方向与法线 (y 轴) 夹角为 theta
 *   - 路径差 Δl = d * sin(theta), 时延 tau = Δl / c
 *   故:  theta = arcsin( tau * c / d )
 *
 * 约定:
 *   - 0 延时 (tau=0) 对应 0 度 (声源正前方)
 *   - tau > 0 (sig1 领先 sig2) -> 声源偏向 sig1 一侧, 角度为正
 *   - 返回角度范围 [-90, 90] 度
 *   - 静音帧 / 低置信度帧返回 360 度 (调用方用 != 360.0f 判定有效性)
 *
 * 置信度校验 (参考 example/2.c):
 *   - 峰值大小: 互相关主峰过小则信号无明确主导时延
 *   - 峰旁比:   主峰/次峰比值过低则存在多径或干扰, 峰值不可靠
 */
float gcc_phat_compute_angle(const float *sig1, const float *sig2)
{
  /* 直接调用 gcc_phat_process_frame 计算时间延迟 (秒) */
  float tau = gcc_phat_process_frame(sig1, sig2);
  if (tau == 0.000512f)
  {
    return 360.0f; /* 静音帧返回 360 度 */
  }

  /* 峰值置信度校验: 峰值过小 或 峰旁比过低 -> 不可靠, 返回 360 度 */
  if (!isfinite(g_peak_value) ||
      g_peak_value < GCC_PHAT_MIN_PEAK_VALUE ||
      g_peak_ratio < GCC_PHAT_MIN_PEAK_RATIO)
  {
    return 360.0f;
  }

  /* 无量纲量: tau * c / d, 物理范围为 [-1, 1] */
  float ratio = tau * GCC_PHAT_SOUND_SPEED / GCC_PHAT_MIC_DISTANCE;

  /* clamp 到 [-1, 1], 防止 arcsin 出现 NaN (静音帧 / 超量程) */
  if (ratio > 1.0f)
    ratio = 1.0f;
  else if (ratio < -1.0f)
    ratio = -1.0f;

  /* arcsin 得到弧度, 转换为角度 */
  float theta_rad = asinf(ratio);
  float theta_deg = theta_rad * (180.0f / 3.14159265358979f);

  return theta_deg;
}
