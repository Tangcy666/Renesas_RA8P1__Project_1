#include "storage.h"
#include "hal_data.h"
#include "../Software/logging.h"
#include <string.h>

/* ============================================================ */
/* MRAM 存储区域定义                                             */
/* ============================================================ */
/* Code MRAM: 0x02000000 ~ 0x02100000 (1MB)                     */
/* 使用最后 8KB:                                                */
/*   状态区: 0x020FE000 ~ 0x020FE3FF (1KB) - 配置+事件循环状态  */
/*   事件区: 0x020FE400 ~ 0x020FFFFF (7KB) - 事件循环存储       */
/* 擦除块大小 32 字节                                           */
#define MRAM_CODE_FLASH_START   0x02000000UL
#define MRAM_TOTAL_SIZE         0x100000UL          /* 1MB */
#define STORAGE_REGION_SIZE     (8U * 1024U)        /* 最后 8KB */
#define STORAGE_BASE_ADDR       (MRAM_CODE_FLASH_START + MRAM_TOTAL_SIZE - STORAGE_REGION_SIZE)
#define MRAM_PROG_SIZE          32U                 /* 擦除/编程块大小 */

/* 状态区 (1KB): 配置 + 事件循环指针 */
#define STATE_REGION_SIZE       (1U * 1024U)
#define STATE_BASE_ADDR         STORAGE_BASE_ADDR

/* 事件区 (7KB): 事件记录循环存储 */
#define EVENT_REGION_SIZE       (STORAGE_REGION_SIZE - STATE_REGION_SIZE)
#define EVENT_BASE_ADDR         (STORAGE_BASE_ADDR + STATE_REGION_SIZE)

/* 配置魔数: "CONF" = 0x434F4E46 */
#define STORAGE_MAGIC           0x434F4E46UL
/* 事件记录魔数: "EVNT" = 0x45564E54 */
#define EVENT_MAGIC             0x45564E54UL

/* 状态结构: 魔数 + Config_t + 事件循环状态 */
typedef struct
{
  uint32_t magic;              /* 配置魔数标识 */
  Config_t config;             /* 配置数据 */
  uint32_t event_write_idx;    /* 下一个写入位置 (0 ~ EVENT_MAX_COUNT-1) */
  uint32_t event_count;        /* 已写入事件总数 (满后继续递增) */
} storage_data_t;

#define STORAGE_ERASE_BLOCKS  ((sizeof(storage_data_t) + MRAM_PROG_SIZE - 1) / MRAM_PROG_SIZE)
typedef char storage_size_check[(sizeof(storage_data_t) <= STATE_REGION_SIZE) ? 1 : -1];

/* 事件记录结构: 64字节, 正好占用 2 个擦除块 (无填充)
 * magic(4) + content(40) + time(20) = 64 */
typedef struct
{
  uint32_t magic;              /* 事件有效标识 */
  char content[40];            /* 事件内容 (最长 39 字符 + NULL) */
  char time[20];               /* 时间戳 "YYYYMMDD HH:MM:SS" (17 + NULL) */
} event_record_t;

#define EVENT_RECORD_BYTES     sizeof(event_record_t)
#define EVENT_RECORD_BLOCKS    ((EVENT_RECORD_BYTES + MRAM_PROG_SIZE - 1) / MRAM_PROG_SIZE)
#define EVENT_RECORD_SLOT      (EVENT_RECORD_BLOCKS * MRAM_PROG_SIZE)   /* 64 字节 */
#define EVENT_MAX_COUNT        (EVENT_REGION_SIZE / EVENT_RECORD_SLOT)  /* 112 条 */

/* 事件循环状态 (内部使用, 通过状态区持久化) */
static uint32_t s_event_write_idx = 0;
static uint32_t s_event_count = 0;

/*******************************************************************************************************************
 * @brief  打开 MRAM (已打开视为成功)
 * @retval 0-成功, -1-失败
 ******************************************************************************************************************/
static int storage_open(void)
{
  fsp_err_t err = R_MRAM_Open(&g_mram0_ctrl, &g_mram0_cfg);
  if (FSP_SUCCESS != err && FSP_ERR_ALREADY_OPEN != err)
  {
    LOG_INFO("MRAM Open failed: %d", (int)err);
    return -1;
  }
  return 0;
}

/*******************************************************************************************************************
 * @brief  等待 MRAM 操作完成 (擦除/写入)
 * @param  timeout_ms: 超时时间(ms)
 * @retval 0-成功, -1-失败(超时或状态查询失败)
 ******************************************************************************************************************/
static int storage_wait_done(uint32_t timeout_ms)
{
  fsp_err_t err;
  flash_status_t status;
  uint32_t start = SysTick_GetMsCounter();
  do
  {
    err = R_MRAM_StatusGet(&g_mram0_ctrl, &status);
    if (FSP_SUCCESS != err)
    {
      LOG_INFO("MRAM StatusGet failed: %d", (int)err);
      return -1;
    }
    if ((SysTick_GetMsCounter() - start) > timeout_ms)
    {
      LOG_INFO("MRAM op timeout");
      return -1;
    }
  } while (FLASH_STATUS_BUSY == status);
  return 0;
}

/*******************************************************************************************************************
 * @brief  初始化存储
 *         打开MRAM后尝试读取, 魔数匹配则加载配置和事件状态, 否则写入默认值
 * @retval 0-成功, -1-失败
 ******************************************************************************************************************/
int Storage_Init(void)
{
  if (storage_open() != 0)
  {
    return -1;
  }

  if (Storage_Load() != 0)
  {
    LOG_INFO("Storage: no valid data, saving defaults");
    Storage_Save();
  }
  else
  {
    LOG_INFO("Storage: loaded config from MRAM (events=%lu)",
             (unsigned long)s_event_count);
  }
  return 0;
}

/*******************************************************************************************************************
 * @brief  从 MRAM 加载配置和事件状态
 * @retval 0-成功, -1-失败(魔数不匹配)
 ******************************************************************************************************************/
int Storage_Load(void)
{
  volatile storage_data_t *p_stored = (volatile storage_data_t *)STATE_BASE_ADDR;

  if (p_stored->magic != STORAGE_MAGIC)
  {
    return -1;
  }

  g_config = p_stored->config;
  s_event_write_idx = p_stored->event_write_idx;
  s_event_count = p_stored->event_count;

  /* 越界保护: 索引超出范围则重置 */
  if (s_event_write_idx >= EVENT_MAX_COUNT)
  {
    s_event_write_idx = 0;
    s_event_count = 0;
  }
  return 0;
}

/*******************************************************************************************************************
 * @brief  保存 g_config 和事件状态到 MRAM 状态区
 * @retval 0-成功, -1-失败
 ******************************************************************************************************************/
int Storage_Save(void)
{
  fsp_err_t err;
  static storage_data_t write_buf;

  memset(&write_buf, 0xFF, sizeof(write_buf));
  write_buf.magic           = STORAGE_MAGIC;
  write_buf.config          = g_config;
  write_buf.event_write_idx = s_event_write_idx;
  write_buf.event_count     = s_event_count;

  err = R_MRAM_Erase(&g_mram0_ctrl, STATE_BASE_ADDR, STORAGE_ERASE_BLOCKS);
  if (FSP_SUCCESS != err)
  {
    LOG_INFO("MRAM Erase failed: %d", (int)err);
    return -1;
  }
  if (storage_wait_done(1000U) != 0)
  {
    return -1;
  }

  err = R_MRAM_Write(&g_mram0_ctrl,
                     (uint32_t)&write_buf,
                     STATE_BASE_ADDR,
                     sizeof(write_buf));
  if (FSP_SUCCESS != err)
  {
    LOG_INFO("MRAM Write failed: %d", (int)err);
    return -1;
  }
  if (storage_wait_done(1000U) != 0)
  {
    return -1;
  }

  LOG_INFO("Storage: state saved to MRAM");
  return 0;
}

/*******************************************************************************************************************
 * @brief  保存一条事件到 MRAM 事件区 (循环存储)
 *         空间满后覆盖最旧的事件记录
 *         写入后同步更新状态区中的事件循环指针
 * @param  content: 事件内容字符串 (如 "alarm", 最长15字符)
 * @param  time_str: 时间戳字符串 "YYYYMMDD HH:MM:SS"
 * @retval 0-成功, -1-失败
 ******************************************************************************************************************/
int Storage_EventSave(const char *content, const char *time_str)
{
  fsp_err_t err;
  static event_record_t rec;

  if (content == NULL || time_str == NULL)
  {
    return -1;
  }

  /* 构造事件记录 */
  memset(&rec, 0xFF, sizeof(rec));
  rec.magic = EVENT_MAGIC;
  strncpy(rec.content, content, sizeof(rec.content) - 1);
  rec.content[sizeof(rec.content) - 1] = '\0';
  strncpy(rec.time, time_str, sizeof(rec.time) - 1);
  rec.time[sizeof(rec.time) - 1] = '\0';

  /* 计算写入地址 */
  uint32_t write_addr = EVENT_BASE_ADDR + s_event_write_idx * EVENT_RECORD_SLOT;

  /* 擦除该槽位 */
  err = R_MRAM_Erase(&g_mram0_ctrl, write_addr, EVENT_RECORD_BLOCKS);
  if (FSP_SUCCESS != err)
  {
    LOG_INFO("Event Erase failed: %d", (int)err);
    return -1;
  }
  if (storage_wait_done(1000U) != 0)
  {
    return -1;
  }

  /* 写入事件记录 */
  err = R_MRAM_Write(&g_mram0_ctrl,
                     (uint32_t)&rec,
                     write_addr,
                     sizeof(rec));
  if (FSP_SUCCESS != err)
  {
    LOG_INFO("Event Write failed: %d", (int)err);
    return -1;
  }
  if (storage_wait_done(1000U) != 0)
  {
    return -1;
  }

  /* 更新循环指针 */
  s_event_write_idx = (s_event_write_idx + 1U) % EVENT_MAX_COUNT;
  s_event_count++;

  /* 同步状态区 */
  Storage_Save();

  return 0;
}

/*******************************************************************************************************************
 * @brief  获取已存储事件数量 (上限 EVENT_MAX_COUNT)
 * @retval 事件数量
 ******************************************************************************************************************/
uint32_t Storage_EventCount(void)
{
  return (s_event_count < EVENT_MAX_COUNT) ? s_event_count : EVENT_MAX_COUNT;
}

/*******************************************************************************************************************
 * @brief  读取指定索引的事件 (idx=0 为最旧, idx=Storage_EventCount()-1 为最新)
 * @param  idx: 事件索引 (从最旧开始)
 * @param  content: 输出事件内容缓冲区 (至少16字节)
 * @param  time_str: 输出时间戳缓冲区 (至少20字节)
 * @retval 0-成功, -1-失败(索引越界或记录无效)
 ******************************************************************************************************************/
int Storage_EventRead(uint32_t idx, char *content, char *time_str)
{
  uint32_t stored = Storage_EventCount();
  if (idx >= stored)
  {
    return -1;
  }

  /* 计算物理槽位: 若未满, 数据从0开始连续; 若已满, write_idx指向最旧 */
  uint32_t phy_idx;
  if (s_event_count <= EVENT_MAX_COUNT)
  {
    phy_idx = idx;
  }
  else
  {
    phy_idx = (s_event_write_idx + idx) % EVENT_MAX_COUNT;
  }

  volatile event_record_t *p_rec =
      (volatile event_record_t *)(EVENT_BASE_ADDR + phy_idx * EVENT_RECORD_SLOT);

  if (p_rec->magic != EVENT_MAGIC)
  {
    return -1;
  }

  strncpy(content, (const char *)p_rec->content, 39);
  content[39] = '\0';
  strncpy(time_str, (const char *)p_rec->time, 19);
  time_str[19] = '\0';
  return 0;
}

/*******************************************************************************************************************
 * @brief  清空所有存储的事件
 *         擦除整个事件区, 重置循环指针, 同步状态区
 * @retval 0-成功, -1-失败
 ******************************************************************************************************************/
int Storage_EventClear(void)
{
  fsp_err_t err;
  uint32_t total_blocks = EVENT_REGION_SIZE / MRAM_PROG_SIZE;

  err = R_MRAM_Erase(&g_mram0_ctrl, EVENT_BASE_ADDR, total_blocks);
  if (FSP_SUCCESS != err)
  {
    LOG_INFO("Event Clear Erase failed: %d", (int)err);
    return -1;
  }
  if (storage_wait_done(2000U) != 0)
  {
    return -1;
  }

  s_event_write_idx = 0;
  s_event_count = 0;

  Storage_Save();

  LOG_INFO("Storage: all events cleared");
  return 0;
}
