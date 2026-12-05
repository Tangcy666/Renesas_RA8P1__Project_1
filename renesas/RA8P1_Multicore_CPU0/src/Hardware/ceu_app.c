#include "ceu_app.h"
#include "Software/logging.h"
#include "SysTick.h"

// RGB888缓冲区需预分配: 256*192*3 = 147456 bytes
uint8_t g_rgb_buf[CUSTOM_256x192_WIDTH * CUSTOM_256x192_HEIGHT * 3];

// #include <stdint.h>
// #include <arm_mve.h>

// // BT.601 全范围定点系数，与原逻辑完全一致
// #define YUV2RGB_COEF_VR 359
// #define YUV2RGB_COEF_UG 88
// #define YUV2RGB_COEF_VG 183
// #define YUV2RGB_COEF_UB 454

// // 尾像素饱和函数
// static inline uint8_t saturate_uint8(int32_t val)
// {
//   if (val > 255)
//     return 255;
//   if (val < 0)
//     return 0;
//   return (uint8_t)val;
// }

// /**
//  * @brief  内部辅助：将8个16位有符号数饱和转换为8个连续的8位无符号数
//  * @note   MVE 窄化指令默认结果分散在0-3和12-15字节，此函数重排为连续的低8字节
//  */
// static inline uint8x16_t s16_to_u8_continuous(int16x8_t src)
// {
//   uint8x16_t dst = vdupq_n_u8(0);
//   dst = vqmovunb_s16(dst, src); // 低4个16位 → 字节0-3
//   dst = vqmovunt_s16(dst, src); // 高4个16位 → 字节12-15

//   // 查表重排，将分散的8个字节整理到低8位连续存放
//   const uint8x16_t rearrange_idx = {0, 1, 2, 3, 12, 13, 14, 15, 0, 0, 0, 0, 0, 0, 0, 0};
//   return vtblq_u8(dst, rearrange_idx);
// }

// /**
//  * @brief  内部辅助：单组8像素的YUV→RGB增量计算
//  */
// static inline void calc_delta(int16x8_t u_s16, int16x8_t v_s16,
//                               int16_t coef_ug, int16_t coef_vg,
//                               int16_t coef_vr, int16_t coef_ub,
//                               int16x8_t *r_delta, int16x8_t *g_delta, int16x8_t *b_delta)
// {
//   // ========== 低4路运算（b后缀） ==========
//   int32x4_t r_low = vmullb_s16(v_s16, vdupq_n_s16(coef_vr));
//   int32x4_t g_low = vmullb_s16(u_s16, vdupq_n_s16(coef_ug));
//   g_low = vmlalb_s16(g_low, v_s16, vdupq_n_s16(coef_vg));
//   int32x4_t b_low = vmullb_s16(u_s16, vdupq_n_s16(coef_ub));

//   // ========== 高4路运算（t后缀） ==========
//   int32x4_t r_high = vmullt_s16(v_s16, vdupq_n_s16(coef_vr));
//   int32x4_t g_high = vmullt_s16(u_s16, vdupq_n_s16(coef_ug));
//   g_high = vmlalt_s16(g_high, v_s16, vdupq_n_s16(coef_vg));
//   int32x4_t b_high = vmullt_s16(u_s16, vdupq_n_s16(coef_ub));

//   // 右移8位 + 饱和窄化，合并为完整的8个16位增量
//   *r_delta = vdupq_n_s16(0);
//   *r_delta = vqmovnb_s32(*r_delta, vshrq_n_s32(r_low, 8));
//   *r_delta = vqmovnt_s32(*r_delta, vshrq_n_s32(r_high, 8));

//   *g_delta = vdupq_n_s16(0);
//   *g_delta = vqmovnb_s32(*g_delta, vshrq_n_s32(g_low, 8));
//   *g_delta = vqmovnt_s32(*g_delta, vshrq_n_s32(g_high, 8));

//   *b_delta = vdupq_n_s16(0);
//   *b_delta = vqmovnb_s32(*b_delta, vshrq_n_s32(b_low, 8));
//   *b_delta = vqmovnt_s32(*b_delta, vshrq_n_s32(b_high, 8));
// }

// /**
//  * @brief  YUV422 (YUYV) 转 RGB888 Helium优化版
//  * @note   单次循环处理16个像素，适配RA8P1 Cortex-M85 MVE 128位向量架构
//  */
// void yuv422_yuyv_to_rgb888(const uint8_t *p_yuyv, uint8_t *p_rgb, uint32_t width, uint32_t height)
// {
//   uint32_t total_pixels = width * height;
//   uint32_t i = 0;

//   const int16_t coef_vr = YUV2RGB_COEF_VR;
//   const int16_t coef_ug = YUV2RGB_COEF_UG;
//   const int16_t coef_vg = YUV2RGB_COEF_VG;
//   const int16_t coef_ub = YUV2RGB_COEF_UB;

//   // ========== 主循环：一次并行处理16个像素（32字节YUYV输入，48字节RGB输出） ==========
//   for (; i + 16 <= total_pixels; i += 16)
//   {
//     // 1. 加载32字节YUYV，硬件解交织分离Y分量和UV交错分量
//     uint8x16x2_t yuv_pack = vld2q_u8(p_yuyv);
//     uint8x16_t y_vec = yuv_pack.val[0];  // 16个连续Y分量
//     uint8x16_t uv_vec = yuv_pack.val[1]; // 16个交错UV分量
//     p_yuyv += 32;

//     // 2. 分离U、V分量（各8个），并逐元素重复一次，匹配16个像素
//     uint8x16_t u_half = vuzp1q_u8(uv_vec, uv_vec);
//     uint8x16_t v_half = vuzp2q_u8(uv_vec, uv_vec);
//     uint8x16_t u_full = vzip1q_u8(u_half, u_half); // U0,U0,U1,U1...U7,U7
//     uint8x16_t v_full = vzip1q_u8(v_half, v_half); // V0,V0,V1,V1...V7,V7

//     // 3. 拆分高低8个像素，同步从8位加宽到16位
//     uint16x8_t y_low_u16 = vmovlbq_u8(y_vec);
//     uint16x8_t u_low_u16 = vmovlbq_u8(u_full);
//     uint16x8_t v_low_u16 = vmovlbq_u8(v_full);
//     uint16x8_t y_high_u16 = vmovltq_u8(y_vec);
//     uint16x8_t u_high_u16 = vmovltq_u8(u_full);
//     uint16x8_t v_high_u16 = vmovltq_u8(v_full);

//     // 4. 转有符号，UV分量去除128直流偏移
//     int16x8_t y_low_s16 = vreinterpretq_s16_u16(y_low_u16);
//     int16x8_t u_low_s16 = vreinterpretq_s16_u16(u_low_u16) - vdupq_n_s16(128);
//     int16x8_t v_low_s16 = vreinterpretq_s16_u16(v_low_u16) - vdupq_n_s16(128);
//     int16x8_t y_high_s16 = vreinterpretq_s16_u16(y_high_u16);
//     int16x8_t u_high_s16 = vreinterpretq_s16_u16(u_high_u16) - vdupq_n_s16(128);
//     int16x8_t v_high_s16 = vreinterpretq_s16_u16(v_high_u16) - vdupq_n_s16(128);

//     // 5. 计算定点乘法增量
//     int16x8_t r_low_delta, g_low_delta, b_low_delta;
//     int16x8_t r_high_delta, g_high_delta, b_high_delta;
//     calc_delta(u_low_s16, v_low_s16, coef_ug, coef_vg, coef_vr, coef_ub,
//                &r_low_delta, &g_low_delta, &b_low_delta);
//     calc_delta(u_high_s16, v_high_s16, coef_ug, coef_vg, coef_vr, coef_ub,
//                &r_high_delta, &g_high_delta, &b_high_delta);

//     // 6. 计算最终RGB值，饱和窄化为8位
//     int16x8_t r_low_s16 = y_low_s16 + r_low_delta;
//     int16x8_t g_low_s16 = y_low_s16 - g_low_delta;
//     int16x8_t b_low_s16 = y_low_s16 + b_low_delta;
//     int16x8_t r_high_s16 = y_high_s16 + r_high_delta;
//     int16x8_t g_high_s16 = y_high_s16 - g_high_delta;
//     int16x8_t b_high_s16 = y_high_s16 + b_high_delta;

//     uint8x16_t r_low_u8 = s16_to_u8_continuous(r_low_s16);
//     uint8x16_t g_low_u8 = s16_to_u8_continuous(g_low_s16);
//     uint8x16_t b_low_u8 = s16_to_u8_continuous(b_low_s16);
//     uint8x16_t r_high_u8 = s16_to_u8_continuous(r_high_s16);
//     uint8x16_t g_high_u8 = s16_to_u8_continuous(g_high_s16);
//     uint8x16_t b_high_u8 = s16_to_u8_continuous(b_high_s16);

//     // 7. 合并高低组，得到16个连续的R/G/B分量
//     const uint8x16_t merge_idx = {0, 1, 2, 3, 4, 5, 6, 7, 16, 17, 18, 19, 20, 21, 22, 23};
//     uint8x16_t r_u8 = vtbl2q_u8((uint8x16x2_t){r_low_u8, r_high_u8}, merge_idx);
//     uint8x16_t g_u8 = vtbl2q_u8((uint8x16x2_t){g_low_u8, g_high_u8}, merge_idx);
//     uint8x16_t b_u8 = vtbl2q_u8((uint8x16x2_t){b_low_u8, b_high_u8}, merge_idx);

//     // 8. 硬件交错打包为RGB888格式，一次性写入48字节
//     vst3q_u8(p_rgb, (uint8x16x3_t){r_u8, g_u8, b_u8});
//     p_rgb += 48;
//   }

//   // ========== 尾像素处理：不足16个像素时用通用逻辑兜底 ==========
//   for (; i < total_pixels; i += 2)
//   {
//     int32_t y0 = p_yuyv[0];
//     int32_t u = p_yuyv[1] - 128;
//     int32_t y1 = p_yuyv[2];
//     int32_t v = p_yuyv[3] - 128;
//     p_yuyv += 4;

//     int32_t r_delta = (coef_vr * v) >> 8;
//     int32_t g_delta = (coef_ug * u + coef_vg * v) >> 8;
//     int32_t b_delta = (coef_ub * u) >> 8;

//     p_rgb[0] = saturate_uint8(y0 + r_delta);
//     p_rgb[1] = saturate_uint8(y0 - g_delta);
//     p_rgb[2] = saturate_uint8(y0 + b_delta);

//     p_rgb[3] = saturate_uint8(y1 + r_delta);
//     p_rgb[4] = saturate_uint8(y1 - g_delta);
//     p_rgb[5] = saturate_uint8(y1 + b_delta);
//     p_rgb += 6;
//   }
// }

#include <stdint.h>

// BT.601 全范围 YUV→RGB 定点系数（Q8格式，放大2^8=256倍）
#define YUV2RGB_COEF_VR 359 // 对应公式系数 1.402
#define YUV2RGB_COEF_UG 88  // 对应公式系数 0.34414
#define YUV2RGB_COEF_VG 183 // 对应公式系数 0.71414
#define YUV2RGB_COEF_UB 454 // 对应公式系数 1.772

// 像素值饱和截断到 0~255 范围
static inline uint8_t saturate_uint8(int32_t val)
{
  if (val > 255)
    return 255;
  if (val < 0)
    return 0;
  return (uint8_t)val;
}

/**
 * @brief  YUV422 (YUYV打包格式) 转 RGB888
 * @param  p_yuyv  输入YUYV数据，字节顺序：Y0 U Y1 V Y2 U Y3 V ...
 * @param  p_rgb   输出RGB888数据，字节顺序：R0 G0 B0 R1 G1 B1 ...
 * @param  width   图像宽度（像素数，建议为偶数）
 * @param  height  图像高度（行数）
 */
void yuv422_yuyv_to_rgb888(const uint8_t *p_yuyv, uint8_t *p_rgb, uint32_t width, uint32_t height)
{
  uint32_t total_pixels = width * height;
  const uint8_t *src = p_yuyv;
  uint8_t *dst = p_rgb;

  // 每4字节YUYV对应2个像素，按组批量处理
  for (uint32_t i = 0; i < total_pixels; i += 2)
  {
    // 读取一组YUYV分量，U/V去除128直流偏移
    int32_t y0 = src[0];
    int32_t u = src[1] - 128;
    int32_t y1 = src[2];
    int32_t v = src[3] - 128;
    src += 4;

    // 预计算公共增量（两个像素共享UV，仅计算一次）
    int32_t r_delta = (YUV2RGB_COEF_VR * v) >> 8;
    int32_t g_delta = (YUV2RGB_COEF_UG * u + YUV2RGB_COEF_VG * v) >> 8;
    int32_t b_delta = (YUV2RGB_COEF_UB * u) >> 8;

    // 第一个像素输出
    dst[0] = saturate_uint8(y0 + r_delta);
    dst[1] = saturate_uint8(y0 - g_delta);
    dst[2] = saturate_uint8(y0 + b_delta);

    // 第二个像素输出
    dst[3] = saturate_uint8(y1 + r_delta);
    dst[4] = saturate_uint8(y1 - g_delta);
    dst[5] = saturate_uint8(y1 + b_delta);
    dst += 6;
  }
}

uint8_t g_image_buf_qvga[CUSTOM_256x192_WIDTH * CUSTOM_256x192_HEIGHT * CAMERA_BYTES_PER_PIXEL] BSP_ALIGN_VARIABLE(8);
uint8_t g_image_buf_b[CUSTOM_256x192_WIDTH * CUSTOM_256x192_HEIGHT * CAMERA_BYTES_PER_PIXEL] BSP_ALIGN_VARIABLE(8);
volatile bool g_ceu_capture_done = false;
volatile uint32_t g_ceu_hd_count = 0;
volatile uint32_t g_ceu_vd_count = 0;
volatile uint32_t g_ceu_error_event = 0;

/* 连续捕获 (双缓冲 ping-pong) */
volatile bool g_frame_ready = false;
volatile uint8_t *g_ready_buf = NULL;
static uint8_t *s_capture_buf = g_image_buf_qvga;  /* CEU 当前正在写入的缓冲区 */

void ceu_reset_counters(void)
{
  g_ceu_capture_done = false;
  g_ceu_hd_count = 0;
  g_ceu_vd_count = 0;
  g_ceu_error_event = 0;
}

fsp_err_t ceu_capture_init(void)
{
  fsp_err_t err;

  err = R_CEU_Open(&g_ceu0_ctrl, &g_ceu0_cfg);
  if (FSP_SUCCESS != err)
  {
    LOG_ERROR("R_CEU_Open failed: 0x%08X", (unsigned int)err);
  }

  return err;
}

fsp_err_t ceu_capture_start(uint8_t *p_buf)
{
  ceu_reset_counters();
  return R_CEU_CaptureStart(&g_ceu0_ctrl, p_buf);
}

fsp_err_t ceu_capture_wait(void)
{
  uint32_t timeout_count = CEU_CAPTURE_TIMEOUT_MS;

  while (!g_ceu_capture_done)
  {
    R_BSP_SoftwareDelay(1U, BSP_DELAY_UNITS_MILLISECONDS);
    timeout_count--;

    if (0U == timeout_count)
    {
      R_CEU_Close(&g_ceu0_ctrl);
      return FSP_ERR_TIMEOUT;
    }

    if (g_ceu_error_event != 0)
    {
      R_CEU_Close(&g_ceu0_ctrl);
      return FSP_ERR_OVERFLOW;
    }
  }

  return FSP_SUCCESS;
}

fsp_err_t ceu_capture_close(void)
{
  return R_CEU_Close(&g_ceu0_ctrl);
}

fsp_err_t ceu_continuous_start(void)
{
  ceu_reset_counters();
  g_frame_ready = false;
  g_ready_buf = NULL;
  s_capture_buf = g_image_buf_qvga;
  return R_CEU_CaptureStart(&g_ceu0_ctrl, s_capture_buf);
}

fsp_err_t camera_init_main(void)
{
  /* Step 1: 打开I2C (IIC0 -> OV5640 SCCB) */
  fsp_err_t err;
  err = R_IIC_MASTER_Open(&g_i2c_master0_ctrl, &g_i2c_master0_cfg);
  if (FSP_SUCCESS != err)
  {
    LOG_ERROR("R_IIC_MASTER_Open failed: 0x%08X", (unsigned int)err);
    __BKPT(0);
  }
  LOG_INFO("I2C opened (addr=0x%02X)", OV5640_I2C_SLAVE_ADDR);

  /* Step 2: 初始化OV5640摄像头核心 */
  LOG_INFO("Initializing OV5640...");
  err = camera_open();
  if (FSP_SUCCESS != err)
  {
    LOG_ERROR("camera_open failed: 0x%08X", (unsigned int)err);
    __BKPT(0);
  }

  /* 读取并显示Chip ID */
  uint16_t chip_id = 0;
  err = camera_read_id(&chip_id);
  if (FSP_SUCCESS == err)
  {
    LOG_INFO("OV5640 ID = 0x%04X (期望: 0x5640)", chip_id);
  }
  else
  {
    LOG_WARN("camera_read_id failed");
  }

  /* Step 3: 设置分辨率 (256x192 @ 7.5fps, PCLK~28MHz) */
  err = camera_set_256x192_7_5fps();
  if (FSP_SUCCESS != err)
  {
    LOG_ERROR("camera_set_256x192_7_5fps failed: 0x%08X", (unsigned int)err);
    __BKPT(0);
  }

  /* Step 4: 唤醒传感器 */
  err = camera_wakeup();
  if (FSP_SUCCESS != err)
  {
    LOG_ERROR("camera_wakeup failed: 0x%08X", (unsigned int)err);
    __BKPT(0);
  }

  /* 关键: 必须等待传感器稳定输出PCLK后再初始化CEU */
  LOG_INFO("Waiting for sensor to stabilize...");
  R_BSP_SoftwareDelay(200U, BSP_DELAY_UNITS_MILLISECONDS);

  /* Step 5: 初始化CEU接口 */
  err = ceu_capture_init();
  if (FSP_SUCCESS != err)
  {
    LOG_ERROR("ceu_capture_init failed: 0x%08X", (unsigned int)err);
    __BKPT(0);
  }
  LOG_INFO("CEU initialized");
  return err;
}

void g_ceu0_callback(capture_callback_args_t *p_args)
{
  if (NULL == p_args)
    return;

  capture_event_t evt = p_args->event;

  if (evt & CEU_EVENT_FRAME_END)
  {
    g_ceu_capture_done = true;

    /* 连续捕获: 切换缓冲区并立即启动下一帧捕获 */
    uint8_t *completed_buf = s_capture_buf;
    s_capture_buf = (s_capture_buf == g_image_buf_qvga) ? g_image_buf_b : g_image_buf_qvga;
    R_CEU_CaptureStart(&g_ceu0_ctrl, s_capture_buf);

    /* 如果主循环已消费上一帧, 交付新帧; 否则丢弃 (NPU 跟不上) */
    if (!g_frame_ready)
    {
      g_ready_buf = completed_buf;
      g_frame_ready = true;
    }
  }

  if (evt & CEU_EVENT_CRAM_OVERFLOW)
  {
    g_ceu_error_event = evt;
    LOG_ERROR("CEU CRAM overflow!");
  }

  if (evt & CEU_EVENT_HD)
  {
    g_ceu_hd_count++;
  }

  if (evt & CEU_EVENT_VD)
  {
    g_ceu_vd_count++;
  }
}

/* ============================================================ */
/* JPEG 编码器: 基于 JPEGENC-1.1.0 (BitBank) 库                 */
/*   YUV422 (YUYV) → 标准 JPEG (4:2:0)                          */
/*   移植自 example/JPEGENC-1.1.0, 替换原有手写 DCT/Huffman 实现 */
/*   对外接口 (JPEG_Encoder_Init / YUV422_To_JPEG) 保持不变      */
/* ============================================================ */

/* 选择 JPEGENC.h 的标准库代码路径 (非 Arduino 平台, 避免 #include <Arduino.h>) */
#define MICROPY_PY_SENSOR 1
#include "JPEGENC.h"
/* 包含 JPEGENC 库实现 (纯 C 代码, 仅在本翻译单元内编译) */
#include "jpegenc.inl"

/* JPEG 编码质量配置 (JPEGENC 库固定三档, 二者需成对修改)
 *   JPEGE_Q_LOW  -> JPEG_QUALITY_VALUE = 25U
 *   JPEGE_Q_MED  -> JPEG_QUALITY_VALUE = 50U
 *   JPEGE_Q_HIGH -> JPEG_QUALITY_VALUE = 90U
 */
#define JPEG_QUALITY_LEVEL   JPEGE_Q_MED
#define JPEG_QUALITY_VALUE   50U

/**
 * @brief  JPEG 编码器初始化
 * @note   JPEGENC 库在 JPEGEncodeBegin() 内部按质量因子构建量化表与 Huffman 表,
 *         无需预先初始化; 此函数保留以兼容原有调用接口
 */
void JPEG_Encoder_Init(void)
{
}

/**
 * @brief  YUV422 (YUYV) → JPEG 编码, 存入共享内存结构体
 * @param  yuyv      YUV422 YUYV 格式输入缓冲区
 * @param  width     图像宽度 (像素)
 * @param  height    图像高度 (像素)
 * @param  jpeg_mem  JPEG 共享内存结构体指针 (31KB 数据区 + 1KB 信息区)
 * @retval 0=成功, -1=失败 (缓冲区溢出等)
 */
int YUV422_To_JPEG(const uint8_t *yuyv, uint32_t width, uint32_t height,
                   jpeg_shared_memory_t *jpeg_mem)
{
  if (yuyv == NULL || jpeg_mem == NULL)
    return -1;
  if (width == 0 || height == 0)
    return -1;

  /* 使用 static 避免 ~3KB 的 JPEGE_IMAGE 结构体占用栈空间 (单线程调用, 非可重入安全) */
  static JPEGE_IMAGE jpeg;
  JPEGENCODE encode;

  /* 初始化编码器: 输出指向共享内存图片数据区 */
  memset(&jpeg, 0, sizeof(jpeg));
  jpeg.pOutput     = jpeg_mem->image_data;
  jpeg.iBufferSize = (int)JPEG_IMAGE_DATA_SIZE;
  jpeg.pHighWater  = &jpeg_mem->image_data[JPEG_IMAGE_DATA_SIZE - 512U];

  /* 开始编码: YUV422 输入, 4:2:0 子采样, 质量由 JPEG_QUALITY_LEVEL 指定 */
  int rc = JPEGEncodeBegin(&jpeg, &encode, (int)width, (int)height,
                           (uint8_t)JPEGE_PIXEL_YUV422,
                           (uint8_t)JPEGE_SUBSAMPLE_420,
                           (uint8_t)JPEG_QUALITY_LEVEL);
  if (rc != JPEGE_SUCCESS)
    return -1;

  /* 编码整帧: pitch = width*2 (YUYV 每像素平均 2 字节) */
  rc = JPEGAddFrame(&jpeg, &encode, (uint8_t *)yuyv, (int)(width * 2U));
  if (rc != JPEGE_SUCCESS)
    return -1;

  /* 结束编码 (写入 EOI), 返回压缩数据总长度 */
  int data_size = JPEGEncodeEnd(&jpeg);
  if (data_size <= 0)
    return -1;

  /* 填充图片信息 */
  jpeg_mem->info.magic     = 0x4A504547U; /* "JPEG" */
  jpeg_mem->info.has_data  = 1U;
  jpeg_mem->info.data_len  = (uint32_t)data_size;
  jpeg_mem->info.width     = width;
  jpeg_mem->info.height    = height;
  jpeg_mem->info.format    = JPEG_FORMAT_JPEG;
  jpeg_mem->info.quality   = JPEG_QUALITY_VALUE;
  /* 时间戳同步自 g_shared_mem_Print.timestamp ("YYYYMMDD HH:MM:SS") */
  strncpy(jpeg_mem->info.timestamp, g_shared_mem_Print.timestamp,
          sizeof(jpeg_mem->info.timestamp) - 1U);
  jpeg_mem->info.timestamp[sizeof(jpeg_mem->info.timestamp) - 1U] = '\0';
  jpeg_mem->info.frame_id  = 0U;

  return 0;
}
