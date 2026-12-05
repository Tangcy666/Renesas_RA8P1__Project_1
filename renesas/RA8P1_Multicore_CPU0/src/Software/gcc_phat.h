#ifndef GCC_PHAT_H
#define GCC_PHAT_H

#include <stdint.h>

/* ===================================================================== *
 * GCC-PHAT 广义互相关时延估计 (基于 CMSIS-DSP RFFT, float32)
 *
 * 使用方法:
 *   1) 启动时调用 gcc_phat_init(FFT_LEN, FRAME_LEN, fs);
 *      - FFT_LEN 必须是 2 的幂且 >= FRAME_LEN
 *   2) 当采集到 FRAME_LEN 个 ch1 / ch2 样本时:
 *        float tau = gcc_phat_process_frame(sig1, sig2);
 *      返回 tau 单位为秒, 正值表示 sig1 领先于 sig2 (sig2 相对 sig1 的延迟)
 * ===================================================================== */

/* 初始化 GCC-PHAT 模块 (在启动时调用一次)
 * fft_len   : FFT 长度, 必须为 2 的幂, 且 >= frame_len
 * frame_len : 每帧样本数
 * fs        : 采样率 (Hz)
 */
void gcc_phat_init(int fft_len, int frame_len, int fs);

/* 计算两路信号的时间延时 (秒)
 * sig1, sig2 : 长度 = frame_len 的实数输入样本
 * 返回值     : tau (秒), 正值表示 sig1 领先于 sig2
 *             静音帧返回 0.0f
 */
float gcc_phat_process_frame(const float *sig1, const float *sig2);

/* 计算两路信号的入射角度 (度)
 * 内部直接调用 gcc_phat_process_frame, 再由远场几何关系转换为角度。
 * 麦克风间距 8 cm, 0 延时对应 0 度 (声源正前方)。
 * sig1, sig2 : 长度 = frame_len 的实数输入样本
 * 返回值     : 角度 (度), 范围 [-90, 90]
 *             正值表示声源偏向 sig1 一侧 (sig1 领先 sig2)
 *             静音帧或低置信度帧 (峰值过小/峰旁比过低) 返回 360.0f
 */
float gcc_phat_compute_angle(const float *sig1, const float *sig2);

#endif /* GCC_PHAT_H */
