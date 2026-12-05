#ifndef __TTS_H__
#define __TTS_H__

#include <stdint.h>
#include "../Software/shared_data.h"

/* TTS帧头 */
#define TTS_FRAME_HEAD          0xFD

/* TTS命令字 */
#define TTS_CMD_START           0x01    /* 开始合成 */
#define TTS_CMD_STOP            0x02    /* 停止合成 */
#define TTS_CMD_PAUSE           0x03    /* 暂停合成 */
#define TTS_CMD_RESUME          0x04    /* 继续合成 */
#define TTS_CMD_QUERY_STATUS    0x21    /* 查询当前状态 */

/* TTS编码参数 */
#define TTS_ENCODE_GB2312       0x00
#define TTS_ENCODE_UTF8         0x04

/* 单帧文本最大字节数 (数据长度字段为1字节, 即最大255, 减去2字节命令+参数) */
#define TTS_TEXT_MAX_LEN        253

/* 函数声明 */
void TTS_SendData_UTF8(char *data);
void TTS_SendCmd(uint8_t cmd);

#endif /* __TTS_H__ */
