#ifndef CAMERA_SENSOR_H
#define CAMERA_SENSOR_H

#include "hal_data.h"
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include "../Software/logging.h"


/***********************************************************************************************************************
 * Macro Definitions
 **********************************************************************************************************************/

/* OV5640 I2C slave address (7-bit) */
#define OV5640_I2C_SLAVE_ADDR           (0x3C)  /* SCCB address when SADDR=0 */

/* OV5640 Chip ID registers and expected values */
#define OV5640_REG_CHIP_ID_HIGH         (0x300A)
#define OV5640_REG_CHIP_ID_LOW          (0x300B)
#define OV5640_CHIP_ID_HIGH             (0x56)
#define OV5640_CHIP_ID_LOW              (0x40)

/* OV5640 System control register */
#define OV5640_REG_SYSTEM_CTRL          (0x3008)
#define OV5640_SYSTEM_RESET             (0x82)  /* Bit7=1: software reset */
#define OV5640_SYSTEM_POWER_DOWN        (0x42)  /* Bit6=1: power down */
#define OV5640_SYSTEM_NORMAL            (0x02)  /* Normal operation (wake up) */

/* GPIO Pin Definitions */
#define PIN_CAM_PWDN                    (BSP_IO_PORT_01_PIN_09)  /* P710: PWDN, 高=掉电, 低=正常 */
#define PIN_CAM_RST                     (BSP_IO_PORT_07_PIN_09)  /* P109: RST,  低=复位, 高=正常 */

/* Timeout and delay settings */
#define CAM_I2C_TIMEOUT_UNIT_US         (10U)
#define CAM_I2C_TIMEOUT_COUNT           (255U)
#define CAM_RESET_DELAY_MS              (20U)
#define CAM_INIT_DELAY_MS               (50U)
#define CAM_PWDN_DELAY_MS               (5U)
#define CAM_WAKEUP_DELAY_MS             (100U)

/* Register array terminator */
#define REG_END                         (0xFFFF)
#define REG_DELAY                       (0xAAAA)  /* val字段表示延时ms */

/* Image resolution definitions */
#define VGA_WIDTH                       (640U)
#define VGA_HEIGHT                      (480U)
#define SXGA_WIDTH                      (1280U)
#define SXGA_HEIGHT                     (960U)
#define WVGA_WIDTH                      (800U)
#define WVGA_HEIGHT                     (480U)
#define QVGA_WIDTH                      (320U)
#define QVGA_HEIGHT                     (240U)
#define CUSTOM_256x192_WIDTH            (256U)
#define CUSTOM_256x192_HEIGHT           (192U)

/* Current active resolution - 与CEU配置严格匹配 */
#define CAMERA_CAPTURE_WIDTH            (CUSTOM_256x192_WIDTH)
#define CAMERA_CAPTURE_HEIGHT           (CUSTOM_256x192_HEIGHT)
#define CAMERA_BYTES_PER_PIXEL          (2U)    /* YUV422: 2 bytes per pixel */

/* Camera power state */
typedef enum
{
    CAM_POWER_ON  = 0,  /* PWDN = Low  → 正常工作 */
    CAM_POWER_OFF = 1,  /* PWDN = High → 掉电模式 */
} camera_power_t;

/* Register address-value pair */
typedef struct
{
    uint16_t reg;
    uint8_t  val;
} sensor_reg_t;

/***********************************************************************************************************************
 * Function Declarations
 **********************************************************************************************************************/
fsp_err_t camera_open(void);
fsp_err_t camera_close(void);
fsp_err_t camera_set_vga_30fps(void);
fsp_err_t camera_set_vga_15fps(void);
fsp_err_t camera_set_vga_8fps(void);
fsp_err_t camera_set_qvga_8fps(void);
fsp_err_t camera_set_256x192_15fps(void);
fsp_err_t camera_set_256x192_10fps(void);
fsp_err_t camera_set_256x192_7_5fps(void);
fsp_err_t camera_set_wvga_30fps(void);
fsp_err_t camera_set_wvga_15fps(void);
fsp_err_t camera_set_sxga_7fps(void);
fsp_err_t camera_read_id(uint16_t *p_id);
fsp_err_t camera_wakeup(void);
fsp_err_t camera_power_down(void);
fsp_err_t camera_flash_on(void);
fsp_err_t camera_flash_off(void);
fsp_err_t camera_init_main(void);

/* I2C callback - 需在FSP中配置为g_i2c_master0的回调 */
// void g_i2c_master0_callback(i2c_master_callback_args_t *p_args);

#endif /* CAMERA_SENSOR_H_ */
