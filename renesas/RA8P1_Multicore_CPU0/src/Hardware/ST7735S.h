#ifndef ST7735S_H_
#define ST7735S_H_

#include "hal_data.h"

/*******************************************************************************************************************
 * ST7735S 128x160 1.8寸 RGB TFT 驱动
 * 硬件SPI (g_sci_spi0 + DMAC) 通信
 * P601 - SCK (SCI0 SPI时钟, 硬件驱动)
 * P603 - MOSI (SCI0 SPI数据, 硬件驱动)
 * P602 - RST (复位)
 * P604 - DC  (数据/命令)
 * P605 - CS  (片选)
 ******************************************************************************************************************/

/*******************************************************************************************************************
 * 引脚定义
 * P601 - SCK  (SCI0 SPI时钟, 硬件驱动)
 * P603 - MOSI (SCI0 SPI数据, 硬件驱动)
 * P602 - RST  (复位)
 * P604 - DC   (数据/命令)
 * P605 - CS   (片选)
 ******************************************************************************************************************/
#define ST7735S_PIN_RST BSP_IO_PORT_06_PIN_02
#define ST7735S_PIN_DC  BSP_IO_PORT_06_PIN_04
#define ST7735S_PIN_CS  BSP_IO_PORT_06_PIN_05

/* 屏幕尺寸 */
#define ST7735S_WIDTH 128
#define ST7735S_HEIGHT 160

/* 偏移量 (1.8寸屏的列偏移为0, 行偏移为0) */
#define ST7735S_COL_OFFSET 0
#define ST7735S_ROW_OFFSET 0

/* 常用颜色定义 (RGB565) */
#define ST7735S_COLOR_BLACK 0x0000
#define ST7735S_COLOR_WHITE 0xFFFF
#define ST7735S_COLOR_RED 0xF800
#define ST7735S_COLOR_GREEN 0x07E0
#define ST7735S_COLOR_BLUE 0x001F
#define ST7735S_COLOR_YELLOW 0xFFE0
#define ST7735S_COLOR_CYAN 0x07FF
#define ST7735S_COLOR_MAGENTA 0xF81F
#define ST7735S_COLOR_ORANGE 0xFD20
#define ST7735S_COLOR_GRAY 0x8410
#define ST7735S_COLOR_DARKGREEN 0x03E0

/* 初始化与基础操作 */
void ST7735S_Init(void);
void ST7735S_Clear(uint16_t color);
void ST7735S_SetRotation(uint8_t rotation);

/* 绘图操作 */
void ST7735S_DrawPixel(uint8_t x, uint8_t y, uint16_t color);
void ST7735S_DrawHLine(uint8_t x, uint8_t y, uint8_t len, uint16_t color);
void ST7735S_DrawVLine(uint8_t x, uint8_t y, uint8_t len, uint16_t color);
void ST7735S_DrawRect(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint16_t color);
void ST7735S_FillRect(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint16_t color);
void ST7735S_DrawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color);
void ST7735S_DrawCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color);

/* 图像显示 */
void ST7735S_DrawImage(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, const uint16_t *p_data);
void ST7735S_DrawRGB888Scaled(const uint8_t *p_rgb888, uint16_t src_width, uint16_t src_height);

/* 文字显示 */
void ST7735S_DrawChar(uint8_t x, uint8_t y, char ch, uint16_t fg, uint16_t bg);
void ST7735S_DrawString(uint8_t x, uint8_t y, const char *str, uint16_t fg, uint16_t bg);

#endif /* ST7735S_H_ */
