#ifndef CEU_APP_H_
#define CEU_APP_H_

#include "hal_data.h"
#include "camera_sensor.h"
#include "../Software/shared_data.h"

/***********************************************************************************************************************
 * 图像缓冲区定义
 * 256x192: 256*192*2 = 98304 bytes (~96KB) - 存SRAM
 **********************************************************************************************************************/
#define CEU_CAPTURE_TIMEOUT_MS          (500U)  /* 500ms超时,15fps帧周期67ms留7x余量 */

/* 全局图像缓冲区声明 */
extern uint8_t g_rgb_buf[CUSTOM_256x192_WIDTH * CUSTOM_256x192_HEIGHT * 3];
extern uint8_t g_image_buf_qvga[CUSTOM_256x192_WIDTH * CUSTOM_256x192_HEIGHT * CAMERA_BYTES_PER_PIXEL] BSP_ALIGN_VARIABLE(8);
extern uint8_t g_image_buf_b[CUSTOM_256x192_WIDTH * CUSTOM_256x192_HEIGHT * CAMERA_BYTES_PER_PIXEL] BSP_ALIGN_VARIABLE(8);
extern volatile bool g_ceu_capture_done;
extern volatile uint32_t g_ceu_hd_count;
extern volatile uint32_t g_ceu_vd_count;
extern volatile uint32_t g_ceu_error_event;

/* 连续捕获 (双缓冲 ping-pong) */
extern volatile bool g_frame_ready;      /* 新帧就绪标志 (主循环消费) */
extern volatile uint8_t *g_ready_buf;    /* 已完成的帧缓冲区指针 */

/***********************************************************************************************************************
 * Function Declarations
 **********************************************************************************************************************/
fsp_err_t ceu_capture_init(void);
fsp_err_t ceu_capture_start(uint8_t *p_buf);
fsp_err_t ceu_capture_wait(void);
fsp_err_t ceu_capture_close(void);
void ceu_reset_counters(void);

/* 连续捕获: 启动后自动 ping-pong, 每帧 FRAME_END 在 callback 里重启 */
fsp_err_t ceu_continuous_start(void);
void yuv422_yuyv_to_rgb888(const uint8_t *p_yuyv, uint8_t *p_rgb, uint32_t width, uint32_t height);

/* CEU回调函数 - 需与FSP配置中g_ceu0_callback名称一致 */
void g_ceu0_callback(capture_callback_args_t *p_args);


fsp_err_t camera_init_main(void);

/* ============================================================ */
/* JPEG 编码器 (YUV422 YUYV → 标准 JPEG)                        */
/* 生成标准 JPEG 文件, 可被任何 JPEG 解码器读取                  */
/* 采用 4:2:0 采样, 8x8 DCT-II + 量化 + Huffman 编码            */
/* ============================================================ */

/* JPEG 编码器初始化 (预计算 DCT cos 表和 Huffman 码表, 需在使用前调用一次) */
void JPEG_Encoder_Init(void);

/**
 * @brief  YUV422 (YUYV) → JPEG 编码, 存入共享内存结构体
 * @param  yuyv      YUV422 YUYV 格式输入缓冲区
 * @param  width     图像宽度 (像素)
 * @param  height    图像高度 (像素)
 * @param  jpeg_mem  JPEG 共享内存结构体指针 (63KB 数据区 + 1KB 信息区)
 * @retval 0=成功, -1=失败 (缓冲区溢出等)
 */
int YUV422_To_JPEG(const uint8_t *yuyv, uint32_t width, uint32_t height,
                   jpeg_shared_memory_t *jpeg_mem);



#endif /* CEU_APP_H_ */
