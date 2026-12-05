#include "ST7735S.h"
#include "hal_data.h"

/* GPIO引脚操作 (仅CS, DC, RST由GPIO控制) */
#define RST_HIGH() R_IOPORT_PinWrite(&g_ioport_ctrl, ST7735S_PIN_RST, BSP_IO_LEVEL_HIGH)
#define RST_LOW()  R_IOPORT_PinWrite(&g_ioport_ctrl, ST7735S_PIN_RST, BSP_IO_LEVEL_LOW)
#define DC_HIGH()  R_IOPORT_PinWrite(&g_ioport_ctrl, ST7735S_PIN_DC, BSP_IO_LEVEL_HIGH)
#define DC_LOW()   R_IOPORT_PinWrite(&g_ioport_ctrl, ST7735S_PIN_DC, BSP_IO_LEVEL_LOW)
#define CS_HIGH()  R_IOPORT_PinWrite(&g_ioport_ctrl, ST7735S_PIN_CS, BSP_IO_LEVEL_HIGH)
#define CS_LOW()   R_IOPORT_PinWrite(&g_ioport_ctrl, ST7735S_PIN_CS, BSP_IO_LEVEL_LOW)

/* SPI DMA传输完成标志 */
static volatile bool s_spi_xfer_done = false;

/* SPI发送缓冲区 (DMA需要稳定内存地址) */
static uint8_t s_spi_tx_buf[2];

/* 行缓冲区 (最大128像素 * 2字节 = 256字节) */
static uint8_t s_line_buf[ST7735S_WIDTH * 2];

/*******************************************************************************************************************
 * @brief  SCI SPI回调函数 - DMAC传输完成时设置标志
 * @param  p_args: SPI回调参数
 * @retval 无
 ******************************************************************************************************************/
void sci_b_spi_callback(spi_callback_args_t *p_args)
{
  if (SPI_EVENT_TRANSFER_COMPLETE == p_args->event)
  {
    s_spi_xfer_done = true;
  }
}

/*******************************************************************************************************************
 * @brief  硬件SPI发送数据 (阻塞等待DMA完成)
 * @param  p_data: 数据指针
 * @param  len: 数据长度(字节)
 * @retval 无
 ******************************************************************************************************************/
static void ST7735S_SPI_Write(const uint8_t *p_data, uint32_t len)
{
  s_spi_xfer_done = false;
  R_SCI_B_SPI_Write(&g_sci_spi0_ctrl, p_data, len, SPI_BIT_WIDTH_8_BITS);
  while (!s_spi_xfer_done)
  {
    ;
  }
}

/*******************************************************************************************************************
 * @brief  发送命令字节
 * @param  cmd: 命令字节
 * @retval 无
 ******************************************************************************************************************/
static void ST7735S_WriteCommand(uint8_t cmd)
{
  CS_LOW();
  DC_LOW();
  s_spi_tx_buf[0] = cmd;
  ST7735S_SPI_Write(s_spi_tx_buf, 1);
  CS_HIGH();
}

/*******************************************************************************************************************
 * @brief  发送数据字节
 * @param  data: 数据字节
 * @retval 无
 ******************************************************************************************************************/
static void ST7735S_WriteData8(uint8_t data)
{
  CS_LOW();
  DC_HIGH();
  s_spi_tx_buf[0] = data;
  ST7735S_SPI_Write(s_spi_tx_buf, 1);
  CS_HIGH();
}

/*******************************************************************************************************************
 * @brief  发送16位数据
 * @param  data: 16位数据
 * @retval 无
 ******************************************************************************************************************/
static void ST7735S_WriteData16(uint16_t data)
{
  CS_LOW();
  DC_HIGH();
  s_spi_tx_buf[0] = (uint8_t)(data >> 8);
  s_spi_tx_buf[1] = (uint8_t)(data & 0xFF);
  ST7735S_SPI_Write(s_spi_tx_buf, 2);
  CS_HIGH();
}

/*******************************************************************************************************************
 * @brief  配置GPIO引脚为输出模式 (仅RST, DC, CS)
 * @param  无
 * @retval 无
 ******************************************************************************************************************/
static void ST7735S_GPIO_Init(void)
{
  uint32_t pin_cfg = IOPORT_CFG_PORT_DIRECTION_OUTPUT | IOPORT_CFG_PORT_OUTPUT_HIGH;

  R_IOPORT_PinCfg(&g_ioport_ctrl, ST7735S_PIN_RST, pin_cfg);
  R_IOPORT_PinCfg(&g_ioport_ctrl, ST7735S_PIN_DC, pin_cfg);
  R_IOPORT_PinCfg(&g_ioport_ctrl, ST7735S_PIN_CS, pin_cfg);

  /* 初始电平: CS高(未选中), RST高, DC高 */
  CS_HIGH();
  RST_HIGH();
  DC_HIGH();
}

/*******************************************************************************************************************
 * @brief  ST7735S硬件复位
 * @param  无
 * @retval 无
 ******************************************************************************************************************/
static void ST7735S_Reset(void)
{
  RST_HIGH();
  R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  RST_LOW();
  R_BSP_SoftwareDelay(10, BSP_DELAY_UNITS_MILLISECONDS);
  RST_HIGH();
  R_BSP_SoftwareDelay(120, BSP_DELAY_UNITS_MILLISECONDS);
}

/*******************************************************************************************************************
 * @brief  设置显示窗口区域
 * @param  x0: 起始列
 * @param  y0: 起始行
 * @param  x1: 结束列
 * @param  y1: 结束行
 * @retval 无
 ******************************************************************************************************************/
static void ST7735S_SetWindow(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1)
{
  /* 列地址设置 (CASET) */
  ST7735S_WriteCommand(0x2A);
  ST7735S_WriteData8(0x00);
  ST7735S_WriteData8(x0 + ST7735S_COL_OFFSET);
  ST7735S_WriteData8(0x00);
  ST7735S_WriteData8(x1 + ST7735S_COL_OFFSET);

  /* 行地址设置 (RASET) */
  ST7735S_WriteCommand(0x2B);
  ST7735S_WriteData8(0x00);
  ST7735S_WriteData8(y0 + ST7735S_ROW_OFFSET);
  ST7735S_WriteData8(0x00);
  ST7735S_WriteData8(y1 + ST7735S_ROW_OFFSET);

  /* 写入显示内存 */
  ST7735S_WriteCommand(0x2C);
}

/*******************************************************************************************************************
 * @brief  ST7735S初始化
 * @param  无
 * @retval 无
 ******************************************************************************************************************/
void ST7735S_Init(void)
{
  /* GPIO初始化 */
  ST7735S_GPIO_Init();

  /* 打开硬件SPI */
  R_SCI_B_SPI_Open(&g_sci_spi0_ctrl, &g_sci_spi0_cfg);

  /* 硬件复位 */
  ST7735S_Reset();

  /* 软件复位 */
  ST7735S_WriteCommand(0x01); /* SWRESET */
  R_BSP_SoftwareDelay(120, BSP_DELAY_UNITS_MILLISECONDS);

  /* 退出睡眠模式 */
  ST7735S_WriteCommand(0x11); /* SLPOUT */
  R_BSP_SoftwareDelay(120, BSP_DELAY_UNITS_MILLISECONDS);

  /* 帧率控制 (正常模式) */
  ST7735S_WriteCommand(0xB1);
  ST7735S_WriteData8(0x01); /* RTNA: 1-line front porch */
  ST7735S_WriteData8(0x2C); /* FPA: 44-line back porch */
  ST7735S_WriteData8(0x2D); /* BPA: 45-line back porch */

  /* 帧率控制 (空闲模式) */
  ST7735S_WriteCommand(0xB2);
  ST7735S_WriteData8(0x01);
  ST7735S_WriteData8(0x2C);
  ST7735S_WriteData8(0x2D);

  /* 帧率控制 (部分模式) */
  ST7735S_WriteCommand(0xB3);
  ST7735S_WriteData8(0x01);
  ST7735S_WriteData8(0x2C);
  ST7735S_WriteData8(0x2D);
  ST7735S_WriteData8(0x01);
  ST7735S_WriteData8(0x2C);
  ST7735S_WriteData8(0x2D);

  /* 列反转 */
  ST7735S_WriteCommand(0xB4);
  ST7735S_WriteData8(0x07); /* 列反转 */

  /* 电压控制 */
  ST7735S_WriteCommand(0xC0);
  ST7735S_WriteData8(0xA2);
  ST7735S_WriteData8(0x02);
  ST7735S_WriteData8(0x84);

  ST7735S_WriteCommand(0xC1);
  ST7735S_WriteData8(0xC5);

  ST7735S_WriteCommand(0xC2);
  ST7735S_WriteData8(0x0A);
  ST7735S_WriteData8(0x00);

  ST7735S_WriteCommand(0xC3);
  ST7735S_WriteData8(0x8A);
  ST7735S_WriteData8(0x2A);

  ST7735S_WriteCommand(0xC4);
  ST7735S_WriteData8(0x8A);
  ST7735S_WriteData8(0xEE);

  /* VCOM电压设置 */
  ST7735S_WriteCommand(0xC5);
  ST7735S_WriteData8(0x0E);

  /* MADCTL - 内存数据访问控制 (180°旋转: MY=0, MX=0, RGB顺序) */
  ST7735S_WriteCommand(0x36);
  ST7735S_WriteData8(0x00); /* RGB, 行/列顺序翻转(180°) */

  /* RGB颜色设置 */
  ST7735S_WriteCommand(0xE0);
  ST7735S_WriteData8(0x0F);
  ST7735S_WriteData8(0x1A);
  ST7735S_WriteData8(0x0F);
  ST7735S_WriteData8(0x18);
  ST7735S_WriteData8(0x2F);
  ST7735S_WriteData8(0x28);
  ST7735S_WriteData8(0x20);
  ST7735S_WriteData8(0x22);
  ST7735S_WriteData8(0x1F);
  ST7735S_WriteData8(0x1B);
  ST7735S_WriteData8(0x23);
  ST7735S_WriteData8(0x37);
  ST7735S_WriteData8(0x00);
  ST7735S_WriteData8(0x07);
  ST7735S_WriteData8(0x02);
  ST7735S_WriteData8(0x10);

  ST7735S_WriteCommand(0xE1);
  ST7735S_WriteData8(0x0F);
  ST7735S_WriteData8(0x1B);
  ST7735S_WriteData8(0x0F);
  ST7735S_WriteData8(0x17);
  ST7735S_WriteData8(0x33);
  ST7735S_WriteData8(0x2C);
  ST7735S_WriteData8(0x29);
  ST7735S_WriteData8(0x2E);
  ST7735S_WriteData8(0x30);
  ST7735S_WriteData8(0x30);
  ST7735S_WriteData8(0x39);
  ST7735S_WriteData8(0x3F);
  ST7735S_WriteData8(0x00);
  ST7735S_WriteData8(0x07);
  ST7735S_WriteData8(0x03);
  ST7735S_WriteData8(0x10);

  /* 正常显示模式 */
  ST7735S_WriteCommand(0x13); /* NORON */

  /* 设置像素格式: 16bit/pixel (RGB565) */
  ST7735S_WriteCommand(0x3A);
  ST7735S_WriteData8(0x05);

  /* 开启显示 */
  ST7735S_WriteCommand(0x29); /* DISPON */
  R_BSP_SoftwareDelay(100, BSP_DELAY_UNITS_MILLISECONDS);

  /* 清屏为黑色 */
  ST7735S_Clear(ST7735S_COLOR_BLACK);
}

/*******************************************************************************************************************
 * @brief  清屏
 * @param  color: 填充颜色 (RGB565)
 * @retval 无
 ******************************************************************************************************************/
void ST7735S_Clear(uint16_t color)
{
  ST7735S_FillRect(0, 0, ST7735S_WIDTH - 1, ST7735S_HEIGHT - 1, color);
}

/*******************************************************************************************************************
 * @brief  填充矩形区域 (使用行缓冲区+DMA批量发送)
 * @param  x0: 起始列
 * @param  y0: 起始行
 * @param  x1: 结束列
 * @param  y1: 结束行
 * @param  color: 填充颜色 (RGB565)
 * @retval 无
 ******************************************************************************************************************/
void ST7735S_FillRect(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint16_t color)
{
  uint16_t width = (uint16_t)(x1 - x0 + 1);
  uint16_t height = (uint16_t)(y1 - y0 + 1);

  ST7735S_SetWindow(x0, y0, x1, y1);

  /* 填充行缓冲区为指定颜色 */
  for (uint16_t i = 0; i < width; i++)
  {
    s_line_buf[i * 2] = (uint8_t)(color >> 8);
    s_line_buf[i * 2 + 1] = (uint8_t)(color & 0xFF);
  }

  CS_LOW();
  DC_HIGH();

  uint16_t row_bytes = width * 2;
  for (uint16_t row = 0; row < height; row++)
  {
    ST7735S_SPI_Write(s_line_buf, row_bytes);
  }

  CS_HIGH();
}

/*******************************************************************************************************************
 * @brief  画单个像素点
 * @param  x: 列坐标
 * @param  y: 行坐标
 * @param  color: 颜色 (RGB565)
 * @retval 无
 ******************************************************************************************************************/
void ST7735S_DrawPixel(uint8_t x, uint8_t y, uint16_t color)
{
  if (x >= ST7735S_WIDTH || y >= ST7735S_HEIGHT)
  {
    return;
  }

  ST7735S_SetWindow(x, y, x, y);
  ST7735S_WriteData16(color);
}

/*******************************************************************************************************************
 * @brief  画水平线
 * @param  x: 起始列
 * @param  y: 行坐标
 * @param  len: 线长度(像素数)
 * @param  color: 颜色 (RGB565)
 * @retval 无
 ******************************************************************************************************************/
void ST7735S_DrawHLine(uint8_t x, uint8_t y, uint8_t len, uint16_t color)
{
  if (y >= ST7735S_HEIGHT)
  {
    return;
  }
  uint8_t x_end = x + len - 1;
  if (x_end >= ST7735S_WIDTH)
  {
    x_end = ST7735S_WIDTH - 1;
  }
  ST7735S_FillRect(x, y, x_end, y, color);
}

/*******************************************************************************************************************
 * @brief  画垂直线
 * @param  x: 列坐标
 * @param  y: 起始行
 * @param  len: 线长度(像素数)
 * @param  color: 颜色 (RGB565)
 * @retval 无
 ******************************************************************************************************************/
void ST7735S_DrawVLine(uint8_t x, uint8_t y, uint8_t len, uint16_t color)
{
  if (x >= ST7735S_WIDTH)
  {
    return;
  }
  uint8_t y_end = y + len - 1;
  if (y_end >= ST7735S_HEIGHT)
  {
    y_end = ST7735S_HEIGHT - 1;
  }
  ST7735S_FillRect(x, y, x, y_end, color);
}

/*******************************************************************************************************************
 * @brief  画矩形边框
 * @param  x0: 起始列
 * @param  y0: 起始行
 * @param  x1: 结束列
 * @param  y1: 结束行
 * @param  color: 颜色 (RGB565)
 * @retval 无
 ******************************************************************************************************************/
void ST7735S_DrawRect(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint16_t color)
{
  ST7735S_DrawHLine(x0, y0, x1 - x0 + 1, color);
  ST7735S_DrawHLine(x0, y1, x1 - x0 + 1, color);
  ST7735S_DrawVLine(x0, y0, y1 - y0 + 1, color);
  ST7735S_DrawVLine(x1, y0, y1 - y0 + 1, color);
}

/*******************************************************************************************************************
 * @brief  写入图像数据到指定区域 (使用行缓冲区+DMA批量发送)
 * @param  x0: 起始列
 * @param  y0: 起始行
 * @param  x1: 结束列
 * @param  y1: 结束行
 * @param  p_data: RGB565图像数据指针
 * @retval 无
 ******************************************************************************************************************/
void ST7735S_DrawImage(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, const uint16_t *p_data)
{
  uint16_t width = (uint16_t)(x1 - x0 + 1);
  uint16_t height = (uint16_t)(y1 - y0 + 1);

  ST7735S_SetWindow(x0, y0, x1, y1);

  CS_LOW();
  DC_HIGH();

  for (uint16_t row = 0; row < height; row++)
  {
    for (uint16_t col = 0; col < width; col++)
    {
      uint16_t pixel = p_data[row * width + col];
      s_line_buf[col * 2] = (uint8_t)(pixel >> 8);
      s_line_buf[col * 2 + 1] = (uint8_t)(pixel & 0xFF);
    }
    ST7735S_SPI_Write(s_line_buf, width * 2);
  }

  CS_HIGH();
}

/*******************************************************************************************************************
 * @brief  设置显示方向
 * @param  rotation: 0=0度, 1=90度, 2=180度, 3=270度
 * @retval 无
 ******************************************************************************************************************/
void ST7735S_SetRotation(uint8_t rotation)
{
  ST7735S_WriteCommand(0x36);
  switch (rotation)
  {
  case 0:
    ST7735S_WriteData8(0xC0);
    break;
  case 1:
    ST7735S_WriteData8(0x00);
    break;
  case 2:
    ST7735S_WriteData8(0x60);
    break;
  case 3:
    ST7735S_WriteData8(0xA0);
    break;
  default:
    ST7735S_WriteData8(0xC0);
    break;
  }
}

/*******************************************************************************************************************
 * @brief  RGB888转RGB565
 * @param  r: 红色分量 (0-255)
 * @param  g: 绿色分量 (0-255)
 * @param  b: 蓝色分量 (0-255)
 * @retval RGB565颜色值
 ******************************************************************************************************************/
static uint16_t ST7735S_RGB888ToRGB565(uint8_t r, uint8_t g, uint8_t b)
{
  /* RGB888 -> RGB565: R取高5位, G取高6位, B取高5位 */
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

/*******************************************************************************************************************
 * @brief  显示RGB888图像(横屏缩放至屏幕尺寸, 使用行缓冲区+DMA批量发送)
 * @param  p_rgb888: RGB888图像数据指针 (每像素3字节: R,G,B)
 * @param  src_width: 源图像宽度
 * @param  src_height: 源图像高度
 * @retval 无
 * @note   将图像旋转90度横屏显示: 屏幕x轴对应图像y轴, 屏幕y轴对应图像x轴
 *         不改变屏幕MADCTL方向, 仅在数据映射上实现横屏
 ******************************************************************************************************************/
void ST7735S_DrawRGB888Scaled(const uint8_t *p_rgb888, uint16_t src_width, uint16_t src_height)
{
  uint16_t src_x, src_y;
  uint32_t src_idx;
  uint8_t r, g, b;
  uint16_t rgb565;

  /* 设置全屏显示窗口 */
  ST7735S_SetWindow(0, 0, ST7735S_WIDTH - 1, ST7735S_HEIGHT - 1);

  CS_LOW();
  DC_HIGH();

  /* 横屏映射: 屏幕x(0~127)对应图像y, 屏幕y(0~159)对应图像x */
  for (uint8_t y = 0; y < ST7735S_HEIGHT; y++)
  {
    /* 屏幕y轴 -> 源图像x轴 (图像宽度映射到屏幕高度) */
    src_x = (uint16_t)((uint32_t)y * src_width / ST7735S_HEIGHT);

    for (uint8_t x = 0; x < ST7735S_WIDTH; x++)
    {
      /* 屏幕x轴 -> 源图像y轴 (图像高度映射到屏幕宽度) */
      src_y = (uint16_t)((uint32_t)x * src_height / ST7735S_WIDTH);

      /* 计算源图像像素索引 (RGB888: 每像素3字节) */
      src_idx = (src_y * src_width + src_x) * 3;

      /* 读取RGB分量 */
      r = p_rgb888[src_idx];
      g = p_rgb888[src_idx + 1];
      b = p_rgb888[src_idx + 2];

      /* 转换为RGB565并写入行缓冲区 */
      rgb565 = ST7735S_RGB888ToRGB565(r, g, b);
      s_line_buf[x * 2] = (uint8_t)(rgb565 >> 8);
      s_line_buf[x * 2 + 1] = (uint8_t)(rgb565 & 0xFF);
    }

    /* 逐行通过DMA发送 */
    ST7735S_SPI_Write(s_line_buf, ST7735S_WIDTH * 2);
  }

  CS_HIGH();
}

/*******************************************************************************************************************
 * 5x7 ASCII字体表 (0x20~0x7E, 每字符5字节, 每字节一列, LSB在顶部)
 ******************************************************************************************************************/
static const uint8_t s_font5x7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, /* ' ' */
    {0x00, 0x00, 0x5F, 0x00, 0x00}, /* '!' */
    {0x00, 0x07, 0x00, 0x07, 0x00}, /* '"' */
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, /* '#' */
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, /* '$' */
    {0x23, 0x13, 0x08, 0x64, 0x62}, /* '%' */
    {0x36, 0x49, 0x55, 0x22, 0x50}, /* '&' */
    {0x00, 0x05, 0x03, 0x00, 0x00}, /* ''' */
    {0x00, 0x1C, 0x22, 0x41, 0x00}, /* '(' */
    {0x00, 0x41, 0x22, 0x1C, 0x00}, /* ')' */
    {0x14, 0x08, 0x3E, 0x08, 0x14}, /* '*' */
    {0x08, 0x08, 0x3E, 0x08, 0x08}, /* '+' */
    {0x00, 0x50, 0x30, 0x00, 0x00}, /* ',' */
    {0x08, 0x08, 0x08, 0x08, 0x08}, /* '-' */
    {0x00, 0x60, 0x60, 0x00, 0x00}, /* '.' */
    {0x20, 0x10, 0x08, 0x04, 0x02}, /* '/' */
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, /* '0' */
    {0x00, 0x42, 0x7F, 0x40, 0x00}, /* '1' */
    {0x42, 0x61, 0x51, 0x49, 0x46}, /* '2' */
    {0x21, 0x41, 0x45, 0x4B, 0x31}, /* '3' */
    {0x18, 0x14, 0x12, 0x7F, 0x10}, /* '4' */
    {0x27, 0x45, 0x45, 0x45, 0x39}, /* '5' */
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, /* '6' */
    {0x01, 0x71, 0x09, 0x05, 0x03}, /* '7' */
    {0x36, 0x49, 0x49, 0x49, 0x36}, /* '8' */
    {0x06, 0x49, 0x49, 0x29, 0x1E}, /* '9' */
    {0x00, 0x36, 0x36, 0x00, 0x00}, /* ':' */
    {0x00, 0x56, 0x36, 0x00, 0x00}, /* ';' */
    {0x08, 0x14, 0x22, 0x41, 0x00}, /* '<' */
    {0x14, 0x14, 0x14, 0x14, 0x14}, /* '=' */
    {0x00, 0x41, 0x22, 0x14, 0x08}, /* '>' */
    {0x02, 0x01, 0x51, 0x09, 0x06}, /* '?' */
    {0x32, 0x49, 0x79, 0x41, 0x3E}, /* '@' */
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, /* 'A' */
    {0x7F, 0x49, 0x49, 0x49, 0x36}, /* 'B' */
    {0x3E, 0x41, 0x41, 0x41, 0x22}, /* 'C' */
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, /* 'D' */
    {0x7F, 0x49, 0x49, 0x49, 0x41}, /* 'E' */
    {0x7F, 0x09, 0x09, 0x09, 0x01}, /* 'F' */
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, /* 'G' */
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, /* 'H' */
    {0x00, 0x41, 0x7F, 0x41, 0x00}, /* 'I' */
    {0x20, 0x40, 0x41, 0x3F, 0x01}, /* 'J' */
    {0x7F, 0x08, 0x14, 0x22, 0x41}, /* 'K' */
    {0x7F, 0x40, 0x40, 0x40, 0x40}, /* 'L' */
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, /* 'M' */
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, /* 'N' */
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, /* 'O' */
    {0x7F, 0x09, 0x09, 0x09, 0x06}, /* 'P' */
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, /* 'Q' */
    {0x7F, 0x09, 0x19, 0x29, 0x46}, /* 'R' */
    {0x46, 0x49, 0x49, 0x49, 0x31}, /* 'S' */
    {0x01, 0x01, 0x7F, 0x01, 0x01}, /* 'T' */
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, /* 'U' */
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, /* 'V' */
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, /* 'W' */
    {0x63, 0x14, 0x08, 0x14, 0x63}, /* 'X' */
    {0x07, 0x08, 0x70, 0x08, 0x07}, /* 'Y' */
    {0x61, 0x51, 0x49, 0x45, 0x43}, /* 'Z' */
    {0x00, 0x7F, 0x41, 0x41, 0x00}, /* '[' */
    {0x02, 0x04, 0x08, 0x10, 0x20}, /* '\' */
    {0x00, 0x41, 0x41, 0x7F, 0x00}, /* ']' */
    {0x04, 0x02, 0x01, 0x02, 0x04}, /* '^' */
    {0x40, 0x40, 0x40, 0x40, 0x40}, /* '_' */
    {0x00, 0x01, 0x02, 0x04, 0x00}, /* '`' */
    {0x20, 0x54, 0x54, 0x54, 0x78}, /* 'a' */
    {0x7F, 0x48, 0x44, 0x44, 0x38}, /* 'b' */
    {0x38, 0x44, 0x44, 0x44, 0x20}, /* 'c' */
    {0x38, 0x44, 0x44, 0x48, 0x7F}, /* 'd' */
    {0x38, 0x54, 0x54, 0x54, 0x18}, /* 'e' */
    {0x08, 0x7E, 0x09, 0x01, 0x02}, /* 'f' */
    {0x0C, 0x52, 0x52, 0x52, 0x3E}, /* 'g' */
    {0x7F, 0x08, 0x04, 0x04, 0x78}, /* 'h' */
    {0x00, 0x44, 0x7D, 0x40, 0x00}, /* 'i' */
    {0x20, 0x40, 0x44, 0x3D, 0x00}, /* 'j' */
    {0x7F, 0x10, 0x28, 0x44, 0x00}, /* 'k' */
    {0x00, 0x41, 0x7F, 0x40, 0x00}, /* 'l' */
    {0x7C, 0x04, 0x18, 0x04, 0x78}, /* 'm' */
    {0x7C, 0x08, 0x04, 0x04, 0x78}, /* 'n' */
    {0x38, 0x44, 0x44, 0x44, 0x38}, /* 'o' */
    {0x7C, 0x14, 0x14, 0x14, 0x08}, /* 'p' */
    {0x08, 0x14, 0x14, 0x18, 0x7C}, /* 'q' */
    {0x7C, 0x08, 0x04, 0x04, 0x08}, /* 'r' */
    {0x48, 0x54, 0x54, 0x54, 0x20}, /* 's' */
    {0x04, 0x3F, 0x44, 0x40, 0x20}, /* 't' */
    {0x3C, 0x40, 0x40, 0x20, 0x7C}, /* 'u' */
    {0x1C, 0x20, 0x40, 0x20, 0x1C}, /* 'v' */
    {0x3C, 0x40, 0x30, 0x40, 0x3C}, /* 'w' */
    {0x44, 0x28, 0x10, 0x28, 0x44}, /* 'x' */
    {0x0C, 0x50, 0x50, 0x50, 0x3C}, /* 'y' */
    {0x44, 0x64, 0x54, 0x4C, 0x44}, /* 'z' */
    {0x00, 0x08, 0x36, 0x41, 0x00}, /* '{' */
    {0x00, 0x00, 0x7F, 0x00, 0x00}, /* '|' */
    {0x00, 0x41, 0x36, 0x08, 0x00}, /* '}' */
    {0x10, 0x08, 0x08, 0x10, 0x08}, /* '~' */
};

/* 字体尺寸定义 */
#define FONT_WIDTH 5
#define FONT_HEIGHT 7
#define FONT_SPACING 1 /* 字符间距(像素) */

/*******************************************************************************************************************
 * @brief  绘制单个ASCII字符
 * @param  x: 起始列坐标
 * @param  y: 起始行坐标
 * @param  ch: ASCII字符 (0x20~0x7E)
 * @param  fg: 前景色 (RGB565)
 * @param  bg: 背景色 (RGB565)
 * @retval 无
 ******************************************************************************************************************/
void ST7735S_DrawChar(uint8_t x, uint8_t y, char ch, uint16_t fg, uint16_t bg)
{
  if (ch < 0x20 || ch > 0x7E)
  {
    ch = 0x20; /* 非法字符替换为空格 */
  }

  const uint8_t *glyph = s_font5x7[ch - 0x20];

  for (uint8_t col = 0; col < FONT_WIDTH; col++)
  {
    uint8_t line = glyph[col];
    for (uint8_t row = 0; row < FONT_HEIGHT; row++)
    {
      if ((x + col) < ST7735S_WIDTH && (y + row) < ST7735S_HEIGHT)
      {
        if (line & (1 << row))
        {
          ST7735S_DrawPixel(x + col, y + row, fg);
        }
        else
        {
          ST7735S_DrawPixel(x + col, y + row, bg);
        }
      }
    }
  }
}

/*******************************************************************************************************************
 * @brief  绘制英文字符串
 * @param  x: 起始列坐标
 * @param  y: 起始行坐标
 * @param  str: 字符串指针
 * @param  fg: 前景色 (RGB565)
 * @param  bg: 背景色 (RGB565)
 * @retval 无
 ******************************************************************************************************************/
void ST7735S_DrawString(uint8_t x, uint8_t y, const char *str, uint16_t fg, uint16_t bg)
{
  uint8_t cx = x;
  uint8_t step = FONT_WIDTH + FONT_SPACING;

  while (*str)
  {
    if (cx + step > ST7735S_WIDTH)
    {
      break; /* 超出屏幕宽度停止 */
    }
    ST7735S_DrawChar(cx, y, *str, fg, bg);
    cx += step;
    str++;
  }
}

/*******************************************************************************************************************
 * @brief  画任意角度直线 (Bresenham 算法)
 * @param  x0, y0: 起点坐标
 * @param  x1, y1: 终点坐标
 * @param  color:  颜色 (RGB565)
 * @retval 无
 * @note   坐标超出屏幕范围会被 DrawPixel 内部裁剪
 ******************************************************************************************************************/
void ST7735S_DrawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color)
{
  int16_t dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
  int16_t dy = (y1 > y0) ? (y1 - y0) : (y0 - y1);
  int16_t sx = (x0 < x1) ? 1 : -1;
  int16_t sy = (y0 < y1) ? 1 : -1;
  int16_t err = dx - dy;

  for (;;)
  {
    ST7735S_DrawPixel((uint8_t)x0, (uint8_t)y0, color);
    if (x0 == x1 && y0 == y1) break;
    int16_t e2 = 2 * err;
    if (e2 > -dy) { err -= dy; x0 += sx; }
    if (e2 <  dx) { err += dx; y0 += sy; }
  }
}

/*******************************************************************************************************************
 * @brief  画圆 (中点画圆算法)
 * @param  x0, y0: 圆心坐标
 * @param  r:      半径 (像素)
 * @param  color:  颜色 (RGB565)
 * @retval 无
 * @note   坐标超出屏幕范围会被 DrawPixel 内部裁剪
 ******************************************************************************************************************/
void ST7735S_DrawCircle(int16_t x0, int16_t y0, int16_t r, uint16_t color)
{
  if (r <= 0)
  {
    ST7735S_DrawPixel((uint8_t)x0, (uint8_t)y0, color);
    return;
  }

  int16_t x = r;
  int16_t y = 0;
  int16_t err = 1 - r;   /* 也可用 err = 0, 但 1-r 更标准 */

  while (x >= y)
  {
    ST7735S_DrawPixel((uint8_t)(x0 + x), (uint8_t)(y0 + y), color);
    ST7735S_DrawPixel((uint8_t)(x0 - x), (uint8_t)(y0 + y), color);
    ST7735S_DrawPixel((uint8_t)(x0 + x), (uint8_t)(y0 - y), color);
    ST7735S_DrawPixel((uint8_t)(x0 - x), (uint8_t)(y0 - y), color);
    ST7735S_DrawPixel((uint8_t)(x0 + y), (uint8_t)(y0 + x), color);
    ST7735S_DrawPixel((uint8_t)(x0 - y), (uint8_t)(y0 + x), color);
    ST7735S_DrawPixel((uint8_t)(x0 + y), (uint8_t)(y0 - x), color);
    ST7735S_DrawPixel((uint8_t)(x0 - y), (uint8_t)(y0 - x), color);

    y++;
    if (err < 0)
    {
      err += 2 * y + 1;
    }
    else
    {
      x--;
      err += 2 * (y - x) + 1;
    }
  }
}
