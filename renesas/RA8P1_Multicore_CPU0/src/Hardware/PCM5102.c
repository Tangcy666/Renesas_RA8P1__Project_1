// #include "PCM5102.h"

// /*******************************************************************************************************************
//  * 引脚电平操作
//  ******************************************************************************************************************/
// #define DIN_HIGH()  R_IOPORT_PinWrite(&g_ioport_ctrl, PCM5102_PIN_DIN, BSP_IO_LEVEL_HIGH)
// #define DIN_LOW()   R_IOPORT_PinWrite(&g_ioport_ctrl, PCM5102_PIN_DIN, BSP_IO_LEVEL_LOW)
// #define LRCK_HIGH() R_IOPORT_PinWrite(&g_ioport_ctrl, PCM5102_PIN_LRCK, BSP_IO_LEVEL_HIGH)
// #define LRCK_LOW()  R_IOPORT_PinWrite(&g_ioport_ctrl, PCM5102_PIN_LRCK, BSP_IO_LEVEL_LOW)

// /*******************************************************************************************************************
//  * I2S发送状态
//  * bit_counter: 当前声道内已发送的位数 (0~15)
//  * is_left_channel: 1=左声道, 0=右声道
//  * current_sample_left: 当前左声道样本
//  * current_sample_right: 当前右声道样本
//  * p_audio_buf: 音频数据缓冲区指针
//  * buf_num_samples: 缓冲区样本数
//  * buf_index: 当前播放到的样本索引
//  * playing: 是否正在播放
//  ******************************************************************************************************************/
// static volatile uint8_t  s_bit_counter      = 0;
// static volatile uint8_t  s_is_left_channel  = 1;
// static volatile int16_t  s_current_left     = 0;
// static volatile int16_t  s_current_right    = 0;
// static const    int16_t *s_p_audio_buf      = NULL;
// static volatile uint16_t s_buf_num_samples  = 0;
// static volatile uint16_t s_buf_index        = 0;
// static volatile uint8_t  s_playing          = 0;



// /*******************************************************************************************************************
//  * @brief  GPIO初始化, 配置PCM5102所有引脚
//  * @param  无
//  * @retval 无
//  ******************************************************************************************************************/
// static void PCM5102_GPIO_Init(void)
// {
//     uint32_t pin_cfg_out = IOPORT_CFG_PORT_DIRECTION_OUTPUT | IOPORT_CFG_PORT_OUTPUT_LOW;

//     /* DIN - GPIO输出 */
//     R_IOPORT_PinCfg(&g_ioport_ctrl, PCM5102_PIN_DIN, pin_cfg_out);
//     DIN_LOW();

//     /* LRCK - GPIO输出 */
//     R_IOPORT_PinCfg(&g_ioport_ctrl, PCM5102_PIN_LRCK, pin_cfg_out);
//     LRCK_LOW();

//     /* BCK引脚由GPT定时器GTIOCA输出, 无需手动配置为GPIO */

//     /* FLT - GPIO输出, 正常延迟模式 */
//     R_IOPORT_PinCfg(&g_ioport_ctrl, PCM5102_PIN_FLT, pin_cfg_out);
//     R_IOPORT_PinWrite(&g_ioport_ctrl, PCM5102_PIN_FLT, BSP_IO_LEVEL_LOW);

//     /* DEMP - GPIO输出, 关闭去加重 */
//     R_IOPORT_PinCfg(&g_ioport_ctrl, PCM5102_PIN_DEMP, pin_cfg_out);
//     R_IOPORT_PinWrite(&g_ioport_ctrl, PCM5102_PIN_DEMP, BSP_IO_LEVEL_LOW);

//     /* XSMT - GPIO输出, 静音状态(初始化时静音) */
//     R_IOPORT_PinCfg(&g_ioport_ctrl, PCM5102_PIN_XSMT, pin_cfg_out);
//     R_IOPORT_PinWrite(&g_ioport_ctrl, PCM5102_PIN_XSMT, BSP_IO_LEVEL_LOW);

//     /* FMT - GPIO输出, I2S格式 */
//     R_IOPORT_PinCfg(&g_ioport_ctrl, PCM5102_PIN_FMT, pin_cfg_out);
//     R_IOPORT_PinWrite(&g_ioport_ctrl, PCM5102_PIN_FMT, BSP_IO_LEVEL_LOW);
// }

// /*******************************************************************************************************************
//  * @brief  定时器中断回调函数
//  *         每个BCK周期调用一次(256KHz), 在BCK下降沿更新数据
//  *         I2S格式: LRCK高=左声道, LRCK低=右声道
//  *         数据在BCK上升沿被PCM5102采样, 因此在下降沿切换数据
//  * @param  p_args: 定时器回调参数
//  * @retval 无
//  ******************************************************************************************************************/
// void g_timer0_for_i2s_callback(timer_callback_args_t *p_args)
// {
//     (void)p_args;

//     if (!s_playing)
//     {
//         DIN_LOW();
//         return;
//     }

//     /* 发送当前位: MSB优先 */
//     if (s_is_left_channel)
//     {
//         if (s_current_left & (1 << (PCM5102_BIT_DEPTH - 1 - s_bit_counter)))
//         {
//             DIN_HIGH();
//         }
//         else
//         {
//             DIN_LOW();
//         }
//     }
//     else
//     {
//         if (s_current_right & (1 << (PCM5102_BIT_DEPTH - 1 - s_bit_counter)))
//         {
//             DIN_HIGH();
//         }
//         else
//         {
//             DIN_LOW();
//         }
//     }

//     s_bit_counter++;

//     if (s_bit_counter >= PCM5102_BIT_DEPTH)
//     {
//         s_bit_counter = 0;

//         /* 切换声道 */
//         if (s_is_left_channel)
//         {
//             /* 左声道发完, 切换到右声道 */
//             s_is_left_channel = 0;
//             LRCK_LOW();

//             /* I2S格式: 右声道数据延迟一个BCK, 首位保持前一个位的值 */
//         }
//         else
//         {
//             /* 右声道发完, 切换到左声道, 加载下一个样本 */
//             s_is_left_channel = 1;
//             LRCK_HIGH();

//             /* 加载下一个样本 */
//             s_buf_index++;
//             if (s_buf_index >= s_buf_num_samples)
//             {
//                 s_playing = 0;
//                 DIN_LOW();
//                 LRCK_LOW();

//                 /* 静音并停止定时器 */
//                 R_IOPORT_PinWrite(&g_ioport_ctrl, PCM5102_PIN_XSMT, BSP_IO_LEVEL_LOW);
//                 R_GPT_Stop(&g_timer0_for_i2s_ctrl);
//                 return;
//             }

//             /* 从单声道缓冲区读取数据, 左右声道相同 */
//             if (s_p_audio_buf != NULL)
//             {
//                 s_current_left  = s_p_audio_buf[s_buf_index];
//                 s_current_right = s_current_left;
//             }
//             else
//             {
//                 s_current_left  = 0;
//                 s_current_right = 0;
//             }
//         }
//     }
// }

// /*******************************************************************************************************************
//  * @brief  PCM5102初始化
//  *         配置GPIO, 启动BCK定时器(但数据输出暂停)
//  * @param  无
//  * @retval 无
//  ******************************************************************************************************************/
// void PCM5102_Init(void)
// {
//     /* GPIO初始化 */
//     PCM5102_GPIO_Init();

//     /* 初始化I2S状态 */
//     s_bit_counter     = 0;
//     s_is_left_channel = 1;
//     s_current_left    = 0;
//     s_current_right   = 0;
//     s_playing         = 0;
//     s_buf_index       = 0;

//     /* LRCK初始为高(左声道) */
//     LRCK_HIGH();

//     /* 启动BCK定时器 */
//     R_GPT_Open(&g_timer0_for_i2s_ctrl, &g_timer0_for_i2s_cfg);
//     R_GPT_Start(&g_timer0_for_i2s_ctrl);
// }

// /*******************************************************************************************************************
//  * @brief  开始播放音频数据
//  * @param  无
//  * @retval 无
//  ******************************************************************************************************************/
// void PCM5102_Start(void)
// {
//     /* 解除静音 */
//     R_IOPORT_PinWrite(&g_ioport_ctrl, PCM5102_PIN_XSMT, BSP_IO_LEVEL_HIGH);
// }

// /*******************************************************************************************************************
//  * @brief  停止播放音频数据
//  * @param  无
//  * @retval 无
//  ******************************************************************************************************************/
// void PCM5102_Stop(void)
// {
//     s_playing = 0;
//     DIN_LOW();
//     LRCK_LOW();

//     /* 静音并停止定时器 */
//     R_IOPORT_PinWrite(&g_ioport_ctrl, PCM5102_PIN_XSMT, BSP_IO_LEVEL_LOW);
//     R_GPT_Stop(&g_timer0_for_i2s_ctrl);
// }

// /*******************************************************************************************************************
//  * @brief  软静音
//  * @param  无
//  * @retval 无
//  ******************************************************************************************************************/
// void PCM5102_Mute(void)
// {
//     R_IOPORT_PinWrite(&g_ioport_ctrl, PCM5102_PIN_XSMT, BSP_IO_LEVEL_LOW);
// }

// /*******************************************************************************************************************
//  * @brief  解除静音
//  * @param  无
//  * @retval 无
//  ******************************************************************************************************************/
// void PCM5102_Unmute(void)
// {
//     R_IOPORT_PinWrite(&g_ioport_ctrl, PCM5102_PIN_XSMT, BSP_IO_LEVEL_HIGH);
// }

// /*******************************************************************************************************************
//  * @brief  写入音频数据缓冲区并开始播放
//  *         数据格式: 单声道存储, 播放时左右声道输出相同数据
//  * @param  p_data: 单声道音频数据指针
//  * @param  num_samples: 采样数
//  * @retval 无
//  ******************************************************************************************************************/
// void PCM5102_WriteBuffer(const int16_t *p_data, uint16_t num_samples)
// {
//     /* 等待上一次播放结束 */
//     while (s_playing)
//     {
//         ;
//     }

//     /* 设置缓冲区(单声道格式) */
//     s_p_audio_buf     = p_data;
//     s_buf_num_samples = num_samples;
//     s_buf_index       = 0;

//     /* 加载第一个样本(左右声道相同) */
//     if (s_p_audio_buf != NULL)
//     {
//         s_current_left  = s_p_audio_buf[0];
//         s_current_right = s_current_left;
//     }
//     else
//     {
//         s_current_left  = 0;
//         s_current_right = 0;
//     }

//     /* 重置I2S状态 */
//     s_bit_counter     = 0;
//     s_is_left_channel = 1;
//     LRCK_HIGH();

//     /* 解除静音 */
//     PCM5102_Unmute();

//     /* 启动定时器 */
//     R_GPT_Start(&g_timer0_for_i2s_ctrl);

//     /* 开始播放 */
//     s_playing = 1;
// }
