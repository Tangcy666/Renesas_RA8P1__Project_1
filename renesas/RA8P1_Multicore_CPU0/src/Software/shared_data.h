#ifndef SHARED_DATA_H
#define SHARED_DATA_H

#include "hal_data.h"
#include "ring_buffer.h"

#define IPC_EVENT_Fall 0x10000001
#define IPC_EVENT_kaideng 0x00000001
#define IPC_EVENT_guandeng 0x00000002
#define IPC_EVENT_alarm 0x00000003
#define IPC_EVENT_break 0x00000004
#define IPC_EVENT_help 0x00000006


#define IPC_EVENT_Buzzer_On 0x00000005


#define IPC_EVENT_GET_LAST_ERR_IMG 0x00000006
#define IPC_EVENT_GET_IMG_CURRENT 0x00000007


#define SHARED_MEM_START 0x221D3000
#define SHARED_MEM_LENGTH 0x1000

/* ============================================================ */
/* JPEG 共享内存 (JPEG_SHARE 区域, 64KB)                         */
/* 起始地址 0x68FF0000, 大小 0x10000 (64KB)                      */
/* 划分: 两个 32KB 槽位 (跌倒照片 + 主动抓拍照片)                */
/*   每个槽位: 31KB 图片数据 + 1KB 图片信息                      */
/* ============================================================ */
#define JPEG_SHARE_START_ADDRESS  0x68FF0000U
#define JPEG_SHARE_TOTAL_SIZE     0x10000U           /* 64KB 总大小 */
#define JPEG_IMAGE_DATA_SIZE      (31U * 1024U)      /* 31KB 图片数据区 (单槽) */
#define JPEG_IMAGE_INFO_SIZE      (1024U)            /* 1KB 图片信息区 (单槽) */
#define JPEG_SLOT_SIZE            (JPEG_IMAGE_DATA_SIZE + JPEG_IMAGE_INFO_SIZE) /* 32KB 单槽 */
#define JPEG_SLOT_COUNT           2U                 /* 槽位数: 跌倒 + 主动抓拍 */

/* 图片格式枚举 */
#define JPEG_FORMAT_JPEG          0U
#define JPEG_FORMAT_RGB565        1U
#define JPEG_FORMAT_RGB888        2U

/* JPEG 共享内存图片信息 (1KB) */
typedef struct
{
  uint32_t magic;           /* 魔数标识: 0x4A504547 ("JPEG") */
  uint32_t has_data;        /* 数据有效标志: 0=无, 1=有 */
  uint32_t data_len;        /* 图片数据实际长度 (字节) */
  uint32_t width;           /* 图片宽度 (像素) */
  uint32_t height;          /* 图片高度 (像素) */
  uint32_t format;          /* 图片格式: JPEG_FORMAT_xxx */
  uint32_t quality;         /* JPEG 质量 (1-100) */
  char     timestamp[20];   /* 时间戳字符串 "YYYYMMDD HH:MM:SS" (与 g_shared_mem_Print.timestamp 同步) */
  uint32_t frame_id;        /* 帧序号 */
  uint32_t reserved[243];   /* 保留字段, 凑齐 1024 字节 (7*4 + 20 + 4 + 243*4 = 1024) */
} jpeg_image_info_t;

/* JPEG 单槽结构体 (32KB = 31KB 图片数据 + 1KB 图片信息) */
typedef struct
{
  uint8_t           image_data[JPEG_IMAGE_DATA_SIZE]; /* 31KB 图片数据 */
  jpeg_image_info_t info;                             /* 1KB 图片信息 */
} jpeg_shared_memory_t;

/* JPEG 共享内存总结构体 (64KB = 2 × 32KB)
 *   fall:    跌倒检测触发照片
 *   capture: 主动抓拍照片
 */
typedef struct
{
  jpeg_shared_memory_t fall;    /* 跌倒照片槽位 (32KB) */
  jpeg_shared_memory_t capture; /* 主动抓拍照片槽位 (32KB) */
} jpeg_share_mem_t;

// // 最简单的共享数据结构
// typedef struct
// {
//   uint8_t has_data;
//   volatile uint8_t char_data[300];
  
// } shared_memory_Print_t;

// 最简单的共享数据结构
typedef struct
{
  uint8_t has_data;
  Ring_Buffer_Instance_t ring_buf_instance;
  uint8_t buffer_memory[1024];
  char timestamp[20];             /* 时间戳字符串 "YYYYMMDD HH:MM:SS" (19字符 + '\0') */
} shared_memory_Print_t;

// 放置在.shared_mem段
extern shared_memory_Print_t g_shared_mem_Print __attribute__((section(".shared_mem")));

// 放置在.jpeg_share段 (JPEG_SHARE 区域, 64KB = 2 × 32KB 槽位)
extern jpeg_share_mem_t g_jpeg_shared_mem;

void shared_data_Init(void);
void Print_WriteSharedData(char *data);

/* JPEG 共享内存初始化 (清零图片数据区和信息区) */
void JPEG_SharedMem_Init(void);


#endif // SHARED_DATA_H