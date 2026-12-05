#include "camera_sensor.h"
#include "Software/logging.h"

/***********************************************************************************************************************
 * Private global variables
 **********************************************************************************************************************/
static volatile i2c_master_event_t s_i2c_event = (i2c_master_event_t)0;

/***********************************************************************************************************************
 * OV5640 初始化寄存器表 (基于正点原子 ATK-MC5640 init_cfg,适配瑞萨 RA8P1 CEU)
 *
 * 关键适配:
 *   0x3034: 0x1A (MIPI 10-bit) -> 0x18 (DVP 8-bit)        [CEU 数据位宽]
 *   0x4300: 0x30 (RAW/JPEG)    -> 0x31 (YUV422)            [CEU 输出格式]
 *   0x4301: 无                 -> 0x01 (YUYV 顺序)          [CEU 字节序]
 *   0x3008=0x02 唤醒 -> 由 camera_wakeup() 处理
 *   0x3824 数据右移 -> 在分辨率表中配置
 **********************************************************************************************************************/
static const sensor_reg_t s_ov5640_init_regs[] =
{
    /* 系统控制 */
    {0x3008, 0x42},                  /* 软掉电 (所有寄存器必须在掉电模式下配置) */
    {0x3103, 0x03},                  /* 系统时钟 (F407 init 官方值) */

    /* DVP 接口引脚使能 */
    {0x3017, 0xFF},
    {0x3018, 0xFF},

    /* DVP 输出模式 - 适配 CEU 8-bit DVP */
    {0x3034, 0x18},                  /* DVP 8-bit (F407: 0x1A MIPI 10-bit) */
    {0x3037, 0x13},
    {0x3108, 0x01},

    /* 模拟电路 */
    {0x3630, 0x36}, {0x3631, 0x0E}, {0x3632, 0xE2}, {0x3633, 0x12},
    {0x3621, 0xE0}, {0x3704, 0xA0}, {0x3703, 0x5A}, {0x3715, 0x78},
    {0x3717, 0x01}, {0x370B, 0x60}, {0x3705, 0x1A}, {0x3905, 0x02},
    {0x3906, 0x10}, {0x3901, 0x0A}, {0x3731, 0x12}, {0x3600, 0x08},
    {0x3601, 0x33}, {0x302D, 0x60}, {0x3620, 0x52}, {0x371B, 0x20},
    {0x471C, 0x50}, {0x3A13, 0x43}, {0x3A18, 0x00}, {0x3A19, 0xF8},
    {0x3635, 0x13}, {0x3636, 0x03}, {0x3634, 0x40}, {0x3622, 0x01},

    /* 50/60Hz 灯光条纹检测 */
    {0x3C01, 0x34}, {0x3C04, 0x28}, {0x3C05, 0x98}, {0x3C06, 0x00},
    {0x3C07, 0x08}, {0x3C08, 0x00}, {0x3C09, 0x1C}, {0x3C0A, 0x9C},
    {0x3C0B, 0x40},

    /* ISP 时序偏移 (分辨率表会覆盖) */
    {0x3810, 0x00}, {0x3811, 0x10},
    {0x3812, 0x00},

    /* 模拟电路细节 (F407 init 独有) */
    {0x3708, 0x64},

    /* BLC 黑电平校准 */
    {0x4001, 0x02},
    {0x4005, 0x1A},

    /* 系统时钟使能 */
    {0x3000, 0x00}, {0x3004, 0xFF}, {0x300E, 0x58}, {0x302E, 0x00},

    /* 输出格式 - 适配 CEU YUV422 YUYV */
    {0x4300, 0x30},
    {0x4301, 0x00},
    {0x501F, 0x00},
    {0x440E, 0x00},





    /* ISP 顶层控制 */
    {0x5000, 0xA7},

    /* AEC 目标值 */
    {0x3A0F, 0x30}, {0x3A10, 0x28}, {0x3A1B, 0x30}, {0x3A1E, 0x26},
    {0x3A11, 0x60}, {0x3A1F, 0x14},

    /* LSC 镜头阴影校正 */
    {0x5800, 0x23}, {0x5801, 0x14}, {0x5802, 0x0F}, {0x5803, 0x0F},
    {0x5804, 0x12}, {0x5805, 0x26}, {0x5806, 0x0C}, {0x5807, 0x08},
    {0x5808, 0x05}, {0x5809, 0x05}, {0x580A, 0x08}, {0x580B, 0x0D},
    {0x580C, 0x08}, {0x580D, 0x03}, {0x580E, 0x00}, {0x580F, 0x00},
    {0x5810, 0x03}, {0x5811, 0x09}, {0x5812, 0x07}, {0x5813, 0x03},
    {0x5814, 0x00}, {0x5815, 0x01}, {0x5816, 0x03}, {0x5817, 0x08},
    {0x5818, 0x0D}, {0x5819, 0x08}, {0x581A, 0x05}, {0x581B, 0x06},
    {0x581C, 0x08}, {0x581D, 0x0E}, {0x581E, 0x29}, {0x581F, 0x17},
    {0x5820, 0x11}, {0x5821, 0x11}, {0x5822, 0x15}, {0x5823, 0x28},
    {0x5824, 0x46}, {0x5825, 0x26}, {0x5826, 0x08}, {0x5827, 0x26},
    {0x5828, 0x64}, {0x5829, 0x26}, {0x582A, 0x24}, {0x582B, 0x22},
    {0x582C, 0x24}, {0x582D, 0x24}, {0x582E, 0x06}, {0x582F, 0x22},
    {0x5830, 0x40}, {0x5831, 0x42}, {0x5832, 0x24}, {0x5833, 0x26},
    {0x5834, 0x24}, {0x5835, 0x22}, {0x5836, 0x22}, {0x5837, 0x26},
    {0x5838, 0x44}, {0x5839, 0x24}, {0x583A, 0x26}, {0x583B, 0x28},
    {0x583C, 0x42}, {0x583D, 0xCE},

    /* AWB 自动白平衡 */
    {0x5180, 0xFF}, {0x5181, 0xF2}, {0x5182, 0x00}, {0x5183, 0x14},
    {0x5184, 0x25}, {0x5185, 0x24}, {0x5186, 0x09}, {0x5187, 0x09},
    {0x5188, 0x09}, {0x5189, 0x75}, {0x518A, 0x54}, {0x518B, 0xE0},
    {0x518C, 0xB2}, {0x518D, 0x42}, {0x518E, 0x3D}, {0x518F, 0x56},
    {0x5190, 0x46}, {0x5191, 0xF8}, {0x5192, 0x04}, {0x5193, 0x70},
    {0x5194, 0xF0}, {0x5195, 0xF0}, {0x5196, 0x03}, {0x5197, 0x01},
    {0x5198, 0x04}, {0x5199, 0x12}, {0x519A, 0x04}, {0x519B, 0x00},
    {0x519C, 0x06}, {0x519D, 0x82}, {0x519E, 0x38},

    /* Gamma 曲线 */
    {0x5480, 0x01}, {0x5481, 0x08}, {0x5482, 0x14}, {0x5483, 0x28},
    {0x5484, 0x51}, {0x5485, 0x65}, {0x5486, 0x71}, {0x5487, 0x7D},
    {0x5488, 0x87}, {0x5489, 0x91}, {0x548A, 0x9A}, {0x548B, 0xAA},
    {0x548C, 0xB8}, {0x548D, 0xCD}, {0x548E, 0xDD}, {0x548F, 0xEA},
    {0x5490, 0x1D},

    /* 颜色矩阵 CMX */
    {0x5381, 0x1E}, {0x5382, 0x5B}, {0x5383, 0x08}, {0x5384, 0x0A},
    {0x5385, 0x7E}, {0x5386, 0x88}, {0x5387, 0x7C}, {0x5388, 0x6C},
    {0x5389, 0x10}, {0x538A, 0x01}, {0x538B, 0x98},

    /* UV 饱和度与对比度 */
    {0x5580, 0x06}, {0x5583, 0x40}, {0x5584, 0x10}, {0x5589, 0x10},
    {0x558A, 0x00}, {0x558B, 0xF8}, {0x501D, 0x40},

    /* CIP 锐化与降噪 */
    {0x5300, 0x08}, {0x5301, 0x30}, {0x5302, 0x10}, {0x5303, 0x00},
    {0x5304, 0x08}, {0x5305, 0x30}, {0x5306, 0x08}, {0x5307, 0x16},
    {0x5309, 0x08}, {0x530A, 0x30}, {0x530B, 0x04}, {0x530C, 0x06},
    {0x5025, 0x00},

    /* DVP 接口极性 - 与 F407 一致,匹配 CEU HSYNC/VSYNC HIGH */
    {0x4740, 0x21},

    /* 注: 0x3008=0x02 唤醒由 camera_wakeup() 处理 */
    /* 注: 0x3824 数据右移在分辨率表中配置 */

    {REG_END, 0x00}
};

/**
 * VGA 640x480@15fps (基于正点原子 ATK-MC5640 jpeg_cfg,适配瑞萨 RA8P1 CEU)
 */
static const sensor_reg_t s_ov5640_vga_15fps[] =
{
    /* 输出格式 - 适配 CEU YUV422 YUYV */
    {0x501F, 0x00},

    /* PLL - PCLK=28MHz (PCLK = 24MHz*105/2/2/1 = 28MHz) */
    {0x3035, 0x21},
    {0x3036, 0x69},
    {0x3C07, 0x07},

    /* 镜像与翻转 */
    {0x3820, 0x46},
    {0x3821, 0x00},

    /* 子采样 - 2x2 binning (640x480 -> 15fps) */
    {0x3814, 0x31},
    {0x3815, 0x31},

    /* 输入窗口: 2592x1944 全分辨率 */
    {0x3800, 0x00}, {0x3801, 0x00},
    {0x3802, 0x00}, {0x3803, 0x00},
    {0x3804, 0x0A}, {0x3805, 0x3F},
    {0x3806, 0x07}, {0x3807, 0x9F},

    /* 输出分辨率 640x480 */
    {0x3808, 0x02}, {0x3809, 0x80},
    {0x380A, 0x01}, {0x380B, 0xE0},

    /* 总行列数 2844x1968 -> 精确 15fps (PCLK=28MHz) */
    {0x380C, 0x0B}, {0x380D, 0x1C},
    {0x380E, 0x07}, {0x380F, 0xB0},

    /* ISP Y offset */
    {0x3813, 0x04},

    /* 模拟电路校准 */
    {0x3618, 0x00},
    {0x3612, 0x29},
    {0x3709, 0x52},
    {0x370C, 0x03},

    /* AEC 最大曝光限制 */
    {0x3A02, 0x02}, {0x3A03, 0xE0},
    {0x3A14, 0x02}, {0x3A15, 0xE0},

    /* 系统控制 */
    {0x4004, 0x02},
    {0x3002, 0x1C},
    {0x3006, 0xC3},
    {0x4713, 0x03},
    {0x4407, 0x04},
    {0x460B, 0x37},
    {0x460C, 0x20},
    {0x4837, 0x16},

    /* 数据右移 - CEU 8-bit DVP */
    {0x3824, 0x02},

    /* ISP 功能使能 */
    {0x5001, 0xA3},
    {0x3503, 0x00},

    {REG_END, 0x00}
};

/**
 * VGA 640x480@30fps (基于正点原子 ATK-MC5640 rgb565_cfg,适配瑞萨 RA8P1 CEU)
 */
static const sensor_reg_t s_ov5640_vga_30fps[] =
{
    /* 输出格式 - 适配 CEU YUV422 YUYV */
    {0x501F, 0x00},

    /* PLL - PCLK=56MHz (F407 rgb565 同值) */
    {0x3035, 0x41},
    {0x3036, 0x69},
    {0x3C07, 0x07},

    /* 镜像与翻转 */
    {0x3820, 0x46},
    {0x3821, 0x00},

    /* 子采样 - 2x2 binning (640x480 -> 30fps) */
    {0x3814, 0x31},
    {0x3815, 0x31},

    /* 输入窗口: 2592x1944 全分辨率 */
    {0x3800, 0x00}, {0x3801, 0x00},
    {0x3802, 0x00}, {0x3803, 0x00},
    {0x3804, 0x0A}, {0x3805, 0x3F},
    {0x3806, 0x07}, {0x3807, 0x9F},

    /* 输出分辨率 640x480 */
    {0x3808, 0x02}, {0x3809, 0x80},
    {0x380A, 0x01}, {0x380B, 0xE0},

    /* 总行列数 1528x900 -> 30fps (PCLK=56MHz) */
    {0x380C, 0x05}, {0x380D, 0xF8},
    {0x380E, 0x03}, {0x380F, 0x84},

    /* ISP Y offset */
    {0x3813, 0x04},

    /* 模拟电路校准 */
    {0x3618, 0x00},
    {0x3612, 0x29},
    {0x3709, 0x52},
    {0x370C, 0x03},

    /* AEC 最大曝光限制 (30fps 更短的曝光时间) */
    {0x3A02, 0x01}, {0x3A03, 0x70},
    {0x3A14, 0x01}, {0x3A15, 0x70},

    /* 系统控制 */
    {0x4004, 0x02},
    {0x3002, 0x1C},
    {0x3006, 0xC3},
    {0x4713, 0x03},
    {0x4407, 0x04},
    {0x460B, 0x37},
    {0x460C, 0x20},
    {0x4837, 0x16},

    /* 数据右移 - CEU 8-bit DVP */
    {0x3824, 0x02},

    /* ISP 功能使能 */
    {0x5001, 0xA3},
    {0x3503, 0x00},

    {REG_END, 0x00}
};

/**
 * VGA 640x480@8fps (PCLK 降低, 适配瑞萨 RA8P1 CEU)
 */
static const sensor_reg_t s_ov5640_vga_8fps[] =
{
    /* 输出格式 - 适配 CEU YUV422 YUYV */
    {0x501F, 0x00},

    /* PLL - 降低PCLK到约 26MHz (实测值) */
    {0x3035, 0x21},
    {0x3036, 0x35},
    {0x3C07, 0x07},

    /* 镜像与翻转 */
    {0x3820, 0x46},
    {0x3821, 0x00},

    /* 子采样 - 2x2 binning (640x480) */
    {0x3814, 0x31},
    {0x3815, 0x31},

    /* 输入窗口: 2592x1944 全分辨率 */
    {0x3800, 0x00}, {0x3801, 0x00},
    {0x3802, 0x00}, {0x3803, 0x00},
    {0x3804, 0x0A}, {0x3805, 0x3F},
    {0x3806, 0x07}, {0x3807, 0x9F},

    /* 输出分辨率 640x480 */
    {0x3808, 0x02}, {0x3809, 0x80},
    {0x380A, 0x01}, {0x380B, 0xE0},

    /* 总行列数 2000x1625 -> 精确 8fps (PCLK~26MHz) */
    {0x380C, 0x07}, {0x380D, 0xD0},
    {0x380E, 0x06}, {0x380F, 0x59},

    /* ISP Y offset */
    {0x3813, 0x04},

    /* 模拟电路校准 */
    {0x3618, 0x00},
    {0x3612, 0x29},
    {0x3709, 0x52},
    {0x370C, 0x03},

    /* AEC 最大曝光限制 - 适配8fps */
    {0x3A02, 0x05}, {0x3A03, 0xDC},
    {0x3A14, 0x05}, {0x3A15, 0xDC},

    /* 系统控制 */
    {0x4004, 0x02},
    {0x3002, 0x1C},
    {0x3006, 0xC3},
    {0x4713, 0x03},
    {0x4407, 0x04},
    {0x460B, 0x37},
    {0x460C, 0x20},
    {0x4837, 0x16},

    /* 数据右移 - CEU 8-bit DVP */
    {0x3824, 0x02},

    /* ISP 功能使能 */
    {0x5001, 0xA3},
    {0x3503, 0x00},

    {REG_END, 0x00}
};

/**
 * QVGA 320x240@8fps (4x4 子采样, 适配瑞萨 RA8P1 CEU)
 *
 * 与 VGA 8fps 的区别:
 *   - 子采样: 2x2 binning -> 4x4 (bin+subsample, 0x3814/0x3815: 0x31 -> 0x71)
 *   - 输出窗口: 640x480 -> 320x240
 *   - 帧缓冲仅需 320*240*2 = 153600 bytes (~150KB)
 *   - PCLK ≈ 26MHz, HTS*VTS = 3,250,000 -> 8fps
 *
 * 4x4 子采样路径: 2592x1944 -> 648x486 (subsampled) -> 320x240 (ISP scale/crop)
 */
static const sensor_reg_t s_ov5640_qvga_8fps[] =
{
    /* 输出格式 - 适配 CEU YUV422 YUYV */
    {0x501F, 0x00},

    /* PLL - 降低PCLK到约 26MHz (与VGA 8fps相同) */
    {0x3035, 0x21},
    {0x3036, 0x35},
    {0x3C07, 0x07},

    /* 镜像与翻转 */
    {0x3820, 0x46},
    {0x3821, 0x00},

    /* 子采样 - 4x4 (bin+subsample, 0x71: bit6=bin enable + step=2) */
    {0x3814, 0x71},                  /* X 方向 4x (bin+subsample) */
    {0x3815, 0x71},                  /* Y 方向 4x (bin+subsample) */

    /* 输入窗口: 2592x1944 全分辨率 */
    {0x3800, 0x00}, {0x3801, 0x00},
    {0x3802, 0x00}, {0x3803, 0x00},
    {0x3804, 0x0A}, {0x3805, 0x3F},
    {0x3806, 0x07}, {0x3807, 0x9F},

    /* 输出分辨率 320x240 */
    {0x3808, 0x01}, {0x3809, 0x40},
    {0x380A, 0x00}, {0x380B, 0xF0},

    /* 总行列数 2000x1625 -> 8fps (PCLK~26MHz, 与VGA 8fps相同) */
    {0x380C, 0x07}, {0x380D, 0xD0},
    {0x380E, 0x06}, {0x380F, 0x59},

    /* ISP Y offset */
    {0x3813, 0x04},

    /* 模拟电路校准 */
    {0x3618, 0x00},
    {0x3612, 0x29},
    {0x3709, 0x52},
    {0x370C, 0x03},

    /* AEC 最大曝光限制 - 适配8fps */
    {0x3A02, 0x05}, {0x3A03, 0xDC},
    {0x3A14, 0x05}, {0x3A15, 0xDC},

    /* 系统控制 */
    {0x4004, 0x02},
    {0x3002, 0x1C},
    {0x3006, 0xC3},
    {0x4713, 0x03},
    {0x4407, 0x04},
    {0x460B, 0x37},
    {0x460C, 0x20},
    {0x4837, 0x16},

    /* 数据右移 - CEU 8-bit DVP */
    {0x3824, 0x02},

    /* ISP 功能使能 */
    {0x5001, 0xA3},
    {0x3503, 0x00},

    {REG_END, 0x00}
};

/***********************************************************************************************************************
 * Private function prototypes
 **********************************************************************************************************************/
static fsp_err_t ov5640_write_reg(uint16_t reg, uint8_t val);
static fsp_err_t ov5640_read_reg(uint16_t reg, uint8_t *p_val);
static fsp_err_t ov5640_write_array(const sensor_reg_t *p_regs);
static void      camera_set_power(camera_power_t state);

/**
 * 256x192@15fps (2x2 binning, 适配瑞萨 RA8P1 CEU)
 *
 * 与 320x256 的区别:
 *   - 输出分辨率: 320x256 -> 256x192 (4:3 比例, 适配 YOLOv8-pose 模型输入)
 *   - DVP_H_OUTPUT_SIZE = 256 = 0x0100
 *   - DVP_V_OUTPUT_SIZE = 192 = 0x00C0
 *   - 使用 2x2 binning (与 VGA 相同的 0x3814/0x3815 = 0x31)
 *   - PCLK ≈ 28MHz, 15fps
 *   - 帧缓冲: 256*192*2 = 98304 bytes (~96KB)
 *
 * 2x2 子采样路径: 2592x1944 -> 1296x972 (binning) -> 256x192 (ISP scale/crop)
 */
static const sensor_reg_t s_ov5640_256x192_15fps[] =
{
    /* 输出格式 - 适配 CEU YUV422 YUYV */
    {0x501F, 0x00},

    /* PLL - PCLK=28MHz (PCLK = 24MHz*105/2/2/1 = 28MHz) */
    {0x3035, 0x21},
    {0x3036, 0x69},
    {0x3C07, 0x07},

    /* 镜像与翻转 */
    {0x3820, 0x46},
    {0x3821, 0x00},

    /* 子采样 - 2x2 binning */
    {0x3814, 0x31},
    {0x3815, 0x31},

    /* 输入窗口: 2592x1944 全分辨率 */
    {0x3800, 0x00}, {0x3801, 0x00},
    {0x3802, 0x00}, {0x3803, 0x00},
    {0x3804, 0x0A}, {0x3805, 0x3F},
    {0x3806, 0x07}, {0x3807, 0x9F},

    /* 输出分辨率 256x192 (W=0x0100=256, H=0x00C0=192) */
    {0x3808, 0x01}, {0x3809, 0x00},
    {0x380A, 0x00}, {0x380B, 0xC0},

    /* 总行列数 2844x1238 -> ~15fps
     * 实测 PCLK≈52.8MHz (PLL配置 0x3035=0x21,0x3036=0x69 产生的实际值)
     * 帧率 = PCLK / (HTS×VTS) = 52.8MHz / (2844×1238) ≈ 15.0fps
     * VTS=1238 远大于有效行数192, 安全 */
    {0x380C, 0x0B}, {0x380D, 0x1C},
    {0x380E, 0x04}, {0x380F, 0xD6},

    /* ISP Y offset */
    {0x3813, 0x04},

    /* 模拟电路校准 */
    {0x3618, 0x00},
    {0x3612, 0x29},
    {0x3709, 0x52},
    {0x370C, 0x03},

    /* AEC 最大曝光限制 */
    {0x3A02, 0x02}, {0x3A03, 0xE0},
    {0x3A14, 0x02}, {0x3A15, 0xE0},

    /* 系统控制 */
    {0x4004, 0x02},
    {0x3002, 0x1C},
    {0x3006, 0xC3},
    {0x4713, 0x03},
    {0x4407, 0x04},
    {0x460B, 0x37},
    {0x460C, 0x20},
    {0x4837, 0x16},

    /* 数据右移 - CEU 8-bit DVP */
    {0x3824, 0x02},

    /* ISP 功能使能 */
    {0x5001, 0xA3},
    {0x3503, 0x00},

    {REG_END, 0x00}
};

/***********************************************************************************************************************
 * OV5640 256x192 @ 10fps 寄存器配置
 * 与 15fps 配置唯一差异: VTS=1856 (0x0740) 代替 VTS=1238 (0x04D6)
 * 帧率 = PCLK / (HTS×VTS) = 52.8MHz / (2844×1856) ≈ 10.0fps
 **********************************************************************************************************************/
static const sensor_reg_t s_ov5640_256x192_10fps[] =
{
    /* 输出格式 - 适配 CEU YUV422 YUYV */
    {0x501F, 0x00},

    /* PLL - PCLK=28MHz (PCLK = 24MHz*105/2/2/1 = 28MHz) */
    {0x3035, 0x21},
    {0x3036, 0x69},
    {0x3C07, 0x07},

    /* 镜像与翻转 */
    {0x3820, 0x46},
    {0x3821, 0x00},

    /* 子采样 - 2x2 binning */
    {0x3814, 0x31},
    {0x3815, 0x31},

    /* 输入窗口: 2592x1944 全分辨率 */
    {0x3800, 0x00}, {0x3801, 0x00},
    {0x3802, 0x00}, {0x3803, 0x00},
    {0x3804, 0x0A}, {0x3805, 0x3F},
    {0x3806, 0x07}, {0x3807, 0x9F},

    /* 输出分辨率 256x192 (W=0x0100=256, H=0x00C0=192) */
    {0x3808, 0x01}, {0x3809, 0x00},
    {0x380A, 0x00}, {0x380B, 0xC0},

    /* 总行列数 2844x1856 -> ~10fps
     * 实测 PCLK≈52.8MHz (PLL配置 0x3035=0x21,0x3036=0x69 产生的实际值)
     * 帧率 = PCLK / (HTS×VTS) = 52.8MHz / (2844×1856) ≈ 10.0fps
     * VTS=1856 远大于有效行数192, 安全 */
    {0x380C, 0x0B}, {0x380D, 0x1C},
    {0x380E, 0x07}, {0x380F, 0x40},

    /* ISP Y offset */
    {0x3813, 0x04},

    /* 模拟电路校准 */
    {0x3618, 0x00},
    {0x3612, 0x29},
    {0x3709, 0x52},
    {0x370C, 0x03},

    /* AEC 最大曝光限制 */
    {0x3A02, 0x02}, {0x3A03, 0xE0},
    {0x3A14, 0x02}, {0x3A15, 0xE0},

    /* 系统控制 */
    {0x4004, 0x02},
    {0x3002, 0x1C},
    {0x3006, 0xC3},
    {0x4713, 0x03},
    {0x4407, 0x04},
    {0x460B, 0x37},
    {0x460C, 0x20},
    {0x4837, 0x16},

    /* 数据右移 - CEU 8-bit DVP */
    {0x3824, 0x02},

    /* ISP 功能使能 */
    {0x5001, 0xA3},
    {0x3503, 0x00},

    {REG_END, 0x00}
};

/***********************************************************************************************************************
 * OV5640 256x192 @ 7.5fps 寄存器配置
 * 与 10fps 配置唯一差异: VTS=2476 (0x09AC) 代替 VTS=1856 (0x0740)
 * 帧率 = PCLK / (HTS×VTS) = 52.8MHz / (2844×2476) ≈ 7.5fps
 **********************************************************************************************************************/
static const sensor_reg_t s_ov5640_256x192_7_5fps[] =
{
    /* 输出格式 - 适配 CEU YUV422 YUYV */
    {0x501F, 0x00},

    /* PLL - PCLK=28MHz (PCLK = 24MHz*105/2/2/1 = 28MHz) */
    {0x3035, 0x21},
    {0x3036, 0x69},
    {0x3C07, 0x07},

    /* 镜像与翻转 */
    {0x3820, 0x46},
    {0x3821, 0x00},

    /* 子采样 - 2x2 binning */
    {0x3814, 0x31},
    {0x3815, 0x31},

    /* 输入窗口: 2592x1944 全分辨率 */
    {0x3800, 0x00}, {0x3801, 0x00},
    {0x3802, 0x00}, {0x3803, 0x00},
    {0x3804, 0x0A}, {0x3805, 0x3F},
    {0x3806, 0x07}, {0x3807, 0x9F},

    /* 输出分辨率 256x192 (W=0x0100=256, H=0x00C0=192) */
    {0x3808, 0x01}, {0x3809, 0x00},
    {0x380A, 0x00}, {0x380B, 0xC0},

    /* 总行列数 2844x2476 -> ~7.5fps
     * 实测 PCLK≈52.8MHz (PLL配置 0x3035=0x21,0x3036=0x69 产生的实际值)
     * 帧率 = PCLK / (HTS×VTS) = 52.8MHz / (2844×2476) ≈ 7.5fps
     * VTS=2476 远大于有效行数192, 安全 */
    {0x380C, 0x0B}, {0x380D, 0x1C},
    {0x380E, 0x09}, {0x380F, 0xAC},

    /* ISP Y offset */
    {0x3813, 0x04},

    /* 模拟电路校准 */
    {0x3618, 0x00},
    {0x3612, 0x29},
    {0x3709, 0x52},
    {0x370C, 0x03},

    /* AEC 最大曝光限制 */
    {0x3A02, 0x02}, {0x3A03, 0xE0},
    {0x3A14, 0x02}, {0x3A15, 0xE0},

    /* 系统控制 */
    {0x4004, 0x02},
    {0x3002, 0x1C},
    {0x3006, 0xC3},
    {0x4713, 0x03},
    {0x4407, 0x04},
    {0x460B, 0x37},
    {0x460C, 0x20},
    {0x4837, 0x16},

    /* 数据右移 - CEU 8-bit DVP */
    {0x3824, 0x02},

    /* ISP 功能使能 */
    {0x5001, 0xA3},
    {0x3503, 0x00},

    {REG_END, 0x00}
};

/***********************************************************************************************************************
 * I2C 回调函数 (注册到FSP g_i2c_master0)
 **********************************************************************************************************************/
void g_i2c_master0_callback(i2c_master_callback_args_t *p_args)
{
    if (NULL != p_args)
    {
        s_i2c_event = p_args->event;
    }
}

/***********************************************************************************************************************
 * Private Functions
 **********************************************************************************************************************/

static fsp_err_t i2c_wait_event(i2c_master_event_t event)
{
    uint32_t timeout = CAM_I2C_TIMEOUT_COUNT;

    while (event != s_i2c_event)
    {
        if (I2C_MASTER_EVENT_ABORTED == s_i2c_event)
        {
            return FSP_ERR_TRANSFER_ABORTED;
        }

        if (0U == timeout)
        {
            return FSP_ERR_TIMEOUT;
        }

        timeout--;
        R_BSP_SoftwareDelay(CAM_I2C_TIMEOUT_UNIT_US, BSP_DELAY_UNITS_MICROSECONDS);
    }

    return FSP_SUCCESS;
}

static fsp_err_t ov5640_write_reg(uint16_t reg, uint8_t val)
{
    fsp_err_t err;
    uint8_t   buf[3];

    buf[0] = (uint8_t)((reg >> 8) & 0xFF);
    buf[1] = (uint8_t)(reg & 0xFF);
    buf[2] = val;

    s_i2c_event = (i2c_master_event_t)0;
    err = R_IIC_MASTER_Write(&g_i2c_master0_ctrl, buf, 3U, false);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    return i2c_wait_event(I2C_MASTER_EVENT_TX_COMPLETE);
}

static fsp_err_t ov5640_read_reg(uint16_t reg, uint8_t *p_val)
{
    fsp_err_t err;
    uint8_t   buf[2];

    buf[0] = (uint8_t)((reg >> 8) & 0xFF);
    buf[1] = (uint8_t)(reg & 0xFF);

    s_i2c_event = (i2c_master_event_t)0;
    err = R_IIC_MASTER_Write(&g_i2c_master0_ctrl, buf, 2U, true);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = i2c_wait_event(I2C_MASTER_EVENT_TX_COMPLETE);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    s_i2c_event = (i2c_master_event_t)0;
    err = R_IIC_MASTER_Read(&g_i2c_master0_ctrl, p_val, 1U, false);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    return i2c_wait_event(I2C_MASTER_EVENT_RX_COMPLETE);
}

static fsp_err_t ov5640_write_array(const sensor_reg_t *p_regs)
{
    fsp_err_t err = FSP_SUCCESS;

    while (REG_END != p_regs->reg)
    {
        if (REG_DELAY == p_regs->reg)
        {
            R_BSP_SoftwareDelay(p_regs->val, BSP_DELAY_UNITS_MILLISECONDS);
        }
        else
        {
            err = ov5640_write_reg(p_regs->reg, p_regs->val);
            if (FSP_SUCCESS != err)
            {
                return err;
            }
        }
        p_regs++;
    }

    return FSP_SUCCESS;
}

static void camera_set_power(camera_power_t state)
{
    R_BSP_PinAccessEnable();

    if (CAM_POWER_ON == state)
    {
        R_BSP_PinWrite(PIN_CAM_PWDN, BSP_IO_LEVEL_LOW);
    }
    else
    {
        R_BSP_PinWrite(PIN_CAM_PWDN, BSP_IO_LEVEL_HIGH);
    }

    R_BSP_SoftwareDelay(CAM_PWDN_DELAY_MS, BSP_DELAY_UNITS_MILLISECONDS);
    R_BSP_PinAccessDisable();
}

/***********************************************************************************************************************
 * Public Functions
 **********************************************************************************************************************/

fsp_err_t camera_read_id(uint16_t *p_id)
{
    fsp_err_t err;
    uint8_t   id_h = 0, id_l = 0;

    err = ov5640_read_reg(OV5640_REG_CHIP_ID_HIGH, &id_h);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = ov5640_read_reg(OV5640_REG_CHIP_ID_LOW, &id_l);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    *p_id = (uint16_t)(((uint32_t)id_h << 8) | id_l);

    if ((OV5640_CHIP_ID_HIGH != id_h) || (OV5640_CHIP_ID_LOW != id_l))
    {
        return FSP_ERR_NOT_FOUND;
    }

    return FSP_SUCCESS;
}

fsp_err_t camera_open(void)
{
    fsp_err_t err;
    uint16_t  chip_id = 0;

    R_BSP_PinAccessEnable();

    /* 正点原子官方复位时序: RST低 -> PWDN低 -> RST高 */
    R_BSP_PinWrite(PIN_CAM_RST,  BSP_IO_LEVEL_LOW);   /* RST低 */
    R_BSP_PinWrite(PIN_CAM_PWDN, BSP_IO_LEVEL_HIGH);  /* PWDN高=待机 */
    R_BSP_SoftwareDelay(CAM_RESET_DELAY_MS, BSP_DELAY_UNITS_MILLISECONDS);

    R_BSP_PinWrite(PIN_CAM_PWDN, BSP_IO_LEVEL_LOW);   /* PWDN低=上电 */
    R_BSP_SoftwareDelay(CAM_PWDN_DELAY_MS, BSP_DELAY_UNITS_MILLISECONDS);

    R_BSP_PinWrite(PIN_CAM_RST, BSP_IO_LEVEL_HIGH);   /* RST高=退出复位 */
    R_BSP_PinAccessDisable();

    /* 等待传感器I2C就绪 */
    R_BSP_SoftwareDelay(CAM_INIT_DELAY_MS, BSP_DELAY_UNITS_MILLISECONDS);

    /* 验证芯片ID */
    err = camera_read_id(&chip_id);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    /* 写入核心初始化寄存器 */
    err = ov5640_write_array(s_ov5640_init_regs);
    if (FSP_SUCCESS != err)
    {
        return err;
    }
    return FSP_SUCCESS;
}

fsp_err_t camera_wakeup(void)
{
    fsp_err_t err = ov5640_write_reg(OV5640_REG_SYSTEM_CTRL, OV5640_SYSTEM_NORMAL);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    R_BSP_SoftwareDelay(CAM_WAKEUP_DELAY_MS, BSP_DELAY_UNITS_MILLISECONDS);
    LOG_INFO("OV5640 wakeup completed");
    return FSP_SUCCESS;
}

fsp_err_t camera_power_down(void)
{
    return ov5640_write_reg(OV5640_REG_SYSTEM_CTRL, OV5640_SYSTEM_POWER_DOWN);
}

fsp_err_t camera_flash_on(void)
{
    fsp_err_t err;

    err = ov5640_write_reg(0x3016, 0x02);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = ov5640_write_reg(0x301C, 0x02);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = ov5640_write_reg(0x3019, 0x02);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    LOG_INFO("Camera flash on");
    return FSP_SUCCESS;
}

fsp_err_t camera_flash_off(void)
{
    fsp_err_t err;

    err = ov5640_write_reg(0x3016, 0x02);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = ov5640_write_reg(0x301C, 0x02);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    err = ov5640_write_reg(0x3019, 0x00);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    LOG_INFO("Camera flash off");
    return FSP_SUCCESS;
}

fsp_err_t camera_set_vga_30fps(void)
{
    fsp_err_t err;

    err = camera_power_down();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    R_BSP_SoftwareDelay(2, BSP_DELAY_UNITS_MILLISECONDS);
    err = ov5640_write_array(s_ov5640_vga_30fps);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    LOG_INFO("Resolution set: VGA 640x480@30fps");
    return FSP_SUCCESS;
}

fsp_err_t camera_set_vga_15fps(void)
{
    fsp_err_t err;

    err = camera_power_down();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    R_BSP_SoftwareDelay(2, BSP_DELAY_UNITS_MILLISECONDS);
    err = ov5640_write_array(s_ov5640_vga_15fps);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    LOG_INFO("Resolution set: VGA 640x480@15fps");
    return FSP_SUCCESS;
}

fsp_err_t camera_set_vga_8fps(void)
{
    fsp_err_t err;

    err = camera_power_down();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    R_BSP_SoftwareDelay(2, BSP_DELAY_UNITS_MILLISECONDS);
    err = ov5640_write_array(s_ov5640_vga_8fps);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    LOG_INFO("Resolution set: VGA 640x480@8fps (PCLK~26MHz)");
    return FSP_SUCCESS;
}

fsp_err_t camera_set_qvga_8fps(void)
{
    fsp_err_t err;

    err = camera_power_down();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    R_BSP_SoftwareDelay(2, BSP_DELAY_UNITS_MILLISECONDS);
    err = ov5640_write_array(s_ov5640_qvga_8fps);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    LOG_INFO("Resolution set: QVGA 320x240@8fps (PCLK~26MHz)");
    return FSP_SUCCESS;
}

fsp_err_t camera_set_256x192_15fps(void)
{
    fsp_err_t err;

    err = camera_power_down();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    R_BSP_SoftwareDelay(2, BSP_DELAY_UNITS_MILLISECONDS);
    err = ov5640_write_array(s_ov5640_256x192_15fps);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    LOG_INFO("Resolution set: 256x192@15fps (PCLK~28MHz)");
    return FSP_SUCCESS;
}

fsp_err_t camera_set_256x192_10fps(void)
{
    fsp_err_t err;

    err = camera_power_down();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    R_BSP_SoftwareDelay(2, BSP_DELAY_UNITS_MILLISECONDS);
    err = ov5640_write_array(s_ov5640_256x192_10fps);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    LOG_INFO("Resolution set: 256x192@10fps (PCLK~52.8MHz)");
    return FSP_SUCCESS;
}

fsp_err_t camera_set_256x192_7_5fps(void)
{
    fsp_err_t err;

    err = camera_power_down();
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    R_BSP_SoftwareDelay(2, BSP_DELAY_UNITS_MILLISECONDS);
    err = ov5640_write_array(s_ov5640_256x192_7_5fps);
    if (FSP_SUCCESS != err)
    {
        return err;
    }

    LOG_INFO("Resolution set: 256x192@7.5fps (PCLK~52.8MHz)");
    return FSP_SUCCESS;
}

fsp_err_t camera_set_wvga_30fps(void)
{
    LOG_WARN("WVGA 30fps not implemented yet");
    return FSP_ERR_UNSUPPORTED;
}

fsp_err_t camera_set_wvga_15fps(void)
{
    LOG_WARN("WVGA 15fps not implemented yet");
    return FSP_ERR_UNSUPPORTED;
}

fsp_err_t camera_set_sxga_7fps(void)
{
    LOG_WARN("SXGA 7fps not implemented yet");
    return FSP_ERR_UNSUPPORTED;
}

fsp_err_t camera_close(void)
{
    camera_set_power(CAM_POWER_OFF);
    return FSP_SUCCESS;
}


