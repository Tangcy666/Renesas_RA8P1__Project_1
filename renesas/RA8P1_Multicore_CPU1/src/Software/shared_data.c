#include "shared_data.h"


shared_memory_Print_t g_shared_mem_Print BSP_PLACE_IN_SECTION(".shared_mem");

/* JPEG 共享内存变量, 放置在 .jpeg_share 段 (JPEG_SHARE 区域, 0x68FF0000, 64KB = 2 × 32KB) */
jpeg_share_mem_t g_jpeg_shared_mem BSP_PLACE_IN_SECTION(".jpeg_share");

// volatile uint8_t g_event_triggered_IRQ0 = 0;

void shared_data_Init(void)
{
  memset(&g_shared_mem_Print, 0, sizeof(shared_memory_Print_t));
  Ring_Buffer_Init(&g_shared_mem_Print.ring_buf_instance, g_shared_mem_Print.buffer_memory, sizeof(g_shared_mem_Print.buffer_memory));
  JPEG_SharedMem_Init();
}

/*******************************************************************************************************************
 * @brief  JPEG 共享内存初始化
 *         清零两个槽位 (各 32KB = 31KB 图片数据 + 1KB 图片信息)
 *         - fall:    跌倒照片
 *         - capture: 主动抓拍照片
 *         .jpeg_share 段为 NOLOAD, 上电后内容不确定, 必须在使用前调用此函数
 ******************************************************************************************************************/
void JPEG_SharedMem_Init(void)
{
  memset(&g_jpeg_shared_mem, 0, sizeof(jpeg_share_mem_t));
}

void Print_WriteSharedData(char *data)
{
  g_shared_mem_Print.has_data = 1;
  uint16_t len = (uint16_t)strlen(data);
  Ring_Buffer_Put_Multiple(&g_shared_mem_Print.ring_buf_instance, (const uint8_t *)data, len);
  // SCB_CleanDCache();
  // R_IPC_EventGenerate(&g_ipc0_ctrl, IPC_GENERATE_EVENT_IRQ0);
  R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MICROSECONDS);
  // while (g_event_triggered_IRQ0 == 0)
  // {
  //   R_BSP_SoftwareDelay(100, BSP_DELAY_UNITS_MICROSECONDS);
  // }
  // g_event_triggered_IRQ0 = 0;
}



// /*******************************************************************************************************************
//  * @brief  在 W9812G2KB SDRAM 最后 1KB 区域写入 0xAA 标记
//  *         SDRAM 大小 16MB (W9812G2KB_SIZE_BYTES = 0x01000000)
//  *         最后 1KB 偏移 = W9812G2KB_SIZE_BYTES - 1024
//  *         该区域用作 CPU0/CPU1 之间的状态标记区或测试模式
//  ******************************************************************************************************************/
// void shared_data_WriteSDRAMTailPattern(void)
// {
//   const uint32_t TAIL_LENGTH = 1024U; /* 1KB */
//   uint32_t offset = W9812G2KB_SIZE_BYTES - TAIL_LENGTH;

//   W9812G2KB_Fill(offset, 0xAAU, TAIL_LENGTH);
// }
