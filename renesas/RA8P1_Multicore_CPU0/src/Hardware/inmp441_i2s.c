#include "inmp441_i2s.h"
#include "Software/gcc_phat.h"
#include "Software/log_mel.h"
#include "Software/g_data.h"
#include "Software/logging.h"
#include "Hardware/SysTick.h"
#include "Hardware/sg90.h"

/* ====== Ping-Pong 双缓冲 ======
 * buf_a / buf_b: 两个独立缓冲区, DMA 交替写入
 * active_buf:    当前 DMA 写入的缓冲区 (0=a, 1=b)
 * full_buf:      刚填满等待主循环处理的缓冲区指针 (NULL 表示无)
 *
 * 时序:
 *   Init 启动 DMA → buf_a
 *   回调1 (a满): full=a, 启动 DMA → buf_b
 *   主循环:       GetFullBuffer() 取出 a 处理 (DMA 同时写 b)
 *   回调2 (b满): full=b, 启动 DMA → buf_a
 *   主循环:       GetFullBuffer() 取出 b 处理 (DMA 同时写 a)
 *   ...
 */
static uint32_t buf_a[INMP441_I2S_BUFFER_SIZE];
static uint32_t buf_b[INMP441_I2S_BUFFER_SIZE];

static volatile uint8_t active_idx = 0;             /* 当前 DMA 写入: 0=a, 1=b */
static volatile uint32_t *volatile full_buf = NULL; /* 填满待取的缓冲区 */

/* ====== 音频处理模块的上下文 (static global, 避免占用栈) ====== */
static g_data_audio_t g_audio_left;  /* 左声道三段环形缓冲 */
static g_data_audio_t g_audio_right; /* 右声道三段环形缓冲 */
static logmel_context_t g_logmel;    /* Log-Mel 提取器 */

/* 98 x 40 x 3 特征缓冲区: 每 98 帧拷贝一次, 3 通道复制同一份 Log-Mel */
float g_feature_3[LOGMEL_FRAME_COUNT * LOGMEL_MEL_BINS * 3];
volatile uint8_t g_feature_3_flag = 0;

/* 98 x 40 x 1 特征缓冲区: 每 98 帧拷贝一次, 1 通道 */
int8_t g_feature_1[LOGMEL_FRAME_COUNT * LOGMEL_MEL_BINS];
volatile uint8_t g_feature_1_flag = 0;

/* DSCNN 输入量化参数 (由 i2s_audio_data_handler_init 从 json/quantization_params.json 加载)
 *   供 i2s_audio_data_handler() 的 LogMel_CopyWindowInt8() 使用 */
static float32_t g_dscnn_input_scale = 0.0f;
static int32_t g_dscnn_input_zero_point = 0;

uint8_t INMP441_I2S_Init(void)
{
  fsp_err_t err;

  err = R_GPT_Open(&g_timer2_ctrl, &g_timer2_cfg);
  if (err != FSP_SUCCESS)
  {
    return 1;
  }
  err = R_GPT_Start(&g_timer2_ctrl);
  if (err != FSP_SUCCESS)
  {
    return 1;
  }
  err = R_SSI_Open(&g_i2s1_ctrl, &g_i2s1_cfg);
  if (err != FSP_SUCCESS)
  {
    return 1;
  }

  err = R_DTC_Open(&g_dtc_i2s1_rx_ctrl, &g_dtc_i2s1_rx_cfg);
  if (err != FSP_SUCCESS)
  {
    return 1;
  }
  err = R_DTC_Enable(&g_dtc_i2s1_rx_ctrl);
  if (err != FSP_SUCCESS)
  {
    return 1;
  }

  return 0;
}

uint8_t INMP441_I2S_Start(void)
{
  active_idx = 0;
  full_buf = NULL;
  fsp_err_t i2s_err = R_SSI_Read(&g_i2s1_ctrl, buf_a,
                                 INMP441_I2S_BUFFER_SIZE * 4);
  if (i2s_err != FSP_SUCCESS)
  {
    return 1;
  }
  return 0;
}

uint8_t INMP441_I2S_Stop(void)
{
  fsp_err_t err;
  err = R_SSI_Stop(&g_i2s1_ctrl);
  if (err != FSP_SUCCESS)
  {
    return 1;
  }
  err = R_GPT_Stop(&g_timer2_ctrl);
  if (err != FSP_SUCCESS)
  {
    return 1;
  }
  return 0;
}

uint8_t INMP441_I2S_IsRxFull(void)
{
  return (full_buf != NULL) ? 1 : 0;
}

uint32_t *INMP441_I2S_GetFullBuffer(void)
{
  /* 原子地取出指针并清除标志
   * 注意: 若主循环处理过慢, 下一次回调会覆盖 full_buf (丢一帧), 但不会数据损坏 */
  uint32_t *buf = (uint32_t *)full_buf;
  full_buf = NULL;
  return buf;
}

/**
 * @brief 将24位小端PCM数据转换为32位有符号整数
 * @param pcm24 指向3字节24位数据的指针（小端序）
 * @return 扩展后的32位有符号整数
 */
int32_t convert24bitTo32bit(const uint8_t pcm24[3])
{
  // 组合成24位无符号数（低24位有效）
  uint32_t temp = pcm24[0] | ((uint32_t)pcm24[1] << 8) | ((uint32_t)pcm24[2] << 16);

  // 判断符号位（第23位）
  if (temp & 0x00800000)
  {
    // 负数：高8位全置1
    temp |= 0xFF000000;
  }
  // 正数：高8位已经为0
  return (int32_t)temp;
}

int16_t pcm24_to_pcm16(uint32_t in_pcm24)
{
  // 提取24bit有效数据
  uint32_t pcm24 = in_pcm24;
  // 处理符号位，24bit负数转为32bit有符号数
  if (pcm24 & 0x00800000)
  {
    pcm24 |= 0xFF000000;
  }
  // 缩放到16bit范围，并且放大
  return (int16_t)(pcm24 >> 5);
}

void i2s_audio_data_handler_init(void)
{
  /* 初始化 GCC-PHAT 时延估计 (FFT=512, FRAME=480, Fs=16000Hz) */
  gcc_phat_init(512, 480, 16000);
  // LOG_INFO("GCC-PHAT Init Done!");

  /* 初始化三段环形缓冲区 (3 x 160 = 480 点), 左右声道各一个实例 */
  g_data_audio_init(&g_audio_left);
  g_data_audio_init(&g_audio_right);
  // LOG_INFO("g_data Audio Init Done!");

  /* 初始化 Log-Mel 提取器 (16kHz, 480点帧, 160点帧移, 512点FFT, 40路Mel) */
  if (LogMel_Init(&g_logmel) != LOGMEL_OK)
  {
    LOG_ERROR("LogMel_Init failed!");
  }
  else
  {
    // LOG_INFO("LogMel Init Done!");
  }

  /* 设置归一化参数 (来自 json/normalization_params.json, 40路Mel频带 mean/std) */
  static const float32_t norm_mean[LOGMEL_MEL_BINS] = {
      -3.5842487812042236f, -3.3525383472442627f, -4.0306477546691895f, -4.465579509735107f,
      -4.780364990234375f, -4.904019832611084f, -4.975829124450684f, -5.055734157562256f,
      -5.598570823669434f, -6.052012920379639f, -6.1376471519470215f, -6.456554889678955f,
      -6.447549343109131f, -6.493826866149902f, -6.682003974914551f, -6.6949028968811035f,
      -6.667298793792725f, -6.809792995452881f, -7.030177116394043f, -7.211758613586426f,
      -7.5188984870910645f, -7.737281799316406f, -7.964484691619873f, -7.906998157501221f,
      -7.676449298858643f, -7.7341742515563965f, -8.04757308959961f, -8.308462142944336f,
      -8.397513389587402f, -8.332844734191895f, -8.135737419128418f, -8.368476867675781f,
      -8.953575134277344f, -9.377635955810547f, -9.922379493713379f, -10.28681755065918f,
      -10.31812572479248f, -10.172853469848633f, -9.991209983825684f, -10.231246948242188f};
  static const float32_t norm_std[LOGMEL_MEL_BINS] = {
      2.3833019733428955f, 2.9663946628570557f, 2.891191005706787f, 3.2527875900268555f,
      3.2294845581054688f, 3.4016056060791016f, 3.6200273036956787f, 3.6629035472869873f,
      3.6304643154144287f, 3.505894660949707f, 3.535025119781494f, 3.5093071460723877f,
      3.5085158348083496f, 3.477654218673706f, 3.4796955585479736f, 3.509230375289917f,
      3.5089542865753174f, 3.5369064807891846f, 3.5156667232513428f, 3.5077013969421387f,
      3.4678118228912354f, 3.447749376296997f, 3.426295042037964f, 3.403419017791748f,
      3.4901111125946045f, 3.5169808864593506f, 3.529306173324585f, 3.6259512901306152f,
      3.5995123386383057f, 3.6790177822113037f, 4.046586513519287f, 4.057848930358887f,
      3.7956020832061768f, 3.9727249145507812f, 3.864201068878174f, 3.619800329208374f,
      3.693445920944214f, 3.7169833183288574f, 3.83369517326355f, 3.7103703022003174f};
  if (LogMel_SetNormalization(&g_logmel, norm_mean, norm_std) != LOGMEL_OK)
  {
    LOG_ERROR("LogMel_SetNormalization failed!");
  }

  /* 设置 DSCNN 输入量化参数 (来自 json/quantization_params.json)
   *   q = round(x / scale) + zero_point
   *   供 i2s_audio_data_handler() 的 LogMel_CopyWindowInt8() 使用 */
  g_dscnn_input_scale = 0.03136763349175453f;
  g_dscnn_input_zero_point = 9;
}

void i2s_audio_data_handler(void)
{
  /* full_buf 在回调中已设置, 指向刚填满的缓冲区 */
  uint32_t *i2s_buf = (uint32_t *)full_buf;
  if (i2s_buf == NULL)
  {
    return;
  }

  // uint32_t begin_time = SysTick_GetMsCounter();

  /* INMP441 每次采集 160 点立体声 (左右声道交错)
   *   索引 2*i   = 左声道 (mic1)
   *   索引 2*i+1 = 右声道 (mic2)
   * 归一化到 [-1, 1) 后送入 g_data / gcc_phat (PHAT 对幅度不敏感)
   */
  static float sig1_160[INMP441_I2S_BUFFER_NUM]; /* 左声道 160 点 */
  static float sig2_160[INMP441_I2S_BUFFER_NUM]; /* 右声道 160 点 */
  const float scale = 1.0f / 32768.0f;

  static uint32_t count = 0;
  for (uint32_t i = 0; i < INMP441_I2S_BUFFER_NUM; ++i)
  {
    sig1_160[i] = (float)pcm24_to_pcm16(i2s_buf[2 * i]) * scale;
    sig2_160[i] = (float)pcm24_to_pcm16(i2s_buf[2 * i + 1]) * scale;
  }

  /* 推入三段环形缓冲区 (左右声道各一个实例) */
  g_data_audio_push(&g_audio_left, sig1_160);
  g_data_audio_push(&g_audio_right, sig2_160);

  /* 480 点就绪后: GCC-PHAT + Log-Mel 共用同一份 480 点数据 */
  if (g_data_audio_ready(&g_audio_left))
  {
    static float sig1_480[G_DATA_TOTAL_SIZE];
    static float sig2_480[G_DATA_TOTAL_SIZE];

    /* 取出 480 点左右声道 (g_data 共享缓冲区) */
    g_data_audio_get(&g_audio_left, sig1_480);
    g_data_audio_get(&g_audio_right, sig2_480);

    /* Log-Mel: 直接用 g_data 共享缓冲区的 480 点数据 */
    LogMel_ProcessFrame(&g_logmel, sig2_480);
    count++;

    /* ============================================================ */
    /* 突发声音检测 (onset detection)                                */
    /* 场景: 某方向突然大声音 -> 舵机转过去, 不持续跟随              */
    /* ============================================================ */
    {
      /* 计算当前帧均方能量 (sig2_480 已归一化到 [-1,1)) */
      float energy = 0.0f;
      for (int i = 0; i < G_DATA_TOTAL_SIZE; i++)
        energy += sig2_480[i] * sig2_480[i];
      energy /= (float)G_DATA_TOTAL_SIZE;

      /* 背景能量慢速跟踪 (突发期间不更新, 避免背景被拉高) */
      static float bg_energy = 0.0f;
      static uint8_t bg_inited = 0;
      const float BG_ALPHA = 0.02f;            /* 背景平滑系数 (慢, ~50帧 settling) */
      const float ONSET_RATIO = 3.0f;          /* 突发判定: 能量 >= 背景 * 3 */
      const float ONSET_MIN_ENERGY = 1e-4f;    /* 最小能量阈值, 避免静音误触发 */
      const uint32_t ONSET_COOLDOWN_MS = 2000; /* 冷却期, 避免连续触发 */

      if (!bg_inited)
      {
        bg_energy = energy;
        bg_inited = 1;
      }
      else if (energy < bg_energy * ONSET_RATIO)
      {
        bg_energy = bg_energy * (1.0f - BG_ALPHA) + energy * BG_ALPHA;
      }

      /* 突发采集窗口: 触发后连续 3 帧采集有效角度, 取中值送给舵机 */
      static uint8_t collect_remaining = 0;
      static float collect_buf[3];
      static uint8_t collect_cnt = 0;
      static uint32_t last_onset_ms = 0;

      uint32_t now = SysTick_GetMsCounter();

      if (collect_remaining > 0)
      {
        /* 采集窗口内: 计算角度并收集 (低置信度帧返回 360 会被跳过) */
        float a = gcc_phat_compute_angle(sig1_480, sig2_480);
        if (a != 360.0f && collect_cnt < 3)
          collect_buf[collect_cnt++] = a;

        if (--collect_remaining == 0)
        {
          /* 窗口结束: 取中值送给舵机 */
          if (collect_cnt > 0)
          {
            float median;
            if (collect_cnt == 1)
            {
              median = collect_buf[0];
            }
            else if (collect_cnt == 2)
            {
              median = 0.5f * (collect_buf[0] + collect_buf[1]);
            }
            else
            {
              /* 3 值中值排序 */
              float a0 = collect_buf[0], a1 = collect_buf[1], a2 = collect_buf[2];
              if (a0 > a1) { float t = a0; a0 = a1; a1 = t; }
              if (a1 > a2) { float t = a1; a1 = a2; a2 = t; }
              if (a0 > a1) { float t = a0; a0 = a1; a1 = t; }
              median = a1;
            }
            LOG_INFO("ONSET %.2f°", median);
            /* 传递给舵机: 声音优先级高于摄像头跟踪 */
            SG90_SetSoundAngle(median);
          }
          collect_cnt = 0;
        }
      }
      else if (energy > bg_energy * ONSET_RATIO &&
               energy > ONSET_MIN_ENERGY &&
               (now - last_onset_ms) > ONSET_COOLDOWN_MS)
      {
        /* 突发触发: 开启 3 帧采集窗口 */
        last_onset_ms = now;
        collect_remaining = 3;
        collect_cnt = 0;
      }
    }

    // LOG_INFO("LogMel Process Frame %d", count);
  }

  // uint32_t end_time = SysTick_GetMsCounter();
  // LOG_INFO("I2S Process Time: %d ms", end_time - begin_time);

  // /* 每 98 帧拷贝一次 98x40 特征到 98x40x3 缓冲区 (3 通道复制) */
  if (LogMel_PollWindowReady(&g_logmel))
  {
    // LOG_INFO("LogMel Poll Window Ready!");
    //   // static uint32_t count = 0;
    //   // static float features[LOGMEL_FEATURE_ELEMENTS];
    //   // LogMel_CopyWindowF32(&g_logmel, features, LOGMEL_FEATURE_ELEMENTS, false);
    //   // memcpy(g_feature_3 + count * LOGMEL_FEATURE_ELEMENTS, features, LOGMEL_FEATURE_ELEMENTS * sizeof(float));
    //   // count++;

    //   // if (count == 1)
    //   // {
    //   //   count = 0;
    //   //   g_feature_3_flag = 1;
    //   // }

    //   /* 生成 INT8 模型输入 (归一化 + 量化, 参数由 init 从 json/quantization_params.json 加载) */
    //   LogMel_CopyWindowInt8(&g_logmel, g_feature_1, LOGMEL_FEATURE_ELEMENTS,
    //                         g_dscnn_input_scale, g_dscnn_input_zero_point);
    //   g_feature_1_flag = 1;
  }

  if (count >= 98)
  {
    if (count % 49 == 0)
    {
      LogMel_CopyWindowInt8(&g_logmel, g_feature_1, LOGMEL_FEATURE_ELEMENTS,
                            g_dscnn_input_scale, g_dscnn_input_zero_point);
      g_feature_1_flag = 1;
    }
  }
}

void i2s_callback(i2s_callback_args_t *p_args)
{
  if (p_args->event == I2S_EVENT_RX_FULL)
  {
    // LOG_INFO("I2S Event RX_FULL!");
    /* 刚填满的是当前 active 缓冲区 */
    full_buf = (active_idx == 0) ? buf_a : buf_b;

    /* 切换到另一个缓冲区, 立即开始下一次采集 */
    active_idx ^= 1;
    uint32_t *next = (active_idx == 0) ? buf_a : buf_b;
    R_SSI_Read(&g_i2s1_ctrl, next, INMP441_I2S_BUFFER_SIZE * 4);
    i2s_audio_data_handler();
    // uint32_t begin_time = SysTick_GetMsCounter();
    // R_BSP_SoftwareDelay(5, BSP_DELAY_UNITS_MILLISECONDS);
    // uint32_t end_time = SysTick_GetMsCounter();
    // static uint32_t count = 0;
    // count++;
    // if(count % 98 == 0)
    // {
    //   LOG_INFO("I2S Process Frame %d, Time: %d ms", count, end_time - begin_time);
    // }

    // static float sig1_160[INMP441_I2S_BUFFER_NUM]; /* 左声道 160 点 */
    // static float sig2_160[INMP441_I2S_BUFFER_NUM]; /* 右声道 160 点 */
    // const float scale = 1.0f / 32768.0f;

    // for (uint32_t i = 0; i < INMP441_I2S_BUFFER_NUM; ++i)
    // {

    //   sig1_160[i] = (float)pcm24_to_pcm16(full_buf[2 * i]) * scale;
    //   sig2_160[i] = (float)pcm24_to_pcm16(full_buf[2 * i + 1]) * scale;
    // }
    // for (uint32_t i = 0; i < INMP441_I2S_BUFFER_NUM; ++i)
    // {
    //   Print("%f,%f\n", sig1_160[i], sig2_160[i]);
    // }
  }
}

uint8_t i2s_audio_data_get_feature_1_flag(void)
{
  if (g_feature_1_flag)
  {
    g_feature_1_flag = 0;
    return 1;
  }
  return 0;
}