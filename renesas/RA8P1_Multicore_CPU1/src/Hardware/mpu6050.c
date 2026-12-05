#include "mpu6050.h"
#include "hal_data.h"
#include <math.h>

/*******************************************************************************************************************
 * MPU6050 7-bit I2C 从机地址
 ******************************************************************************************************************/
#define MPU6050_I2C_SLAVE_ADDR 0x68

/*******************************************************************************************************************
 * MPU6050寄存器地址
 ******************************************************************************************************************/
#define MPU6050_REG_SMPLRT_DIV 0x19
#define MPU6050_REG_CONFIG 0x1A
#define MPU6050_REG_GYRO_CONFIG 0x1B
#define MPU6050_REG_ACCEL_CONFIG 0x1C
#define MPU6050_REG_PWR_MGMT_1 0x6B
#define MPU6050_REG_ACCEL_XOUT_H 0x3B
#define MPU6050_REG_GYRO_XOUT_H 0x41
#define MPU6050_REG_WHO_AM_I 0x75
#define MPU6050_WHO_AM_I_VAL 0x68

/*******************************************************************************************************************
 * 互补滤波参数
 * ALPHA:  互补滤波系数, 越大越信任陀螺仪
 * DT:     采样周期 (125Hz -> 0.008s)
 * GYRO_SENSITIVITY: ±500°/s量程下 65.5 LSB/(°/s)
 ******************************************************************************************************************/
#define MPU6050_ALPHA 0.8f
#define MPU6050_DT 0.02f
#define MPU6050_GYRO_SENSITIVITY 65.5f

/* 移动检测参数 (数据输入频率 20Hz, 周期 50ms)
 * REF_SAMPLES:   建立基线的采样次数 (50次 × 50ms = 2.5s)
 * TILT_THRESH:   姿态角偏差阈值 (5°), roll/pitch 相对基线偏差>5°即触发
 * ACCEL_THRESH:  Z轴加速度相对基线偏差阈值 (~0.1g), 检测垂直方向线性加速度
 * ON_COUNT:      进入移动状态所需连续次数 (3次 = 150ms)
 * OFF_COUNT:     退出移动状态所需连续次数 (10次 = 500ms, 静止判定需更长时间)
 */
#define MPU6050_MOTION_REF_SAMPLES 50
#define MPU6050_MOTION_TILT_THRESH 5.0f
#define MPU6050_MOTION_ACCEL_THRESH 800
#define MPU6050_MOTION_ON_COUNT 3
#define MPU6050_MOTION_OFF_COUNT 10

static float s_roll_filt = 0.0f;
static float s_pitch_filt = 0.0f;

static uint8_t s_motion_state = 0; /* 0-静止, 1-移动 */
static int16_t s_motion_count = 0; /* 计数器: 正=超阈值次数, 负=低于阈值次数 */
static float s_roll_ref = 0.0f;    /* 基线 roll (度) */
static float s_pitch_ref = 0.0f;   /* 基线 pitch (度) */
static int16_t s_accel_z_ref = 0;  /* 基线 accel_z (LSB) */
static uint8_t s_ref_valid = 0;    /* 基线是否已建立 */
uint8_t g_init_motion_detect_flag = 0;

/*******************************************************************************************************************
 * I2C通信状态标志
 ******************************************************************************************************************/
static volatile uint8_t s_i2c_rx_complete = 0;
static volatile uint8_t s_i2c_tx_complete = 0;

/* I2C2 总线忙标志: 主循环(BH1750/AHT20)使用 I2C2_Write/Read 期间置1
 * 定时器中断中的 MPU6050_MotionDetect_Check 检测到此标志则跳过本次检测, 避免竞争
 * 中断执行期间主循环不会运行, 故中断侧无需置位 */
volatile uint8_t g_i2c2_busy = 0;

/*******************************************************************************************************************
 * @brief  I2C主机回调函数
 * @param  p_args: 回调参数
 * @retval 无
 ******************************************************************************************************************/
void g_i2c_master2_callback(i2c_master_callback_args_t *p_args)
{
  if (NULL == p_args)
  {
    return;
  }

  switch (p_args->event)
  {
  case I2C_MASTER_EVENT_RX_COMPLETE:
    s_i2c_rx_complete = 1;
    break;
  case I2C_MASTER_EVENT_TX_COMPLETE:
    s_i2c_tx_complete = 1;
    break;
  default:
    break;
  }
}

/*******************************************************************************************************************
 * @brief  向MPU6050指定寄存器写入一个字节
 * @param  reg: 寄存器地址
 * @param  val: 写入值
 * @retval 0: 成功, -1: 失败
 ******************************************************************************************************************/
static int MPU6050_WriteReg(uint8_t reg, uint8_t val)
{
  fsp_err_t err;
  uint8_t buf[2] = {reg, val};

  R_IIC_MASTER_SlaveAddressSet(&g_i2c_master2_ctrl, MPU6050_I2C_SLAVE_ADDR, I2C_MASTER_ADDR_MODE_7BIT);

  s_i2c_tx_complete = 0;
  err = R_IIC_MASTER_Write(&g_i2c_master2_ctrl, buf, 2, false);
  if (FSP_SUCCESS != err)
  {
    return -1;
  }
  uint8_t count = 255;
  while (!s_i2c_tx_complete)
  {
    R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MICROSECONDS);
    count--;
    if (count == 0)
    {
      return -1;  /* 超时 */
    }
  }
  return 0;
}

/*******************************************************************************************************************
 * @brief  从MPU6050指定寄存器连续读取多个字节
 * @param  reg: 起始寄存器地址
 * @param  buf: 读取数据存放缓冲区
 * @param  len: 读取长度
 * @retval 0: 成功, -1: 失败
 ******************************************************************************************************************/
static int MPU6050_ReadReg(uint8_t reg, uint8_t *buf, uint16_t len)
{
  fsp_err_t err;

  R_IIC_MASTER_SlaveAddressSet(&g_i2c_master2_ctrl, MPU6050_I2C_SLAVE_ADDR, I2C_MASTER_ADDR_MODE_7BIT);

  /* 先写寄存器地址 */
  s_i2c_tx_complete = 0;
  err = R_IIC_MASTER_Write(&g_i2c_master2_ctrl, &reg, 1, true);
  if (FSP_SUCCESS != err)
  {
    return -1;
  }
  uint8_t count = 255;
  while (!s_i2c_tx_complete)
  {
    R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MICROSECONDS);
    count--;
    if (count == 0)
    {
      return -1;  /* 超时 */
    }
  }

  /* 然后重复起始读数据 */
  s_i2c_rx_complete = 0;
  err = R_IIC_MASTER_Read(&g_i2c_master2_ctrl, buf, len, false);
  if (FSP_SUCCESS != err)
  {
    return -1;
  }
  count = 255;
  while (!s_i2c_rx_complete)
  {
    R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MICROSECONDS);
    count--;
    if (count == 0)
    {
      return -1;  /* 超时 */
    }
  }
  return 0;
}

/*******************************************************************************************************************
 * @brief  共享I2C总线写 (g_i2c_master2, 供同总线其他设备使用)
 * @param  slave: 7-bit 从机地址
 * @param  data: 待写入数据
 * @param  len:  数据长度
 * @retval 0: 成功, -1: 失败
 ******************************************************************************************************************/
int I2C2_Write(uint8_t slave, uint8_t *data, uint16_t len)
{
  fsp_err_t err;

  g_i2c2_busy = 1;  /* 标记总线忙, 阻止中断中 MPU6050 访问 */

  err = R_IIC_MASTER_SlaveAddressSet(&g_i2c_master2_ctrl, slave, I2C_MASTER_ADDR_MODE_7BIT);
  if (FSP_SUCCESS != err)
  {
    g_i2c2_busy = 0;
    return -1;
  }

  s_i2c_tx_complete = 0;
  err = R_IIC_MASTER_Write(&g_i2c_master2_ctrl, data, len, false);
  if (FSP_SUCCESS != err)
  {
    g_i2c2_busy = 0;
    return -1;
  }

  uint8_t count = 255;
  while (!s_i2c_tx_complete)
  {
    R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MICROSECONDS);
    count--;
    if (count == 0)
    {
      break;
    }
  }
  g_i2c2_busy = 0;
  return 0;
}

/*******************************************************************************************************************
 * @brief  共享I2C总线读 (g_i2c_master2, 供同总线其他设备使用)
 * @param  slave: 7-bit 从机地址
 * @param  buf:  读取数据存放缓冲区
 * @param  len:  读取长度
 * @retval 0: 成功, -1: 失败
 ******************************************************************************************************************/
int I2C2_Read(uint8_t slave, uint8_t *buf, uint16_t len)
{
  fsp_err_t err;

  g_i2c2_busy = 1;  /* 标记总线忙, 阻止中断中 MPU6050 访问 */

  err = R_IIC_MASTER_SlaveAddressSet(&g_i2c_master2_ctrl, slave, I2C_MASTER_ADDR_MODE_7BIT);
  if (FSP_SUCCESS != err)
  {
    g_i2c2_busy = 0;
    return -1;
  }

  s_i2c_rx_complete = 0;
  err = R_IIC_MASTER_Read(&g_i2c_master2_ctrl, buf, len, false);
  if (FSP_SUCCESS != err)
  {
    g_i2c2_busy = 0;
    return -1;
  }

  uint8_t count = 255;
  while (!s_i2c_rx_complete)
  {
    R_BSP_SoftwareDelay(50, BSP_DELAY_UNITS_MICROSECONDS);
    count--;
    if (count == 0)
    {
      break;
    }
  }
  g_i2c2_busy = 0;
  return 0;
}

/*******************************************************************************************************************
 * @brief  MPU6050初始化
 *         打开I2C -> 复位 -> WHO_AM_I校验 -> 唤醒 -> 配置采样率/量程
 *         带重试机制, 最多尝试 3 次
 * @retval 0: 成功, -1: 失败
 ******************************************************************************************************************/
int MPU6050_Init(void)
{
  fsp_err_t err;
  uint8_t who_am_i = 0;
  uint8_t retry;

  for (retry = 0; retry < 3; retry++)
  {
    /* 打开I2C主机 (已打开返回 FSP_ERR_ALREADY_OPEN, 视为成功) */
    err = R_IIC_MASTER_Open(&g_i2c_master2_ctrl, &g_i2c_master2_cfg);
    if (FSP_SUCCESS != err && FSP_ERR_ALREADY_OPEN != err)
    {
      R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
      continue;
    }

    /* 复位 MPU6050: PWR_MGMT_1 bit7=1, 等待稳定后继续 */
    MPU6050_WriteReg(MPU6050_REG_PWR_MGMT_1, 0x80);
    R_BSP_SoftwareDelay(100, BSP_DELAY_UNITS_MILLISECONDS);

    /* 唤醒: PWR_MGMT_1 = 0x00 (关闭睡眠, 使用内部8MHz时钟), 等待时钟稳定 */
    if (0 != MPU6050_WriteReg(MPU6050_REG_PWR_MGMT_1, 0x00))
    {
      R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
      continue;
    }
    R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);

    /* WHO_AM_I 校验, 确认设备在线 */
    if (0 != MPU6050_ReadReg(MPU6050_REG_WHO_AM_I, &who_am_i, 1))
    {
      R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
      continue;
    }
    if (who_am_i != MPU6050_WHO_AM_I_VAL)
    {
      R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
      continue;
    }

    /* 采样率分频: SMPLRT_DIV = 7 -> 1kHz / (1+7) = 125Hz */
    if (0 != MPU6050_WriteReg(MPU6050_REG_SMPLRT_DIV, 0x07))
    {
      continue;
    }

    /* 配置数字低通滤波: CONFIG = 0x03 -> ~44Hz带宽 */
    if (0 != MPU6050_WriteReg(MPU6050_REG_CONFIG, 0x03))
    {
      continue;
    }

    /* 陀螺仪量程: ±500°/s (GFS_SEL=1) */
    if (0 != MPU6050_WriteReg(MPU6050_REG_GYRO_CONFIG, 0x08))
    {
      continue;
    }

    /* 加速度计量程: ±4g (AFS_SEL=1) */
    if (0 != MPU6050_WriteReg(MPU6050_REG_ACCEL_CONFIG, 0x08))
    {
      continue;
    }
    LOG_INFO("MPU6050_Init: Success");
    return 0;  /* 全部配置成功 */
  }

  return -1;
}

/*******************************************************************************************************************
 * @brief  读取所有数据: 三轴加速度原始值、三轴陀螺仪原始值、Roll、Pitch
 *         加速度计算姿态角:
 *           Roll  = atan2(Ay, Az) * 180/π
 *           Pitch = atan2(-Ax, sqrt(Ay²+Az²)) * 180/π
 * @param  data: 输出数据指针
 * @retval 0: 成功, -1: 失败
 ******************************************************************************************************************/
int MPU6050_ReadAll(mpu6050_data_t *data)
{
  uint8_t buf[14];

  /* 从ACCEL_XOUT_H开始连续读取14字节(加速度6+温度2+陀螺仪6) */
  if (0 != MPU6050_ReadReg(MPU6050_REG_ACCEL_XOUT_H, buf, 14))
  {
    return -1;
  }

  /* 解析加速度原始值 (传感器倒装: 180°绕X轴翻转, Y/Z取反) */
  data->accel_x = (int16_t)((uint16_t)buf[0] << 8 | buf[1]);
  data->accel_y = (int16_t)(-(int16_t)((uint16_t)buf[2] << 8 | buf[3]));
  data->accel_z = (int16_t)(-(int16_t)((uint16_t)buf[4] << 8 | buf[5]));

  /* 解析陀螺仪原始值 (跳过2字节温度, Y/Z取反) */
  data->gyro_x = (int16_t)((uint16_t)buf[8] << 8 | buf[9]);
  data->gyro_y = (int16_t)(-(int16_t)((uint16_t)buf[10] << 8 | buf[11]));
  data->gyro_z = (int16_t)(-(int16_t)((uint16_t)buf[12] << 8 | buf[13]));

  /* 由加速度计算横滚角和俯仰角 */
  float ax = (float)data->accel_x;
  float ay = (float)data->accel_y;
  float az = (float)data->accel_z;

  float roll_accel = atan2f(ay, az) * 57.2957795f;
  float pitch_accel = atan2f(-ax, sqrtf(ay * ay + az * az)) * 57.2957795f;

  /* 陀螺仪角速度 (°/s) */
  float gx = (float)data->gyro_x / MPU6050_GYRO_SENSITIVITY;
  float gy = (float)data->gyro_y / MPU6050_GYRO_SENSITIVITY;

  /* 互补滤波: 融合陀螺仪积分(高频)和加速度角度(低频) */
  s_roll_filt = MPU6050_ALPHA * (s_roll_filt + gx * MPU6050_DT) + (1.0f - MPU6050_ALPHA) * roll_accel;
  s_pitch_filt = MPU6050_ALPHA * (s_pitch_filt + gy * MPU6050_DT) + (1.0f - MPU6050_ALPHA) * pitch_accel;

  data->roll = s_roll_filt;
  data->pitch = s_pitch_filt;

  return 0;
}

/*******************************************************************************************************************
 * @brief  仅读取横滚角、俯仰角和Z轴加速度 (互补滤波后)
 * @param  roll:    横滚角输出指针 (度)
 * @param  pitch:   俯仰角输出指针 (度)
 * @param  accel_z: Z轴加速度原始值输出指针 (倒装已取反, NULL则不输出)
 * @retval 0: 成功, -1: 失败
 ******************************************************************************************************************/
int MPU6050_ReadAngle(float *roll, float *pitch, int16_t *accel_z)
{
  uint8_t buf[14];

  if (0 != MPU6050_ReadReg(MPU6050_REG_ACCEL_XOUT_H, buf, 14))
  {
    return -1;
  }

  /* 传感器倒装: 180°绕X轴翻转, Y/Z取反 */
  int16_t ax_raw = (int16_t)((uint16_t)buf[0] << 8 | buf[1]);
  int16_t ay_raw = (int16_t)(-(int16_t)((uint16_t)buf[2] << 8 | buf[3]));
  int16_t az_raw = (int16_t)(-(int16_t)((uint16_t)buf[4] << 8 | buf[5]));
  int16_t gx_raw = (int16_t)((uint16_t)buf[8] << 8 | buf[9]);
  int16_t gy_raw = (int16_t)(-(int16_t)((uint16_t)buf[10] << 8 | buf[11]));

  /* 输出Z轴加速度 (已按倒装取反) */
  if (accel_z != NULL)
  {
    *accel_z = az_raw;
  }

  float ax = (float)ax_raw;
  float ay = (float)ay_raw;
  float az = (float)az_raw;

  float roll_accel = atan2f(ay, az) * 57.2957795f;
  float pitch_accel = atan2f(-ax, sqrtf(ay * ay + az * az)) * 57.2957795f;

  float gx = (float)gx_raw / MPU6050_GYRO_SENSITIVITY;
  float gy = (float)gy_raw / MPU6050_GYRO_SENSITIVITY;

  s_roll_filt = MPU6050_ALPHA * (s_roll_filt + gx * MPU6050_DT) + (1.0f - MPU6050_ALPHA) * roll_accel;
  s_pitch_filt = MPU6050_ALPHA * (s_pitch_filt + gy * MPU6050_DT) + (1.0f - MPU6050_ALPHA) * pitch_accel;

  *roll = s_roll_filt;
  *pitch = s_pitch_filt;

  return 0;
}

/*******************************************************************************************************************
 * @brief  移动检测初始化
 *         读取 50 次 MPU6050_ReadAngle 平均值作为基线参考 (roll/pitch/accel_z)
 *         调用时需保持设备静止, 整个过程约 0.5s (50次 × 10ms)
 * @retval 0-成功, -1-失败
 ******************************************************************************************************************/
void MPU6050_MotionDetect_Init(void)
{
  float roll_sum = 0.0f;
  float pitch_sum = 0.0f;
  int32_t accel_z_sum = 0;
  uint16_t valid_count = 0;

  s_ref_valid = 0;
  s_motion_state = 0;
  s_motion_count = 0;

  /* 读取 50 次数据平均建立基线 */
  for (uint16_t i = 0; i < MPU6050_MOTION_REF_SAMPLES; i++)
  {
    float roll, pitch;
    int16_t accel_z;

    if (0 == MPU6050_ReadAngle(&roll, &pitch, &accel_z))
    {
      roll_sum += roll;
      pitch_sum += pitch;
      accel_z_sum += accel_z;
      valid_count++;
    }
    R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS); /* 100Hz 采样间隔 */
  }

  if (valid_count > 0)
  {
    s_roll_ref = roll_sum / (float)valid_count;
    s_pitch_ref = pitch_sum / (float)valid_count;
    s_accel_z_ref = (int16_t)(accel_z_sum / (int32_t)valid_count);
    s_ref_valid = 1;
    g_init_motion_detect_flag = 1;
  }
}

/*******************************************************************************************************************
 * @brief  移动检测 (需按 20Hz 频率调用)
 *         内部完成: 读取 MPU6050_ReadAngle -> 与基线比较 -> 状态机去抖
 *         检测1: 姿态角偏差 - roll/pitch 相对基线偏差 > 20° (倾斜/姿态变化)
 *         检测2: 线性加速度  - accel_z 相对基线偏差 > 阈值 (垂直冲击/移动)
 *         任一触发即判定为移动
 * @retval 1-移动中, 0-静止, 0xFF-基线未建立或读取失败
 ******************************************************************************************************************/
uint8_t MPU6050_MotionDetect_Check(void)
{
  if (!s_ref_valid)
  {
    return 0xFF;
  }

  /* 主循环(BH1750/AHT20)正在使用 I2C2 总线时跳过本次检测, 避免竞争
   * 中断不能阻塞等待, 跳过一次(50ms)不影响检测准确性 */
  if (g_i2c2_busy)
  {
    return 0xFF;
  }

  static float roll, pitch;
  static int16_t accel_z;
  // LOG_INFO("roll: %.1f, pitch: %.1f, accel_z: %d", roll, pitch, accel_z);

  if (0 != MPU6050_ReadAngle(&roll, &pitch, &accel_z))
  {
    return 0xFF;
  }
  // LOG_INFO("roll: %.2f, pitch: %.2f, accel_z: %d", roll, pitch, accel_z);

  /* 检测1: 姿态角相对基线偏差 (倾斜/姿态变化) */
  float roll_diff = roll - s_roll_ref;
  if (roll_diff < 0.0f)
  {
    roll_diff = -roll_diff;
  }
  float pitch_diff = pitch - s_pitch_ref;
  if (pitch_diff < 0.0f)
  {
    pitch_diff = -pitch_diff;
  }

  /* 检测2: Z轴加速度相对基线偏差 (垂直方向线性加速度) */
  int32_t accel_diff = (int32_t)accel_z - (int32_t)s_accel_z_ref;
  if (accel_diff < 0)
  {
    accel_diff = -accel_diff;
  }

  /* 任一检测触发即为活动 */
  uint8_t active = (roll_diff > MPU6050_MOTION_TILT_THRESH) ||
                   (pitch_diff > MPU6050_MOTION_TILT_THRESH) ||
                   (accel_diff > MPU6050_MOTION_ACCEL_THRESH);

  if (active)
  {
    /* 检测到活动, 累加正计数 */
    if (s_motion_count < 0)
    {
      s_motion_count = 0;
    }
    s_motion_count++;
    if (s_motion_count >= MPU6050_MOTION_ON_COUNT)
    {
      s_motion_count = 0; /* 重置计数器 */
      s_motion_state = 1;
    }
  }
  else
  {
    /* 未检测到活动, 累加负计数 */
    if (s_motion_count > 0)
    {
      s_motion_count = 0;
    }
    s_motion_count--;
    if (s_motion_count <= -MPU6050_MOTION_OFF_COUNT)
    {
      s_motion_count = -MPU6050_MOTION_OFF_COUNT; /* 饱和 */
      s_motion_state = 0;
    }
  }

  return s_motion_state;
}

/*******************************************************************************************************************
 * @brief  清空移动检测计数器 s_motion_count 及状态
 *         用于外部复位去抖计数, 不影响已建立的基线参考
 ******************************************************************************************************************/
void MPU6050_MotionDetect_ResetCount(void)
{
  s_motion_count = 0;
  s_motion_state = 0;
}
