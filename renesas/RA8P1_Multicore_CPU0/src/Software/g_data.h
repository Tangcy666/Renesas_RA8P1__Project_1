#ifndef G_DATA_H
#define G_DATA_H

#include <stdbool.h>
#include <stdint.h>

/* 三段环形缓冲区: 每段 160 点, 共 480 点
 * 用于累积 GCC-PHAT 所需的 480 点输入帧
 * 使用上下文结构, 支持多实例 (左声道 / 右声道 各一个)
 */
#define G_DATA_SEGMENT_SIZE 160
#define G_DATA_SEGMENT_COUNT 3
#define G_DATA_TOTAL_SIZE (G_DATA_SEGMENT_SIZE * G_DATA_SEGMENT_COUNT) /* 480 */

typedef struct
{
    float ring[G_DATA_SEGMENT_COUNT][G_DATA_SEGMENT_SIZE]; /* 三段缓冲 */
    uint32_t write_idx;                                    /* 下一段写入位置 (0/1/2 循环) */
    uint32_t count;                                        /* 已写入段数 (最多 3) */
} g_data_audio_t;

/* 初始化环形缓冲区, 清零所有数据 */
void g_data_audio_init(g_data_audio_t *ctx);

/* 推入一段 160 点 float 数据 */
void g_data_audio_push(g_data_audio_t *ctx,
                       const float samples[G_DATA_SEGMENT_SIZE]);

/* 是否已累积满 480 点 (3 段) */
bool g_data_audio_ready(const g_data_audio_t *ctx);

/* 取出 480 点数据 (按时间从旧到新排列) */
void g_data_audio_get(const g_data_audio_t *ctx,
                      float out[G_DATA_TOTAL_SIZE]);

#endif /* G_DATA_H */
