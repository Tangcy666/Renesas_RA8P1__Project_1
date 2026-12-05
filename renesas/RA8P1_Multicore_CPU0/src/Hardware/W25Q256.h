#ifndef W25Q256_H
#define W25Q256_H

#include "hal_data.h"

/* W25Q256 命令定义 */
#define W25Q256_CMD_WRITE_ENABLE          0x06    /* 写使能 */
#define W25Q256_CMD_WRITE_DISABLE         0x04    /* 写禁止 */
#define W25Q256_CMD_READ_STATUS_REG1      0x05    /* 读状态寄存器1 */
#define W25Q256_CMD_READ_STATUS_REG2      0x35    /* 读状态寄存器2 */
#define W25Q256_CMD_READ_STATUS_REG3      0x15    /* 读状态寄存器3 */
#define W25Q256_CMD_WRITE_STATUS_REG1     0x01    /* 写状态寄存器1 */
#define W25Q256_CMD_WRITE_STATUS_REG2     0x31    /* 写状态寄存器2 */
#define W25Q256_CMD_WRITE_STATUS_REG3     0x11    /* 写状态寄存器3 */
#define W25Q256_CMD_PAGE_PROGRAM          0x02    /* 页编程 */
#define W25Q256_CMD_READ_DATA             0x03    /* 读数据 */
#define W25Q256_CMD_FAST_READ             0x0B    /* 快速读 */
#define W25Q256_CMD_SECTOR_ERASE          0x20    /* 扇区擦除 4KB */
#define W25Q256_CMD_BLOCK_ERASE_32K       0x52    /* 块擦除 32KB */
#define W25Q256_CMD_BLOCK_ERASE_64K       0xD8    /* 块擦除 64KB */
#define W25Q256_CMD_CHIP_ERASE            0xC7    /* 全片擦除 */
#define W25Q256_CMD_CHIP_ERASE_ALT        0x60    /* 全片擦除(备用) */
#define W25Q256_CMD_ENABLE_RESET          0x66    /* 复位使能 */
#define W25Q256_CMD_RESET_DEVICE          0x99    /* 复位设备 */
#define W25Q256_CMD_JEDEC_ID              0x9F    /* 读取JEDEC ID */
#define W25Q256_CMD_READ_UID              0x4B    /* 读取唯一ID */

/* 状态寄存器位定义 */
#define W25Q256_STATUS_REG1_BUSY          0x01    /* 忙标志位 */
#define W25Q256_STATUS_REG1_WEL           0x02    /* 写使能标志位 */

/* W25Q256 存储参数 */
#define W25Q256_PAGE_SIZE                 256     /* 页大小 256字节 */
#define W25Q256_SECTOR_SIZE               0x1000UL  /* 扇区大小 4KB */
#define W25Q256_BLOCK_32K_SIZE            0x8000UL  /* 32KB块大小 */
#define W25Q256_BLOCK_64K_SIZE            0x10000UL /* 64KB块大小 */
#define W25Q256_CAPACITY_3BYTE            0x1000000UL /* 3字节地址可访问16MB */

/* W25Q256 映射地址范围 */
#define W25Q256_BASE_ADDR                 0x80000000UL
#define W25Q256_END_ADDR                  0x82000000UL  /* 32MB, 3字节模式只用前16MB */

/* JEDEC ID (Winbond W25Q256) */
#define W25Q256_JEDEC_MANUFACTURER        0xEF
#define W25Q256_JEDEC_MEMORY_TYPE         0x40
#define W25Q256_JEDEC_CAPACITY            0x19    /* 256Mbit = 32MB */

/* 3字节地址模式最大可访问地址(16MB) */
#define W25Q256_3BYTE_MAX_ADDR            0xFFFFFFUL

/* 跌倒图片存储区: W25Q256 最后 32KB (3字节地址模式) */
#define W25Q256_FALL_IMAGE_ADDR           (W25Q256_3BYTE_MAX_ADDR + 1UL - W25Q256_BLOCK_32K_SIZE) /* 0xFF8000 */
#define W25Q256_FALL_IMAGE_SIZE           W25Q256_BLOCK_32K_SIZE  /* 32KB, 与 jpeg_shared_memory_t 大小一致 */

fsp_err_t W25Q256_Init(void);
fsp_err_t W25Q256_Reset(void);
fsp_err_t W25Q256_ReadJEDECID(uint8_t *manufacturer, uint8_t *memory_type, uint8_t *capacity);
fsp_err_t W25Q256_ReadData(uint32_t addr, uint8_t *buf, uint32_t len);
fsp_err_t W25Q256_WritePage(uint32_t addr, const uint8_t *buf, uint32_t len);
fsp_err_t W25Q256_WriteData(uint32_t addr, const uint8_t *buf, uint32_t len);
fsp_err_t W25Q256_EraseSector(uint32_t addr);
fsp_err_t W25Q256_EraseBlock32K(uint32_t addr);
fsp_err_t W25Q256_EraseBlock64K(uint32_t addr);
fsp_err_t W25Q256_EraseChip(void);
fsp_err_t W25Q256_WaitBusy(uint32_t timeout_ms);
bool W25Q256_IsBusy(void);
uint8_t W25Q256_Test(void);
uint8_t W25Q256_MmapTest(void);

/* 跌倒图片存取 (W25Q256 最后 32KB, 3字节地址模式) */
fsp_err_t W25Q256_SaveFallImage(const uint8_t *data, uint32_t len);
fsp_err_t W25Q256_LoadFallImage(uint8_t *data, uint32_t len);

#endif /* W25Q256_H */
