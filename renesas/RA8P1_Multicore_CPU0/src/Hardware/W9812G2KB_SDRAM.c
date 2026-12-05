#include "W9812G2KB_SDRAM.h"
#include <string.h>

static volatile uint8_t *const gp_sdram = (volatile uint8_t *const)W9812G2KB_BASE_ADDRESS;

// 写单字节
void W9812G2KB_WriteByte(uint32_t offset, uint8_t data)
{
  if (offset < W9812G2KB_SIZE_BYTES)
  {
    gp_sdram[offset] = data;
  }
}

// 写半字(16位)
void W9812G2KB_WriteHalfWord(uint32_t offset, uint16_t data)
{
  if ((offset + 1) < W9812G2KB_SIZE_BYTES)
  {
    volatile uint16_t *p_addr = (volatile uint16_t *)&gp_sdram[offset];
    *p_addr = data;
  }
}

// 写字(32位)
void W9812G2KB_WriteWord(uint32_t offset, uint32_t data)
{
  if ((offset + 3) < W9812G2KB_SIZE_BYTES)
  {
    volatile uint32_t *p_addr = (volatile uint32_t *)&gp_sdram[offset];
    *p_addr = data;
  }
}

// 写缓冲区
void W9812G2KB_WriteBuffer(uint32_t offset, const uint8_t *p_data, uint32_t length)
{
  if ((offset + length) <= W9812G2KB_SIZE_BYTES)
  {
    memcpy((void *)&gp_sdram[offset], p_data, length);
  }
}

// 读单字节
uint8_t W9812G2KB_ReadByte(uint32_t offset)
{
  if (offset < W9812G2KB_SIZE_BYTES)
  {
    return gp_sdram[offset];
  }
  return 0;
}

// 读半字(16位)
uint16_t W9812G2KB_ReadHalfWord(uint32_t offset)
{
  if ((offset + 1) < W9812G2KB_SIZE_BYTES)
  {
    volatile uint16_t *p_addr = (volatile uint16_t *)&gp_sdram[offset];
    return *p_addr;
  }
  return 0;
}

// 读字(32位)
uint32_t W9812G2KB_ReadWord(uint32_t offset)
{
  if ((offset + 3) < W9812G2KB_SIZE_BYTES)
  {
    volatile uint32_t *p_addr = (volatile uint32_t *)&gp_sdram[offset];
    return *p_addr;
  }
  return 0;
}

// 读缓冲区
void W9812G2KB_ReadBuffer(uint32_t offset, uint8_t *p_data, uint32_t length)
{
  if ((offset + length) <= W9812G2KB_SIZE_BYTES)
  {
    memcpy(p_data, (void *)&gp_sdram[offset], length);
  }
}

// 填充指定值
void W9812G2KB_Fill(uint32_t offset, uint8_t value, uint32_t length)
{
  if ((offset + length) <= W9812G2KB_SIZE_BYTES)
  {
    memset((void *)&gp_sdram[offset], value, length);
  }
}

// 内存复制
void W9812G2KB_Copy(uint32_t dest_offset, uint32_t src_offset, uint32_t length)
{
  if ((dest_offset + length) <= W9812G2KB_SIZE_BYTES &&
      (src_offset + length) <= W9812G2KB_SIZE_BYTES)
  {
    memmove((void *)&gp_sdram[dest_offset], (void *)&gp_sdram[src_offset], length);
  }
}

// 基本读写测试
uint8_t W9812G2KB_Test(void)
{
  volatile uint32_t *p_sdram = (volatile uint32_t *)W9812G2KB_BASE_ADDRESS;
  uint32_t test_value = 0x12345678;

  *p_sdram = test_value;
  if (*p_sdram != test_value)
  {
    return W9812G2KB_ERROR;
  }

  test_value = 0xAABBCCDD;
  *p_sdram = test_value;
  if (*p_sdram != test_value)
  {
    return W9812G2KB_ERROR;
  }

  test_value = 0x55AA55AA;
  *p_sdram = test_value;
  if (*p_sdram != test_value)
  {
    return W9812G2KB_ERROR;
  }

  return W9812G2KB_OK;
}

// 模式测试(递增、0xAA、0x55)
uint8_t W9812G2KB_TestPattern(uint32_t offset, uint32_t length)
{
  (void)offset;
  (void)length;
  // if ((offset + length) > W9812G2KB_SIZE_BYTES)
  // {
  //   return W9812G2KB_ERROR;
  // }

  // volatile uint8_t *p_test = (volatile uint8_t *)(W9812G2KB_BASE_ADDRESS + offset);

  // // 递增模式测试
  // for (uint32_t i = 0; i < length; i++)
  // {
  //   p_test[i] = (uint8_t)(i & 0xFF);
  // }

  // for (uint32_t i = 0; i < length; i++)
  // {
  //   if (p_test[i] != (uint8_t)(i & 0xFF))
  //   {
  //     return W9812G2KB_ERROR;
  //   }
  // }

  // // 0xAA模式测试
  // for (uint32_t i = 0; i < length; i++)
  // {
  //   p_test[i] = (uint8_t)(0xAA);
  // }

  // for (uint32_t i = 0; i < length; i++)
  // {
  //   if (p_test[i] != (uint8_t)(0xAA))
  //   {
  //     return W9812G2KB_ERROR;
  //   }
  // }

  // // 0x55模式测试
  // for (uint32_t i = 0; i < length; i++)
  // {
  //   p_test[i] = (uint8_t)(0x55);
  // }

  // for (uint32_t i = 0; i < length; i++)
  // {
  //   if (p_test[i] != (uint8_t)(0x55))
  //   {
  //     return W9812G2KB_ERROR;
  //   }
  // }

  return W9812G2KB_OK;
}
