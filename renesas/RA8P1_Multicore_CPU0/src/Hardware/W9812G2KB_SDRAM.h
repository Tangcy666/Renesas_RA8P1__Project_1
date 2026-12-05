#ifndef W9812G2KB_SDRAM_H_
#define W9812G2KB_SDRAM_H_

#include "hal_data.h"
#include <stdint.h>

#define W9812G2KB_BASE_ADDRESS    (0x68000000U)     // SDRAM 基地址
#define W9812G2KB_SIZE_BYTES      (0x01000000U)     // SDRAM 大小 16MB
#define W9812G2KB_END_ADDRESS     (W9812G2KB_BASE_ADDRESS + W9812G2KB_SIZE_BYTES - 1)

#define W9812G2KB_OK              (0)               // 操作成功
#define W9812G2KB_ERROR           (1)               // 操作失败

// 写入函数
void W9812G2KB_WriteByte(uint32_t offset, uint8_t data);
void W9812G2KB_WriteHalfWord(uint32_t offset, uint16_t data);
void W9812G2KB_WriteWord(uint32_t offset, uint32_t data);
void W9812G2KB_WriteBuffer(uint32_t offset, const uint8_t *p_data, uint32_t length);

// 读取函数
uint8_t W9812G2KB_ReadByte(uint32_t offset);
uint16_t W9812G2KB_ReadHalfWord(uint32_t offset);
uint32_t W9812G2KB_ReadWord(uint32_t offset);
void W9812G2KB_ReadBuffer(uint32_t offset, uint8_t *p_data, uint32_t length);

// 操作函数
void W9812G2KB_Fill(uint32_t offset, uint8_t value, uint32_t length);
void W9812G2KB_Copy(uint32_t dest_offset, uint32_t src_offset, uint32_t length);

// 测试函数
uint8_t W9812G2KB_Test(void);
uint8_t W9812G2KB_TestPattern(uint32_t offset, uint32_t length);

#endif
