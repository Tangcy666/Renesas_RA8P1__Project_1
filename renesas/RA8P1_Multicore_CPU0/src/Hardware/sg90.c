#include "sg90.h"
#include <math.h>
#include "../model/model.h"
#include "SysTick.h"

/* CPU1 蜂鸣器激活标志 (hal_entry.c 中定义, IPC 事件触发) */
extern volatile uint8_t g_ipc1_buzzer_on_flag_1;

int16_t g_sg90_angle_a_current = 0;
int16_t g_sg90_angle_b_current = SG90_ANGLE_B_DEFAULT;
static uint8_t sg90_init_flag = 0;

/* 声音控制舵机活动标志 (供音频模块查询):
 * 1=舵机正在被声音控制 (SG90_SOUND_TIMEOUT_MS 内有效),
 * 0=非声音控制, 用于避免在快速控制舵机时进行环境声音识别 */
volatile uint8_t g_sg90_sound_ctrl_active = 0;

/*******************************************************************************************************************
 * @brief  SG90舵机初始化
 *         打开定时器并启动PWM输出, 默认角度0°
 * @param  无
 * @retval 无
 ******************************************************************************************************************/
void SG90_Init(void)
{
  /* 打开定时器 */
  R_GPT_Open(&g_timer1_sg90_ctrl, &g_timer1_sg90_cfg);

  R_GPT_DutyCycleSet(&g_timer1_sg90_ctrl, 0, GPT_IO_PIN_GTIOCA);
  R_GPT_DutyCycleSet(&g_timer1_sg90_ctrl, 0, GPT_IO_PIN_GTIOCB);

  /* 启动定时器 */
  R_GPT_Start(&g_timer1_sg90_ctrl);
  for (int i = 0; i < 5; i++)
  {
    R_GPT_DutyCycleSet(&g_timer1_sg90_ctrl, 0, GPT_IO_PIN_GTIOCB);
    R_BSP_SoftwareDelay(200, BSP_DELAY_UNITS_MILLISECONDS);
    SG90_SetAngleB(SG90_ANGLE_B_DEFAULT);
    R_BSP_SoftwareDelay(20, 1000);
  }

  for (int i = 0; i < 5; i++)
  {
    R_GPT_DutyCycleSet(&g_timer1_sg90_ctrl, 0, GPT_IO_PIN_GTIOCA);
    R_BSP_SoftwareDelay(200, BSP_DELAY_UNITS_MILLISECONDS);
    SG90_SetAngleA(0);
    R_BSP_SoftwareDelay(20, 1000);
  }
  sg90_init_flag = 1;
}

/*******************************************************************************************************************
 * @brief  角度转占空比计数值
 * @param  angle: 目标角度 (0~180)
 * @retval 占空比计数值
 ******************************************************************************************************************/
static uint32_t sg90_angle_to_duty(int16_t angle)
{
  if (angle <= SG90_ANGLE_MIN)
  {
    return SG90_DUTY_MIN_COUNTS;
  }
  else if (angle >= SG90_ANGLE_MAX)
  {
    return SG90_DUTY_MAX_COUNTS;
  }
  else
  {
    return SG90_DUTY_MIN_COUNTS + (uint32_t)(SG90_DUTY_MAX_COUNTS - SG90_DUTY_MIN_COUNTS) * (uint32_t)angle / (uint32_t)SG90_ANGLE_MAX;
  }
}

/*******************************************************************************************************************
 * @brief  设置GTIOCA(P105)舵机角度
 * @param  angle: 目标角度 (-90~90)
 * @retval 无
 ******************************************************************************************************************/
void SG90_SetAngleA(int16_t angle)
{
  if (angle < -80)
  {
    return;
  }
  else if (angle > 80)
  {
    return;
  }
  g_sg90_angle_a_current = angle;
  angle = angle + SG90_ANGLE_A_DEFAULT;
  R_GPT_DutyCycleSet(&g_timer1_sg90_ctrl, sg90_angle_to_duty(angle), GPT_IO_PIN_GTIOCA);
}

/*******************************************************************************************************************
 * @brief  设置GTIOCB(P104)舵机角度
 * @param  angle: 目标角度 (0~180)
 * @retval 无
 ******************************************************************************************************************/
void SG90_SetAngleB(int16_t angle)
{
  if (angle < 18)
  {
    return;
  }
  else if (angle > 60)
  {
    return;
  }
  g_sg90_angle_b_current = angle;
  R_GPT_DutyCycleSet(&g_timer1_sg90_ctrl, sg90_angle_to_duty(angle), GPT_IO_PIN_GTIOCB);
}

/* ============================================================ */
/* 人体跟踪参数                                                   */
/* ============================================================ */
#define SG90_TRACK_CONF_TH (0.25f)                                             /* 最低置信度 */
#define SG90_TRACK_DEADZONE (0.15f)                                            /* 死区 15%, 避免抖动 */
#define SG90_TRACK_GAIN (0.45f)                                                /* 比例增益 */
#define SG90_TRACK_SPEED_DPS (100.0f)                                          /* 舵机跟踪速度限制*/
#define SG90_TRACK_CTRL_HZ (50)                                                /* 控制频率 50Hz  */
#define SG90_TRACK_MAX_STEP (SG90_TRACK_SPEED_DPS / (float)SG90_TRACK_CTRL_HZ) /* 单次最大步进 ° */
#define SG90_TRACK_NO_TARGET (999.0f)                                          /* 无检测哨兵值 */
#define SG90_KPT_VIS_TH (0.30f)                                                /* 关键点可见度阈值 */
#define SG90_KPT_UPPER_END (10)                                                /* 上半身关键点上界: 0~10 (鼻~腕) */
#define SG90_KPT_LOWER_START (11)                                              /* 下半身关键点下界: 11~16 (髋~踝) */

/* ============================================================ */
/* 声音方向控制参数 (优先级高于摄像头跟踪)                       */
/* ============================================================ */
#define SG90_SOUND_TIMEOUT_MS (1000)           /* 声音角度有效期 1 秒, 超时切回摄像头跟踪 */
#define SG90_SOUND_FALL_WINDOW_MS (2000)       /* 声音触发后跌倒简化判定窗口 2 秒 */
#define SG90_SOUND_ANGLE_SCALE (90.0f / 90.0f) /* 声音角度[-90,90] -> 舵机角度[-90,90] */
#define SG90_SOUND_GAIN (0.4f)                 /* 声音控制比例增益 (接近目标的速度) */
#define SG90_SOUND_ANGLE_MIN_DIFF (5.0f)       /* 相邻两次声音角度最小差值, 小于此值不启用声音控制 (摄像头接管) */

/* ============================================================ */
/* 跟踪状态 (主循环写, 定时器ISR读)                               */
/* ============================================================ */
static volatile float s_track_target_offset = 0.0f;   /* 水平目标偏移 [-1,1], 由 SG90_TrackPerson 更新 (7.5Hz) */
static volatile float s_track_target_offset_v = 0.0f; /* 垂直目标偏移 [-1,1], 正=人在下方, 负=人在上方 */
static volatile uint8_t s_track_has_target = 0;       /* 1=有有效目标, 0=无目标 */
static volatile uint8_t s_track_lower_only = 0;       /* 1=只识别到下半身(上半身出画面上方), B舵机上抬 */
static float s_track_step_accum = 0.0f;               /* A舵机浮点步进累加器, 处理小数步长 */
static float s_track_step_accum_b = 0.0f;             /* B舵机浮点步进累加器, 处理小数步长 */
static volatile uint8_t s_track_tick_div2 = 0;        /* 50Hz -> 25Hz 分频计数 */

/* 声音方向状态 (音频模块写, 定时器ISR读) */
static volatile float s_sound_angle = 0.0f;         /* 声音方向角度 [-90,90], 左负右正 */
static volatile uint8_t s_sound_valid = 0;          /* 1=声音角度有效, 0=无效/过期 */
static volatile uint32_t s_sound_timestamp = 0;     /* 声音角度更新时间戳 (ms) */
static volatile uint32_t s_sound_trigger_ts = 0;    /* 最近一次声音触发时间戳 (ms, 用于2秒跌倒简化窗口) */
static volatile float s_sound_angle_prev = 0.0f;    /* 上一次声音角度 (用于相邻差值检测) */
static volatile uint8_t s_sound_angle_has_prev = 0; /* 1=已有上一次声音角度, 0=首次 */

/* 蜂鸣器抑制声音控制 (CPU1 触发蜂鸣器时, 关闭声音方向控制 5 秒) */
#define SG90_BUZZER_SUPPRESS_MS 5000U              /* 蜂鸣器抑制持续时间 (ms) */
static volatile uint8_t s_buzzer_suppress = 0;     /* 1=声音控制被抑制, 0=正常 */
static volatile uint32_t s_buzzer_suppress_ts = 0; /* 抑制开始时间戳 (ms) */

/* ============================================================ */
/* 跌倒检测协同: B舵机冻结机制                                  */
/* 检测到快速下降时冻结B舵机垂直跟踪 1 秒,                      */
/* 避免摄像头跟随削弱 velocity_px_s 估计;                       */
/* 冻结结束后进入慢速恢复模式 (低增益), 缓慢将人拉回画面中心    */
/* ============================================================ */
#define SG90_B_FREEZE_MS        1000U  /* B舵机冻结持续时间 (ms), 期间画面不动 */
#define SG90_B_SLOW_RECOVER_MS  2000U  /* 慢速恢复持续时间 (ms), 缓慢跟随居中 */
#define SG90_B_SLOW_RECOVER_GAIN (0.15f) /* 慢速恢复增益 (正常 0.45 的 1/3) */

static volatile uint8_t  s_b_freeze = 0;       /* 1=B舵机冻结中 (画面不动), 0=正常 */
static volatile uint32_t s_b_freeze_ts = 0;     /* 冻结开始时间戳 (ms) */
static volatile uint8_t  s_b_slow_recover = 0;  /* 1=慢速恢复中 (低增益跟随), 0=正常 */
static volatile uint32_t s_b_slow_recover_ts = 0; /* 慢速恢复开始时间戳 (ms) */

/*******************************************************************************************************************
 * @brief  获取人体在图像中的水平归一化偏移 (多人取质心)
 * @param  dets   检测结果数组
 * @param  n_det  检测数量
 * @param  img_w  图像宽度 (像素)
 * @retval 归一化偏移 [-1, 1]: 正=人在右侧, 负=人在左侧, 0=居中
 *         返回 999.0f 表示无有效检测
 ******************************************************************************************************************/
float SG90_GetPersonOffset(const struct Detection_t *dets, int n_det, int img_w)
{
  if (dets == NULL || n_det <= 0 || img_w <= 0)
    return SG90_TRACK_NO_TARGET;

  float sum_cx = 0.0f;
  int count = 0;

  for (int i = 0; i < n_det; i++)
  {
    if (dets[i].conf < SG90_TRACK_CONF_TH)
      continue;
    /* 边界框水平中心 */
    float cx = 0.5f * (dets[i].x1 + dets[i].x2);
    sum_cx += cx;
    count++;
  }

  if (count == 0)
    return SG90_TRACK_NO_TARGET;

  /* 多人取质心 */
  float avg_cx = sum_cx / (float)count;
  float half_w = (float)img_w * 0.5f;
  float offset = (avg_cx - half_w) / half_w;

  /* 限幅 [-1, 1] */
  if (offset > 1.0f)
    offset = 1.0f;
  if (offset < -1.0f)
    offset = -1.0f;

  return offset;
}

/*******************************************************************************************************************
 * @brief  获取人体在图像中的垂直归一化偏移 (多人取质心)
 * @param  dets   检测结果数组
 * @param  n_det  检测数量
 * @param  img_h  图像高度 (像素)
 * @retval 归一化偏移 [-1, 1]: 正=人在下方, 负=人在上方, 0=居中
 *         返回 999.0f 表示无有效检测
 ******************************************************************************************************************/
float SG90_GetPersonOffsetV(const struct Detection_t *dets, int n_det, int img_h)
{
  if (dets == NULL || n_det <= 0 || img_h <= 0)
    return SG90_TRACK_NO_TARGET;

  float sum_cy = 0.0f;
  int count = 0;

  for (int i = 0; i < n_det; i++)
  {
    if (dets[i].conf < SG90_TRACK_CONF_TH)
      continue;
    /* 边界框垂直中心 */
    float cy = 0.5f * (dets[i].y1 + dets[i].y2);
    sum_cy += cy;
    count++;
  }

  if (count == 0)
    return SG90_TRACK_NO_TARGET;

  /* 多人取质心 */
  float avg_cy = sum_cy / (float)count;
  float half_h = (float)img_h * 0.5f;
  float offset = (avg_cy - half_h) / half_h;

  /* 限幅 [-1, 1] */
  if (offset > 1.0f)
    offset = 1.0f;
  if (offset < -1.0f)
    offset = -1.0f;

  return offset;
}

/*******************************************************************************************************************
 * @brief  检测某个检测结果是否只识别到下半身关键点
 *         上半身关键点 (0~10: 鼻/眼/耳/肩/肘/腕) 不可见,
 *         下半身关键点 (11~16: 髋/膝/踝) 可见 -> 上半身出画面上方
 * @param  det  单个检测结果
 * @retval 1=只有下半身, 0=否
 ******************************************************************************************************************/
static int sg90_is_lower_body_only(const struct Detection_t *det)
{
  int upper_vis = 0;
  int lower_vis = 0;

  for (int k = 0; k <= SG90_KPT_UPPER_END; k++)
  {
    if (det->kpt[k][2] >= SG90_KPT_VIS_TH)
      upper_vis++;
  }
  for (int k = SG90_KPT_LOWER_START; k < NUM_KEYPOINTS; k++)
  {
    if (det->kpt[k][2] >= SG90_KPT_VIS_TH)
      lower_vis++;
  }

  /* 上半身关键点全不可见, 且下半身至少2个可见 -> 只有下半身 */
  return (upper_vis == 0 && lower_vis >= 2);
}

/*******************************************************************************************************************
 * @brief  数据获取: 更新人体跟踪目标偏移 (仅更新数据, 不控制舵机)
 *         在 Model_RunAsync_Loop 检测完成后调用 (7.5Hz)
 *         水平: 多人质心居中, 左正右负, 范围 -60°~+60° (A舵机)
 *         垂直: 多人质心居中, 向上度数减小, 范围 18°~60° (B舵机)
 *         特殊: 只识别到下半身时, 上半身出画面上方, B舵机强制上抬
 * @param  dets   检测结果数组
 * @param  n_det  检测数量
 * @param  img_w  图像宽度 (像素)
 * @param  img_h  图像高度 (像素)
 ******************************************************************************************************************/
void SG90_TrackPerson(const struct Detection_t *dets, int n_det, int img_w, int img_h)
{
  float offset_h = SG90_GetPersonOffset(dets, n_det, img_w);

  /* 无检测: 清除目标, 舵机保持当前角度 */
  if (offset_h > 2.0f)
  {
    s_track_has_target = 0;
    s_track_lower_only = 0;
    return;
  }

  /* 垂直偏移: 正=人在下方(需向下看,角度增大), 负=人在上方(需向上看,角度减小) */
  float offset_v = SG90_GetPersonOffsetV(dets, n_det, img_h);
  if (offset_v > 2.0f)
    offset_v = 0.0f;

  /* 检查是否有"只有下半身"的检测: 上半身出画面(上方), B舵机需上抬 */
  uint8_t lower_only = 0;
  for (int i = 0; i < n_det; i++)
  {
    if (dets[i].conf < SG90_TRACK_CONF_TH)
      continue;
    if (sg90_is_lower_body_only(&dets[i]))
    {
      lower_only = 1;
      break;
    }
  }

  /* 仅更新目标偏移, 实际控制由 SG90_TrackTick 在定时器ISR中执行 */
  s_track_target_offset = offset_h;
  s_track_target_offset_v = offset_v;
  s_track_lower_only = lower_only;
  s_track_has_target = 1;
}

/*******************************************************************************************************************
 * @brief  设置声音方向角度 (由音频模块调用)
 *         声音优先级高于摄像头跟踪, 有效期内 A舵机 由声音角度控制
 *         超时 (SG90_SOUND_TIMEOUT_MS) 后自动切回摄像头跟踪
 *         声音角度左负右正, 舵机左正右负, 内部自动转换方向
 *         相邻两次角度差 < 10° 时不启用声音控制, 由摄像头接管 (避免小幅抖动抢占跟踪)
 * @param  angle  声音入射角度 [-90, 90], 左负右正
 ******************************************************************************************************************/
void SG90_SetSoundAngle(float angle)
{
  /* 蜂鸣器抑制期间: 拒绝新的声音角度, 防止舵机被声音方向带偏 */
  if (s_buzzer_suppress)
  {
    uint32_t now = SysTick_GetMsCounter();
    if ((now - s_buzzer_suppress_ts) < SG90_BUZZER_SUPPRESS_MS)
      return;              /* 抑制未过期, 丢弃 */
    s_buzzer_suppress = 0; /* 抑制过期, 恢复声音控制 */
  }

  if (angle < -90.0f)
    angle = -90.0f;
  if (angle > 90.0f)
    angle = 90.0f;

  /* 相邻两次声音角度差值检测:
   * 差值 < 5° 视为方向无明显变化, 不启用声音控制, 由摄像头接管 */
  uint8_t activate = 1;
  if (s_sound_angle_has_prev)
  {
    float diff = angle - s_sound_angle_prev;
    if (diff < 0.0f)
      diff = -diff;
    if (diff < SG90_SOUND_ANGLE_MIN_DIFF)
      activate = 0; /* 角度变化太小, 不启用声音控制 */
  }
  else
  {
    s_sound_angle_has_prev = 1; /* 首次直接启用 */
  }
  s_sound_angle_prev = angle; /* 始终更新参考角度, 下次与最新值比较 */

  if (!activate)
  {
    s_sound_valid = 0;            /* 由摄像头接管 */
    g_sg90_sound_ctrl_active = 0; /* 声音不再控制舵机 */
    return;
  }

  s_sound_angle = angle;
  s_sound_timestamp = SysTick_GetMsCounter();
  s_sound_trigger_ts = s_sound_timestamp; /* 记录声音触发时刻 (用于2秒跌倒简化窗口) */
  s_sound_valid = 1;
  g_sg90_sound_ctrl_active = 1; /* 舵机由声音控制 (置1) */
}

/*******************************************************************************************************************
 * @brief  查询是否处于声音触发后的跌倒简化判定窗口内 (2 秒)
 *         声音触发后, 舵机由声音控制 1 秒, 随后切回摄像头跟踪;
 *         但跌倒简化判定窗口持续 2 秒, 期间检测到横躺即判定跌倒。
 * @retval 1=在2秒窗口内, 0=窗口外 (恢复正常状态机判定)
 ******************************************************************************************************************/
uint8_t SG90_IsSoundControllingServo(void)
{
  uint32_t now = SysTick_GetMsCounter();
  uint32_t age = now - s_sound_trigger_ts;
  if (age >= SG90_SOUND_FALL_WINDOW_MS)
    return 0;

  return 1;
}

/*******************************************************************************************************************
 * @brief  通知检测到快速下降 (由跌倒检测模块 FallDetection_Update 调用, 7.5Hz)
 *         立即冻结B舵机垂直跟踪, 持续 SG90_B_FREEZE_MS 毫秒:
 *           - 画面不动, 让 velocity_px_s 估计不受摄像头转动干扰
 *           - 期间若检测到横躺姿态, 可立即判定跌倒 (跳过连续8帧确认)
 *         冻结结束后自动进入慢速恢复模式 (SG90_B_SLOW_RECOVER_MS),
 *         用低增益将人缓慢拉回画面中心, 避免画面剧烈抖动再次干扰速度估计。
 * @note   跨频率调用 (7.5Hz 写, 50Hz 读), 全部使用 volatile 变量
 ******************************************************************************************************************/
void SG90_NotifyFastDownwardMotion(void)
{
  /* 若已在冻结中, 不重复触发 (避免每次 fast_downward_motion 都刷新冻结) */
  if (s_b_freeze)
    return;

  s_b_freeze = 1;
  s_b_freeze_ts = SysTick_GetMsCounter();

  /* 清除慢速恢复状态 (若此前处于恢复中, 重新进入冻结) */
  s_b_slow_recover = 0;
}

/*******************************************************************************************************************
 * @brief  查询B舵机是否处于冻结状态 (供跌倒检测模块判断是否启用横躺立即判定)
 *         仅返回严格冻结期 (画面完全不动), 慢速恢复期不算 (画面在动)
 * @retval 1=B舵机冻结中, 0=正常跟踪/慢速恢复中
 ******************************************************************************************************************/
uint8_t SG90_IsBFreezed(void)
{
  return s_b_freeze;
}

/*******************************************************************************************************************
 * @brief  查询B舵机是否处于慢速恢复状态
 *         冻结期结束后, B舵机缓慢向下移动将人拉回画面中心;
 *         此期间若检测到横躺姿态, 可立即判定跌倒 (跳过连续8帧确认)。
 * @retval 1=慢速恢复中 (可立即判定跌倒), 0=冻结中/正常跟踪
 ******************************************************************************************************************/
uint8_t SG90_IsBSlowRecover(void)
{
  return s_b_slow_recover;
}

/*******************************************************************************************************************
 * @brief  控制输出: A舵机左右跟踪 + B舵机上下跟踪 (增量式比例控制 + 死区 + 浮点累加器)
 *         在 g_timer1_sg90_callback 中以 25Hz 调用 (50Hz定时器/2)
 *         A舵机优先级: 声音方向 > 摄像头跟踪
 *           - 声音有效 (未超时): A舵机由声音角度控制 (左负右正 -> 左正右负)
 *           - 声音无效/超时: A舵机由摄像头跟踪 (人在右侧 -> 舵机右转)
 *         B舵机: 始终由摄像头跟踪 (声音不提供俯仰角度)
 *         A舵机: 左正右负, 范围 -60°~+60°
 *         B舵机: 向上度数减小, 范围 18°~60°
 ******************************************************************************************************************/
void SG90_TrackTick(void)
{
  /* ---------- 蜂鸣器抑制声音控制 (5 秒) ---------- */
  /* CPU1 触发蜂鸣器报警时, 关闭声音方向控制 5 秒, 避免舵机被蜂鸣器声音带偏 */
  if (g_ipc1_buzzer_on_flag_1)
  {
    g_ipc1_buzzer_on_flag_1 = 0; /* 清除标志 (边沿触发) */
    s_buzzer_suppress = 1;     /* 进入抑制状态 */
    s_buzzer_suppress_ts = SysTick_GetMsCounter();
    s_sound_valid = 0;            /* 立即作废当前声音角度 */
    g_sg90_sound_ctrl_active = 0; /* 声音不再控制舵机 */
  }

  /* 抑制状态检查: 超过 5 秒自动恢复 */
  uint8_t sound_suppressed = 0;
  if (s_buzzer_suppress)
  {
    uint32_t now = SysTick_GetMsCounter();
    if ((now - s_buzzer_suppress_ts) < SG90_BUZZER_SUPPRESS_MS)
    {
      sound_suppressed = 1; /* 抑制未过期 */
    }
    else
    {
      s_buzzer_suppress = 0; /* 抑制过期, 恢复声音控制 */
    }
  }

  /* ---------- A舵机水平控制 ---------- */
  uint8_t sound_active = 0;

  /* 声音方向控制 (优先级高, 但蜂鸣器抑制期间跳过) */
  if (s_sound_valid && !sound_suppressed)
  {
    uint32_t now = SysTick_GetMsCounter();
    uint32_t age = now - s_sound_timestamp;
    if (age < SG90_SOUND_TIMEOUT_MS)
    {
      sound_active = 1;
      /* 声音角度 [-90,90] 左负右正 -> 舵机角度 [-60,60] 左正右负
       * 声音正(声源在右) -> 舵机负(右转); 声音负(声源在左) -> 舵机正(左转) */
      float target_servo = -s_sound_angle * SG90_SOUND_ANGLE_SCALE;
      float diff = target_servo - (float)g_sg90_angle_a_current;
      float step_f = diff * SG90_SOUND_GAIN;

      /* 限幅 */
      if (step_f > SG90_TRACK_MAX_STEP)
        step_f = SG90_TRACK_MAX_STEP;
      if (step_f < -SG90_TRACK_MAX_STEP)
        step_f = -SG90_TRACK_MAX_STEP;

      /* 浮点累加器: 累积小数步长, 达到 1° 才输出 */
      s_track_step_accum += step_f;
      int16_t step_int = (int16_t)s_track_step_accum;
      if (step_int != 0)
      {
        s_track_step_accum -= (float)step_int;
        int16_t new_angle = g_sg90_angle_a_current + step_int;
        /* SG90_SetAngleA 内部有 -60~+60 限位 */
        SG90_SetAngleA(new_angle);
      }
    }
    else
    {
      /* 声音角度过期, 切回摄像头跟踪 */
      s_sound_valid = 0;
      g_sg90_sound_ctrl_active = 0; /* 1s 超时, 清零 */
    }
  }

  /* 摄像头跟踪控制 (声音无效时) */
  if (!sound_active && s_track_has_target)
  {
    float offset = s_track_target_offset;
    if (fabsf(offset) >= SG90_TRACK_DEADZONE)
    {
      /* 比例控制: 人在右侧 (offset>0) -> 舵机右转 (角度减小, 左正右负) */
      float step_f = offset * SG90_TRACK_GAIN * SG90_TRACK_MAX_STEP;

      /* 限幅 */
      if (step_f > SG90_TRACK_MAX_STEP)
        step_f = SG90_TRACK_MAX_STEP;
      if (step_f < -SG90_TRACK_MAX_STEP)
        step_f = -SG90_TRACK_MAX_STEP;

      /* 浮点累加器: 累积小数步长, 达到 1° 才输出 */
      s_track_step_accum += step_f;
      int16_t step_int = (int16_t)s_track_step_accum;
      if (step_int != 0)
      {
        s_track_step_accum -= (float)step_int;
        int16_t new_angle = g_sg90_angle_a_current - step_int;
        /* SG90_SetAngleA 内部有 -60~+60 限位 */
        SG90_SetAngleA(new_angle);
      }
    }
  }

  /* ---------- B舵机垂直控制 (始终由摄像头跟踪, 但跌倒冻结期间跳过) ---------- */
  if (!s_track_has_target)
    return;

  /* === 跌倒检测协同: B舵机冻结状态机 ===
   * 冻结期 (SG90_B_FREEZE_MS): 画面完全不动, 让 velocity_px_s 估计不受干扰
   * 慢速恢复期 (SG90_B_SLOW_RECOVER_MS): 低增益跟随, 缓慢将人拉回画面中心
   * 正常期: 原始跟踪逻辑
   */
  uint32_t now_ms = SysTick_GetMsCounter();

  /* 冻结状态检查: 超时则切换到慢速恢复 */
  if (s_b_freeze)
  {
    if ((now_ms - s_b_freeze_ts) < SG90_B_FREEZE_MS)
    {
      /* 仍在冻结期: 画面不动, 直接返回 (跳过所有B舵机控制) */
      return;
    }
    /* 冻结超时, 进入慢速恢复 */
    s_b_freeze = 0;
    s_b_slow_recover = 1;
    s_b_slow_recover_ts = now_ms;
    /* 清空B舵机累加器, 避免冻结期累积的残余值突然释放 */
    s_track_step_accum_b = 0.0f;
  }

  /* 慢速恢复状态检查: 超时则回到正常跟踪 */
  if (s_b_slow_recover)
  {
    if ((now_ms - s_b_slow_recover_ts) >= SG90_B_SLOW_RECOVER_MS)
    {
      s_b_slow_recover = 0; /* 回到正常跟踪 */
    }
  }

  float offset_v = s_track_target_offset_v;

  /* 慢速恢复期: 只用低增益常规跟踪, 跳过 lower_only 强制上抬
   * (避免画面剧烈变化再次干扰跌倒检测) */
  if (s_b_slow_recover)
  {
    if (fabsf(offset_v) >= SG90_TRACK_DEADZONE)
    {
      /* 低增益比例控制, 缓慢将人拉回画面中心 */
      float step_f = offset_v * SG90_B_SLOW_RECOVER_GAIN * SG90_TRACK_MAX_STEP;

      /* 限幅 (用更小的步进上限, 约正常的 1/3) */
      float slow_max_step = SG90_TRACK_MAX_STEP * SG90_B_SLOW_RECOVER_GAIN / SG90_TRACK_GAIN;
      if (step_f > slow_max_step)
        step_f = slow_max_step;
      if (step_f < -slow_max_step)
        step_f = -slow_max_step;

      s_track_step_accum_b += step_f;
      int16_t step_int = (int16_t)s_track_step_accum_b;
      if (step_int != 0)
      {
        s_track_step_accum_b -= (float)step_int;
        int16_t new_angle = g_sg90_angle_b_current + step_int;
        SG90_SetAngleB(new_angle);
      }
    }
    return;
  }

  /* === 正常跟踪逻辑 (非冻结/非慢速恢复) === */
  if (s_track_lower_only)
  {
    /* 只有下半身: 上半身出画面(上方), B舵机强制上抬 (角度减小) */
    float step_f = -SG90_TRACK_MAX_STEP;

    s_track_step_accum_b += step_f;
    int16_t step_int = (int16_t)s_track_step_accum_b;
    if (step_int != 0)
    {
      /* 扣除已输出的整数部分, 保留残余小数 */
      s_track_step_accum_b -= (float)step_int;
      /* step_int < 0 -> 角度减小 (向上看) */
      int16_t new_angle = g_sg90_angle_b_current + step_int;
      /* SG90_SetAngleB 内部有 18~60 限位, 到达下限自动停止 */
      SG90_SetAngleB(new_angle);
    }
  }
  else if (fabsf(offset_v) >= SG90_TRACK_DEADZONE)
  {
    /* 正常垂直跟踪: 比例控制, 人在下方 (offset_v>0) -> 舵机下转 (角度增大) */
    float step_f = offset_v * SG90_TRACK_GAIN * SG90_TRACK_MAX_STEP;

    /* 限幅 */
    if (step_f > SG90_TRACK_MAX_STEP)
      step_f = SG90_TRACK_MAX_STEP;
    if (step_f < -SG90_TRACK_MAX_STEP)
      step_f = -SG90_TRACK_MAX_STEP;

    /* 浮点累加器: 累积小数步长, 达到 1° 才输出 */
    s_track_step_accum_b += step_f;
    int16_t step_int = (int16_t)s_track_step_accum_b;
    if (step_int != 0)
    {
      /* 扣除已输出的整数部分, 保留残余小数 */
      s_track_step_accum_b -= (float)step_int;
      /* 人在上方(offset_v<0) -> step_int<0 -> 角度减小 (向上看) */
      int16_t new_angle = g_sg90_angle_b_current + step_int;
      /* SG90_SetAngleB 内部有 18~60 限位 */
      SG90_SetAngleB(new_angle);
    }
  }
}

/*******************************************************************************************************************
 * @brief  g_timer1_sg90 定时器回调 (50Hz PWM周期中断)
 *         每 2 次触发调用 1 次 SG90_TrackTick, 实现 25Hz 控制输出
 * @param  p_args  定时器回调参数
 ******************************************************************************************************************/
void g_timer1_sg90_callback(timer_callback_args_t *p_args)
{
  if (p_args->event != TIMER_EVENT_CYCLE_END)
    return;

  // /* 50Hz -> 25Hz 分频 */
  // if (++s_track_tick_div2 >= 2)
  // {
  //   s_track_tick_div2 = 0;
  if (sg90_init_flag)
    SG90_TrackTick();
  // }
}
