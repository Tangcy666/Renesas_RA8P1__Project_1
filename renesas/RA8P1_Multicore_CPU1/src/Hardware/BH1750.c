#include "BH1750.h"
#include "mpu6050.h"  /* I2C2_Write / I2C2_Read */
#include "hal_data.h"

/*******************************************************************************************************************
 * BH1750FVI 光照传感器驱动
 * 与 MPU6050 共享 I2C 总线 (g_i2c_master2), 通过 I2C2_Write/I2C2_Read 访问
 *******************************************************************************************************************/

/* 当前使用的从机地址 (默认 ADDR->GND, 探测失败后切换到 ADDR->VCC) */
static uint8_t s_bh1750_addr = BH1750_ADDRESS_GND;

/*******************************************************************************************************************
 * @brief  BH1750 初始化 (需在 MPU6050_Init 之后调用, 复用已打开的 I2C 总线)
 *         依次尝试 ADDR->GND 和 ADDR->VCC 两个地址, 确定实际连接的设备
 * @retval 0: 成功, -1: 失败 (两个地址均无应答)
 *******************************************************************************************************************/
int BH1750_Init(void)
{
  uint8_t cmd_power_on = BH1750_POWER_ON;

  /* 尝试 ADDR->GND */
  s_bh1750_addr = BH1750_ADDRESS_GND;
  R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  if (0 == I2C2_Write(s_bh1750_addr, &cmd_power_on, 1))
  {
    return 0;
  }

  /* 尝试 ADDR->VCC */
  s_bh1750_addr = BH1750_ADDRESS_VCC;
  R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  if (0 == I2C2_Write(s_bh1750_addr, &cmd_power_on, 1))
  {
    return 0;
  }

  s_bh1750_addr = BH1750_ADDRESS_GND;  /* 恢复默认 */
  return -1;
}

/*******************************************************************************************************************
 * @brief  读取光照值
 *         使用单次高分辨率模式: 通电 -> 触发测量 -> 等待120ms -> 读取2字节
 * @retval 光照值 (lux), 负数表示失败
 *******************************************************************************************************************/
float BH1750_ReadLight(void)
{
  uint8_t cmd;
  uint8_t data[2];
  uint16_t raw;

  /* 通电 */
  cmd = BH1750_POWER_ON;
  if (0 != I2C2_Write(s_bh1750_addr, &cmd, 1))
  {
    return -1.0f;
  }

  /* 触发单次高分辨率测量 */
  cmd = BH1750_ONE_H_RES;
  if (0 != I2C2_Write(s_bh1750_addr, &cmd, 1))
  {
    return -1.0f;
  }

  /* 等待测量完成 (高分辨率模式最大 120ms) */
  R_BSP_SoftwareDelay(120, BSP_DELAY_UNITS_MILLISECONDS);

  /* 读取 2 字节数据 */
  if (0 != I2C2_Read(s_bh1750_addr, data, 2))
  {
    return -1.0f;
  }

  /* 拼接 16 位原始数据, 计算光照值: raw / 1.2 */
  raw = (uint16_t)((uint16_t)data[0] << 8 | data[1]);
  return (float)raw / 1.2f;
}
