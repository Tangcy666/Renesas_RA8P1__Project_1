#include <stdint.h>
#include "hal_data.h"
#include <stddef.h>

/* sub_0000_model_data 原始大小: 2,923,200 字节
 * 该数据已通过YMODEM烧入W25Q256闪存(地址0x000000)
 * 运行时从W25Q256读取到此SDRAM缓冲区,由Model_Init()完成加载 */

/* SDRAM中的模型数据缓冲区 (不初始化,由Model_Init从W25Q256填充) */
// __attribute__((aligned(16), section(".sdram_nocache")))
BSP_PLACE_IN_SECTION(".sdram_nocache") BSP_ALIGN_VARIABLE(16)
uint8_t sub_0000_model_data_buffer[2923200];

/* 指向SDRAM缓冲区的指针,供NPU驱动使用 */
const uint8_t *sub_0000_model_data = sub_0000_model_data_buffer;

const size_t sub_0000_model_data_size = 2923200;
