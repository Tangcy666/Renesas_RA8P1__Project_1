/* g_data.c
 * 三段环形缓冲区 (3 x 160 = 480 点), 上下文结构支持多实例
 *
 * 工作原理:
 *   - 缓冲区分 3 段, 每段 160 点
 *   - 每次推入 160 点写入当前段, 写指针前移
 *   - 满 3 段后 g_data_audio_ready() 返回 true
 *   - g_data_audio_get() 按时间从旧到新输出 480 点
 *
 * 时序示例:
 *   push seg0 → push seg1 → push seg2 (ready!)
 *   get → [seg0, seg1, seg2]
 *   push seg0 (覆盖最旧) → get → [seg1, seg2, seg0]
 *   push seg1 (覆盖最旧) → get → [seg2, seg0, seg1]
 */

#include "g_data.h"
#include <string.h>

void g_data_audio_init(g_data_audio_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
}

void g_data_audio_push(g_data_audio_t *ctx,
                       const float samples[G_DATA_SEGMENT_SIZE])
{
    /* 写入当前段 */
    memcpy(ctx->ring[ctx->write_idx], samples,
           G_DATA_SEGMENT_SIZE * sizeof(float));

    /* 写指针前移 */
    ctx->write_idx = (ctx->write_idx + 1) % G_DATA_SEGMENT_COUNT;

    /* 段数计数 (饱和在 3) */
    if (ctx->count < G_DATA_SEGMENT_COUNT)
    {
        ctx->count++;
    }
}

bool g_data_audio_ready(const g_data_audio_t *ctx)
{
    return ctx->count >= G_DATA_SEGMENT_COUNT;
}

void g_data_audio_get(const g_data_audio_t *ctx,
                      float out[G_DATA_TOTAL_SIZE])
{
    /* 写指针指向最旧的段 (因为上一次 push 后它已经前移) */
    uint32_t idx = ctx->write_idx;

    for (uint32_t s = 0; s < G_DATA_SEGMENT_COUNT; s++)
    {
        memcpy(&out[s * G_DATA_SEGMENT_SIZE],
               ctx->ring[idx],
               G_DATA_SEGMENT_SIZE * sizeof(float));
        idx = (idx + 1) % G_DATA_SEGMENT_COUNT;
    }
}
