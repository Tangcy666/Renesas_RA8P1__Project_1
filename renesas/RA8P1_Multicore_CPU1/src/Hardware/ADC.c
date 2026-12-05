#include "ADC.h"
#include <stdio.h>

// ADC软件触发采样超时计数（防止异常时死等）
#define ADC_READ_TIMEOUT 100000U

void ADC_Init(void)
{
  adc_status_t status;

  // 打开ADC模块
  if (R_ADC_B_Open(&g_adc0_ctrl, &g_adc0_cfg) != FSP_SUCCESS)
  {
    LOG_INFO("Error: ADC Open failed");
    return;
  }

  // 配置ADC扫描通道
  if (R_ADC_B_ScanCfg(&g_adc0_ctrl, &g_adc0_scan_cfg) != FSP_SUCCESS)
  {
    LOG_INFO("Error: ADC Scan Config failed");
    return;
  }

  // 校准ADC（非阻塞，需要等待完成）
  R_ADC_B_Calibrate(&g_adc0_ctrl, (void *)0x00);

  // 轮询等待校准完成
  uint32_t timeout = 0;
  do
  {
    R_ADC_B_StatusGet(&g_adc0_ctrl, &status);
    if (++timeout > ADC_READ_TIMEOUT)
    {
      LOG_INFO("Error: ADC Calibration timeout");
      return;
    }
  } while (status.state == ADC_STATE_CALIBRATION_IN_PROGRESS);
}

uint16_t ADC_Read(adc_channel_t channel)
{
  adc_status_t status;
  uint32_t timeout = 0;
  uint16_t value = 0;
  fsp_err_t err;

  // 软件触发一次ADC扫描
  R_ADC_B_ScanStart(&g_adc0_ctrl);

  // 轮询等待扫描完成
  do
  {
    R_ADC_B_StatusGet(&g_adc0_ctrl, &status);
    if (++timeout > ADC_READ_TIMEOUT)
    {
      LOG_INFO("Error: ADC Read timeout");
      return 0;
    }
  } while (status.state == ADC_STATE_SCAN_IN_PROGRESS);

  // 读取转换结果
  // 注：FSP_ERR_INVALID_DATA表示ADDR_ERR位置位，数据精度可能受限，但数据仍然可用
  err = R_ADC_B_Read(&g_adc0_ctrl, channel, &value);
  if (err != FSP_SUCCESS && err != FSP_ERR_INVALID_DATA)
  {
    LOG_INFO("Error: ADC Read failed, ch=%d, err=%d", channel, (int)err);
    return 0;
  }

  return value;
}

uint16_t ADC_ReadAverage(adc_channel_t channel, uint8_t count)
{
  if (count == 0)
  {
    count = 1;
  }

  uint32_t sum = 0;
  for (uint8_t i = 0; i < count; i++)
  {
    sum += ADC_Read(channel);
  }

  return (uint16_t)(sum / count);
}

// ADC回调函数
void g_adc0_callback(adc_callback_args_t *p_args)
{
  (void)p_args;
}
