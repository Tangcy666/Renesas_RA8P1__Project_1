#include "AHT20.h"
#include "mpu6050.h"  /* I2C2_Write / I2C2_Read */
#include "hal_data.h"

/*******************************************************************************************************************
 * AHT20 温湿度传感器驱动
 * 与 MPU6050 共享 I2C 总线 (g_i2c_master2), 通过 I2C2_Write/I2C2_Read 访问
 *******************************************************************************************************************/

/*******************************************************************************************************************
 * @brief  AHT20 初始化 (需在 MPU6050_Init 之后调用, 复用已打开的 I2C 总线)
 *         上电等待 40ms, 检查校准使能位, 未校准则发送初始化指令
 * @retval 0: 成功, -1: 失败
 *******************************************************************************************************************/
int AHT20_Init(void)
{
  uint8_t status;

  /* 上电后等待 40ms */
  R_BSP_SoftwareDelay(40, BSP_DELAY_UNITS_MILLISECONDS);

  /* 读取状态字 (直接接收 1 字节, 无寄存器地址) */
  if (0 != I2C2_Read(AHT20_ADDRESS, &status, 1))
  {
    return -1;
  }

  /* 检查校准使能位 Bit[3], 不为 1 则发送初始化指令 */
  if ((status & 0x08) != 0x08)
  {
    uint8_t init_cmd[3] = {0xBE, 0x08, 0x00};
    if (0 != I2C2_Write(AHT20_ADDRESS, init_cmd, 3))
    {
      return -1;
    }
    R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  }

  return 0;
}

/*******************************************************************************************************************
 * @brief  读取温湿度
 *         内部完成: 触发测量 -> 等待75ms -> 读取6字节数据 -> 计算温湿度
 * @param  temperature: 温度输出指针 (℃)
 * @param  humidity:    湿度输出指针 (%RH)
 * @retval 0: 成功, -1: 失败
 *******************************************************************************************************************/
int AHT20_Read(float *temperature, float *humidity)
{
  uint8_t measure_cmd[3] = {0xAC, 0x33, 0x00};
  uint8_t data[6];

  /* 发送触发测量指令 */
  if (0 != I2C2_Write(AHT20_ADDRESS, measure_cmd, 3))
  {
    return -1;
  }

  /* 等待测量完成 (手册要求 75ms) */
  R_BSP_SoftwareDelay(75, BSP_DELAY_UNITS_MILLISECONDS);

  /* 接收 6 字节测量数据 */
  if (0 != I2C2_Read(AHT20_ADDRESS, data, 6))
  {
    return -1;
  }

  /* 检测忙状态 Bit[7], 为 0 表示数据有效 */
  if ((data[0] & 0x80) == 0x00)
  {
    uint32_t raw_h, raw_t;

    /* 湿度: data[1]<<12 | data[2]<<4 | data[3]>>4 (20-bit) */
    raw_h = ((uint32_t)data[1] << 12) |
            ((uint32_t)data[2] << 4) |
            ((uint32_t)data[3] >> 4);
    *humidity = (float)raw_h * 100.0f / 1048576.0f;  /* 1 << 20 = 1048576 */

    /* 温度: (data[3]&0x0F)<<16 | data[4]<<8 | data[5] (20-bit) */
    raw_t = (((uint32_t)(data[3] & 0x0F)) << 16) |
            ((uint32_t)data[4] << 8) |
            ((uint32_t)data[5]);
    *temperature = (float)raw_t * 200.0f / 1048576.0f - 50.0f;

    return 0;
  }

  return -1;  /* 设备忙, 数据无效 */
}
