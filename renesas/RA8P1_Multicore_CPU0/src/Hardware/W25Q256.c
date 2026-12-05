#include "W25Q256.h"
#include "../Software/logging.h"

/* OSPI_B驱动实例(在hal_data.c中定义) */
extern const spi_flash_instance_t g_ospi0;

static spi_flash_cfg_t s_ospi0_cfg_fix;

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   发送DirectTransfer命令(仅命令，无地址无数据)
                                                                                                                       * @param[in] cmd  命令字节
                                                                                                                       **********************************************************************************************************************/
static fsp_err_t w25q256_send_command(uint8_t cmd)
{
  spi_flash_direct_transfer_t transfer;
  memset(&transfer, 0, sizeof(transfer));
  transfer.command = cmd;
  transfer.command_length = 1;
  return R_OSPI_B_DirectTransfer(g_ospi0.p_ctrl, &transfer, SPI_FLASH_DIRECT_TRANSFER_DIR_WRITE);
}

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   发送写使能命令
                                                                                                                       **********************************************************************************************************************/
static fsp_err_t w25q256_write_enable(void)
{
  return w25q256_send_command(W25Q256_CMD_WRITE_ENABLE);
}

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   初始化W25Q256, 打开OSPI_B驱动
                                                                                                                       **********************************************************************************************************************/
fsp_err_t W25Q256_Init(void)
{
  fsp_err_t err;

  err = R_OSPI_B_Open(g_ospi0.p_ctrl, g_ospi0.p_cfg);
  if (err != FSP_SUCCESS)
  {
    return err;
  }

  /* 复制cfg到可修改的内存 */
  memcpy(&s_ospi0_cfg_fix, &g_ospi0_cfg, sizeof(g_ospi0_cfg));
  g_ospi0_ctrl.p_cfg = &s_ospi0_cfg_fix;

  /* 设置采样模式 */
  R_XSPI0->LIOCFGCS_b[0].SDRSMPMD = 0x1;

  /* 复位Flash */
  err = W25Q256_Reset();
  if (err != FSP_SUCCESS)
  {
    return err;
  }

  return FSP_SUCCESS;
}

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   复位W25Q256
                                                                                                                       **********************************************************************************************************************/
fsp_err_t W25Q256_Reset(void)
{
  fsp_err_t err;

  /* 发送复位使能命令 */
  err = w25q256_send_command(W25Q256_CMD_ENABLE_RESET);
  if (err != FSP_SUCCESS)
  {
    return err;
  }

  /* 发送复位设备命令 */
  err = w25q256_send_command(W25Q256_CMD_RESET_DEVICE);
  if (err != FSP_SUCCESS)
  {
    return err;
  }

  /* 等待复位完成 */
  R_BSP_SoftwareDelay(30, BSP_DELAY_UNITS_MICROSECONDS);

  /* 等待忙状态清除 */
  return W25Q256_WaitBusy(100);
}

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   读取JEDEC ID
                                                                                                                       * @param[out] manufacturer  厂商ID
                                                                                                                       * @param[out] memory_type   存储器类型
                                                                                                                       * @param[out] capacity      容量代码
                                                                                                                       **********************************************************************************************************************/
fsp_err_t W25Q256_ReadJEDECID(uint8_t *manufacturer, uint8_t *memory_type, uint8_t *capacity)
{
  spi_flash_direct_transfer_t transfer;
  memset(&transfer, 0, sizeof(transfer));
  transfer.command = W25Q256_CMD_JEDEC_ID;
  transfer.command_length = 1;
  transfer.data_length = 3;

  fsp_err_t err = R_OSPI_B_DirectTransfer(g_ospi0.p_ctrl, &transfer, SPI_FLASH_DIRECT_TRANSFER_DIR_READ);
  if (err != FSP_SUCCESS)
  {
    return err;
  }

  *manufacturer = (uint8_t)(transfer.data & 0xFF);
  *memory_type = (uint8_t)((transfer.data >> 8) & 0xFF);
  *capacity = (uint8_t)((transfer.data >> 16) & 0xFF);

  return FSP_SUCCESS;
}

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   从Flash读取数据(通过内存映射直接读取)
                                                                                                                       * @param[in]  addr  Flash内部地址(0x000000 ~ 0xFFFFFF, 3字节模式最大16MB)
                                                                                                                       * @param[out] buf   数据缓冲区
                                                                                                                       * @param[in]  len   读取长度
                                                                                                                       **********************************************************************************************************************/
fsp_err_t W25Q256_ReadData(uint32_t addr, uint8_t *buf, uint32_t len)
{
  /* 3字节地址模式, 地址不能超过16MB */
  if (addr > W25Q256_3BYTE_MAX_ADDR)
  {
    return FSP_ERR_INVALID_ADDRESS;
  }

  if ((addr + len) > (W25Q256_3BYTE_MAX_ADDR + 1))
  {
    return FSP_ERR_INVALID_SIZE;
  }

  /* 通过内存映射地址直接读取 */
  uint8_t *src = (uint8_t *)(W25Q256_BASE_ADDR + addr);
  memcpy(buf, src, len);

  return FSP_SUCCESS;
}

/* OSPI_B配置的页大小(在hal_data.c中g_ospi0_cfg.page_size_bytes=64) */
#define OSPI_PAGE_SIZE 64

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   页编程(单页内写入, 最多256字节, 跨页不处理)
                                                                                                                       * @param[in] addr  Flash内部地址(0x000000 ~ 0xFFFFFF)
                                                                                                                       * @param[in] buf   数据缓冲区
                                                                                                                       * @param[in] len   写入长度(1~256, 不能跨页)
                                                                                                                       * @note    OSPI_B每次最多写page_size_bytes(64)字节, 内部自动按64字节分块写入
                                                                                                                       **********************************************************************************************************************/
fsp_err_t W25Q256_WritePage(uint32_t addr, const uint8_t *buf, uint32_t len)
{
  fsp_err_t err;

  if (addr > W25Q256_3BYTE_MAX_ADDR)
  {
    return FSP_ERR_INVALID_ADDRESS;
  }

  if (len == 0 || len > W25Q256_PAGE_SIZE)
  {
    return FSP_ERR_INVALID_SIZE;
  }

  /* 检查是否跨页 */
  uint32_t page_offset = addr % W25Q256_PAGE_SIZE;
  if ((page_offset + len) > W25Q256_PAGE_SIZE)
  {
    return FSP_ERR_INVALID_SIZE;
  }

  /* 按OSPI_B页大小(64字节)分块写入, R_OSPI_B_Write内部已包含写使能 */
  uint32_t remaining = len;
  uint32_t offset = 0;
  uint32_t cur_addr = addr;

  while (remaining > 0)
  {
    /* 计算当前OSPI页内剩余空间 */
    uint32_t ospi_page_offset = cur_addr % OSPI_PAGE_SIZE;
    uint32_t write_len = OSPI_PAGE_SIZE - ospi_page_offset;
    if (write_len > remaining)
    {
      write_len = remaining;
    }

    /* R_OSPI_B_Write内部会自动发送写使能命令 */
    uint8_t *dest = (uint8_t *)(W25Q256_BASE_ADDR + cur_addr);
    err = R_OSPI_B_Write(g_ospi0.p_ctrl, &buf[offset], dest, write_len);
    if (err != FSP_SUCCESS)
    {
      return err;
    }

    /* 等待写入完成 */
    err = W25Q256_WaitBusy(100);
    if (err != FSP_SUCCESS)
    {
      return err;
    }

    cur_addr += write_len;
    offset += write_len;
    remaining -= write_len;
  }

  return FSP_SUCCESS;
}

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   写入数据(自动处理跨页)
                                                                                                                       * @param[in] addr  Flash内部地址(0x000000 ~ 0xFFFFFF)
                                                                                                                       * @param[in] buf   数据缓冲区
                                                                                                                       * @param[in] len   写入长度
                                                                                                                       **********************************************************************************************************************/
fsp_err_t W25Q256_WriteData(uint32_t addr, const uint8_t *buf, uint32_t len)
{
  fsp_err_t err;

  if (addr > W25Q256_3BYTE_MAX_ADDR)
  {
    return FSP_ERR_INVALID_ADDRESS;
  }

  if ((addr + len) > (W25Q256_3BYTE_MAX_ADDR + 1))
  {
    return FSP_ERR_INVALID_SIZE;
  }

  uint32_t remaining = len;
  uint32_t offset = 0;
  uint32_t cur_addr = addr;

  while (remaining > 0)
  {
    /* 计算当前W25Q256页(256字节)内剩余空间 */
    uint32_t page_offset = cur_addr % W25Q256_PAGE_SIZE;
    uint32_t write_len = W25Q256_PAGE_SIZE - page_offset;
    if (write_len > remaining)
    {
      write_len = remaining;
    }

    err = W25Q256_WritePage(cur_addr, &buf[offset], write_len);
    if (err != FSP_SUCCESS)
    {
      return err;
    }

    cur_addr += write_len;
    offset += write_len;
    remaining -= write_len;
  }

  return FSP_SUCCESS;
}

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   扇区擦除(4KB)
                                                                                                                       * @param[in] addr  要擦除的扇区地址(会自动对齐到4KB边界)
                                                                                                                       **********************************************************************************************************************/
fsp_err_t W25Q256_EraseSector(uint32_t addr)
{
  fsp_err_t err;

  if (addr > W25Q256_3BYTE_MAX_ADDR)
  {
    return FSP_ERR_INVALID_ADDRESS;
  }

  /* 写使能 */
  err = w25q256_write_enable();
  if (err != FSP_SUCCESS)
  {
    return err;
  }

  /* 扇区对齐 */
  uint32_t sector_addr = addr & ~(W25Q256_SECTOR_SIZE - 1);
  uint8_t *dest = (uint8_t *)(W25Q256_BASE_ADDR + sector_addr);

  err = R_OSPI_B_Erase(g_ospi0.p_ctrl, dest, W25Q256_SECTOR_SIZE);
  if (err != FSP_SUCCESS)
  {
    return err;
  }

  return W25Q256_WaitBusy(500);
}

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   块擦除(32KB)
                                                                                                                       * @param[in] addr  要擦除的块地址(会自动对齐到32KB边界)
                                                                                                                       **********************************************************************************************************************/
fsp_err_t W25Q256_EraseBlock32K(uint32_t addr)
{
  fsp_err_t err;

  if (addr > W25Q256_3BYTE_MAX_ADDR)
  {
    return FSP_ERR_INVALID_ADDRESS;
  }

  /* 写使能 */
  err = w25q256_write_enable();
  if (err != FSP_SUCCESS)
  {
    return err;
  }

  /* 块对齐 */
  uint32_t block_addr = addr & ~(W25Q256_BLOCK_32K_SIZE - 1);
  uint8_t *dest = (uint8_t *)(W25Q256_BASE_ADDR + block_addr);

  err = R_OSPI_B_Erase(g_ospi0.p_ctrl, dest, W25Q256_BLOCK_32K_SIZE);
  if (err != FSP_SUCCESS)
  {
    return err;
  }

  return W25Q256_WaitBusy(1000);
}

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   块擦除(64KB)
                                                                                                                       * @param[in] addr  要擦除的块地址(会自动对齐到64KB边界)
                                                                                                                       **********************************************************************************************************************/
fsp_err_t W25Q256_EraseBlock64K(uint32_t addr)
{
  fsp_err_t err;

  if (addr > W25Q256_3BYTE_MAX_ADDR)
  {
    return FSP_ERR_INVALID_ADDRESS;
  }

  /* 写使能 */
  err = w25q256_write_enable();
  if (err != FSP_SUCCESS)
  {
    return err;
  }

  /* 块对齐到64KB边界 */
  uint32_t block_addr = addr & ~(W25Q256_BLOCK_64K_SIZE - 1);

  /* 直接发送 0xD8 命令 + 24位地址 (3字节) */
  spi_flash_direct_transfer_t transfer;
  memset(&transfer, 0, sizeof(transfer));
  transfer.command        = W25Q256_CMD_BLOCK_ERASE_64K;   /* 0xD8 */
  transfer.command_length = 1;
  transfer.address        = block_addr;
  transfer.address_length = 3;                              /* 24位地址 */

  err = R_OSPI_B_DirectTransfer(g_ospi0.p_ctrl, &transfer,
                                SPI_FLASH_DIRECT_TRANSFER_DIR_WRITE);
  if (err != FSP_SUCCESS)
  {
    return err;
  }

  /* 等待擦除完成 (64KB块擦除典型~300ms, 最长2000ms) */
  return W25Q256_WaitBusy(2000);
}

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   全片擦除
                                                                                                                       **********************************************************************************************************************/
fsp_err_t W25Q256_EraseChip(void)
{
  fsp_err_t err;

  /* 写使能 */
  err = w25q256_write_enable();
  if (err != FSP_SUCCESS)
  {
    return err;
  }

  err = R_OSPI_B_Erase(g_ospi0.p_ctrl, (uint8_t *)W25Q256_BASE_ADDR, SPI_FLASH_ERASE_SIZE_CHIP_ERASE);
  if (err != FSP_SUCCESS)
  {
    return err;
  }

  /* 全片擦除需要较长时间 */
  return W25Q256_WaitBusy(60000);
}

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   查询Flash是否忙碌
                                                                                                                       * @retval  true  正在写入/擦除
                                                                                                                       * @retval  false 空闲
                                                                                                                       **********************************************************************************************************************/
bool W25Q256_IsBusy(void)
{
  spi_flash_status_t status;
  status.write_in_progress = true;
  fsp_err_t err = R_OSPI_B_StatusGet(g_ospi0.p_ctrl, &status);
  if (err != FSP_SUCCESS)
  {
    return true;
  }
  return status.write_in_progress;
}

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   等待Flash操作完成
                                                                                                                       * @param[in] timeout_ms  超时时间(毫秒)
                                                                                                                       **********************************************************************************************************************/
fsp_err_t W25Q256_WaitBusy(uint32_t timeout_ms)
{
  uint32_t count = 0;
  uint32_t max_count = timeout_ms * 10; /* 每次轮询约100us */

  while (W25Q256_IsBusy())
  {
    R_BSP_SoftwareDelay(100, BSP_DELAY_UNITS_MICROSECONDS);
    count++;
    if (count >= max_count)
    {
      return FSP_ERR_TIMEOUT;
    }
  }

  return FSP_SUCCESS;
}

/*******************************************************************************************************************/ /**
                                                                                                                       * @brief   W25Q256简单测试: 读取JEDEC ID -> 擦除扇区 -> 写入数据 -> 读回比较
                                                                                                                       **********************************************************************************************************************/
uint8_t W25Q256_Test(void)
{
  fsp_err_t err;
  uint8_t manufacturer, memory_type, capacity;

  /* 1. 初始化 */
  LOG_INFO("W25Q256 Test: Init...");
  err = W25Q256_Init();
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("W25Q256 Init failed: %d", err);
    return 1;
  }
  LOG_INFO("W25Q256 Init OK");

  /* 2. 读取JEDEC ID */
  err = W25Q256_ReadJEDECID(&manufacturer, &memory_type, &capacity);
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("Read JEDEC ID failed: %d", err);
    return 1;
  }
  LOG_INFO("JEDEC ID: 0x%02X 0x%02X 0x%02X (expect: 0xEF 0x40 0x19)", manufacturer, memory_type, capacity);

  if (manufacturer != W25Q256_JEDEC_MANUFACTURER || memory_type != W25Q256_JEDEC_MEMORY_TYPE || capacity != W25Q256_JEDEC_CAPACITY)
  {
    LOG_ERROR("JEDEC ID mismatch!");
    return 1;
  }

  /* 3. 擦除扇区0 */
  LOG_INFO("Erase sector 0...");
  err = W25Q256_EraseSector(0);
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("Erase sector failed: %d", err);
    return 1;
  }
  LOG_INFO("Erase sector OK");

  /* 4. 准备测试数据 */
  uint8_t write_buf[W25Q256_PAGE_SIZE] __attribute__((aligned(8)));
  uint8_t read_buf[W25Q256_PAGE_SIZE] __attribute__((aligned(8)));
  for (uint32_t i = 0; i < W25Q256_PAGE_SIZE; i++)
  {
    write_buf[i] = (uint8_t)(i & 0xFF);
  }

  /* 5. 写入1页数据到地址0 */
  LOG_INFO("Write 256 bytes to addr 0...");
  err = W25Q256_WriteData(0, write_buf, W25Q256_PAGE_SIZE);
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("Write data failed: %d", err);
    return 1;
  }
  LOG_INFO("Write data OK");

  /* 6. 读回数据并比较 */
  memset(read_buf, 0, sizeof(read_buf));
  err = W25Q256_ReadData(0, read_buf, W25Q256_PAGE_SIZE);
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("Read data failed: %d", err);
    return 1;
  }

  /* 7. 逐字节比较 */
  uint32_t fail_count = 0;
  for (uint32_t i = 0; i < W25Q256_PAGE_SIZE; i++)
  {
    if (read_buf[i] != write_buf[i])
    {
      fail_count++;
      if (fail_count <= 3)
      {
        LOG_ERROR("Mismatch at [%lu]: wrote 0x%02X, read 0x%02X", i, write_buf[i], read_buf[i]);
      }
    }
  }

  if (fail_count > 0)
  {
    LOG_ERROR("Test FAILED: %lu bytes mismatch", fail_count);
    return 1;
  }
  else
  {
    LOG_INFO("Test PASSED: 256 bytes read/write verify OK");
  }
  return 0;
}

/*******************************************************************************************************************//**
 * @brief   通过内存映射地址直接读写测试
 *          擦除扇区 -> 用OSPI_B Write写入 -> 用指针直接读取验证
 **********************************************************************************************************************/
uint8_t W25Q256_MmapTest(void)
{
  fsp_err_t err;

  /* 1. 擦除扇区0 */
  LOG_INFO("MmapTest: Erase sector 0...");
  err = W25Q256_EraseSector(0);
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("Erase failed: %d", err);
    return 1;
  }

  /* 2. 擦除后直接读地址, 应该全是0xFF */
  volatile uint8_t *flash = (volatile uint8_t *)W25Q256_BASE_ADDR;
  if (flash[0] != 0xFF)
  {
    LOG_ERROR("Erase verify failed: got 0x%02X, expect 0xFF", flash[0]);
    return 1;
  }
  LOG_INFO("MmapTest: Erase verify OK (0xFF)");

  /* 3. 通过OSPI_B写入64字节数据(需要8字节对齐, R_OSPI_B_Write内部用uint64_t*访问) */
  uint8_t write_buf[64] __attribute__((aligned(8)));
  for (uint32_t i = 0; i < 64; i++)
  {
    write_buf[i] = (uint8_t)(i + 0xA0);
  }

  // err = w25q256_write_enable();
  // if (err != FSP_SUCCESS)
  // {
  //   LOG_ERROR("Write enable failed: %d", err);
  //   return 1;
  // }

  err = R_OSPI_B_Write(g_ospi0.p_ctrl, write_buf, (uint8_t *)W25Q256_BASE_ADDR, 64);
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("OSPI Write failed: %d", err);
    return 1;
  }
  W25Q256_WaitBusy(100);

  /* 4. 直接通过指针读取并比较 */
  uint32_t fail_count = 0;
  for (uint32_t i = 0; i < 64; i++)
  {
    if (flash[i] != write_buf[i])
    {
      fail_count++;
      if (fail_count <= 3)
      {
        LOG_ERROR("Mismatch at [%lu]: wrote 0x%02X, read 0x%02X", i, write_buf[i], flash[i]);
      }
    }
  }

  if (fail_count > 0)
  {
    LOG_ERROR("MmapTest FAILED: %lu bytes mismatch", fail_count);
    return 1;
  }

  LOG_INFO("MmapTest PASSED: 64 bytes mmap read verify OK");
  return 0;
}

/*******************************************************************************************************************//**
 * @brief   保存跌倒图片到 W25Q256 最后 32KB (3字节地址模式)
 *          流程: 擦除 32KB 块 -> 写入数据
 * @param[in] data  图片数据指针 (jpeg_shared_memory_t 结构体)
 * @param[in] len   数据长度 (不超过 32KB)
 * @retval  FSP_SUCCESS  成功
 * @retval  其他         失败
 **********************************************************************************************************************/
fsp_err_t W25Q256_SaveFallImage(const uint8_t *data, uint32_t len)
{
  fsp_err_t err;

  if (data == NULL || len == 0 || len > W25Q256_FALL_IMAGE_SIZE)
  {
    return FSP_ERR_INVALID_SIZE;
  }

  /* 1. 擦除最后 32KB 块 */
  err = W25Q256_EraseBlock32K(W25Q256_FALL_IMAGE_ADDR);
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("SaveFallImage: Erase failed: %d", err);
    return err;
  }

  /* 2. 写入数据 (W25Q256_WriteData 内部自动处理跨页) */
  err = W25Q256_WriteData(W25Q256_FALL_IMAGE_ADDR, data, len);
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("SaveFallImage: Write failed: %d", err);
    return err;
  }

  return FSP_SUCCESS;
}

/*******************************************************************************************************************//**
 * @brief   从 W25Q256 最后 32KB 读取跌倒图片 (3字节地址模式)
 *          上电时调用, 将上次的跌倒图片恢复到内存中
 * @param[out] data  图片数据缓冲区 (jpeg_shared_memory_t 结构体)
 * @param[in]  len   数据长度 (不超过 32KB)
 * @retval  FSP_SUCCESS  成功
 * @retval  其他         失败
 **********************************************************************************************************************/
fsp_err_t W25Q256_LoadFallImage(uint8_t *data, uint32_t len)
{
  if (data == NULL || len == 0 || len > W25Q256_FALL_IMAGE_SIZE)
  {
    return FSP_ERR_INVALID_SIZE;
  }

  return W25Q256_ReadData(W25Q256_FALL_IMAGE_ADDR, data, len);
}


