#include "KEY.h"

/*******************************************************************************************************************
 * @brief  读取PA07引脚电平
 * @retval BSP_IO_LEVEL_HIGH - 高电平, BSP_IO_LEVEL_LOW - 低电平
 ******************************************************************************************************************/
int8_t KEY_ReadPA07(void)
{
  bsp_io_level_t level;
  R_IOPORT_PinRead(&g_ioport_ctrl, BSP_IO_PORT_10_PIN_07, &level);
  if (level == BSP_IO_LEVEL_HIGH)
  {
    return 1;
  }
  else if (level == BSP_IO_LEVEL_LOW)
  {
    return 0;
  }
}
