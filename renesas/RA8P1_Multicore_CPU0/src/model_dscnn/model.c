/*
 * This file is developed by EdgeCortix Inc. to be used with certain Renesas Electronics Hardware only.
 *
 * Copyright © 2025 EdgeCortix Inc. Licensed to Renesas Electronics Corporation with the
 * right to sublicense under the Apache License, Version 2.0.
 *
 * This file also includes source code originally developed by the Renesas Electronics Corporation.
 * The Renesas disclaimer below applies to any Renesas-originated portions for usage of the code.
 *
 * The Renesas Electronics Corporation
 * DISCLAIMER
 * This software is supplied by Renesas Electronics Corporation and is only intended for use with Renesas products. No
 * other uses are authorized. This software is owned by Renesas Electronics Corporation and is protected under all
 * applicable laws, including copyright laws.
 * THIS SOFTWARE IS PROVIDED 'AS IS' AND RENESAS MAKES NO WARRANTIES REGARDING
 * THIS SOFTWARE, WHETHER EXPRESS, IMPLIED OR STATUTORY, INCLUDING BUT NOT LIMITED TO WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NON-INFRINGEMENT. ALL SUCH WARRANTIES ARE EXPRESSLY DISCLAIMED. TO THE MAXIMUM
 * EXTENT PERMITTED NOT PROHIBITED BY LAW, NEITHER RENESAS ELECTRONICS CORPORATION NOR ANY OF ITS AFFILIATED COMPANIES
 * SHALL BE LIABLE FOR ANY DIRECT, INDIRECT, SPECIAL, INCIDENTAL OR CONSEQUENTIAL DAMAGES FOR ANY REASON RELATED TO THIS
 * SOFTWARE, EVEN IF RENESAS OR ITS AFFILIATES HAVE BEEN ADVISED OF THE POSSIBILITY OF SUCH DAMAGES.
 * Renesas reserves the right, without notice, to make changes to this software and to discontinue the availability of
 * this software. By using this software, you agree to the additional terms and conditions found by accessing the
 * following link:
 * http://www.renesas.com/disclaimer
 *
 * Changed from original python code to C source code.
 * Copyright (C) 2017 Renesas Electronics Corporation. All rights reserved.
 *
 * This file also includes source codes originally developed by the TensorFlow Authors which were distributed under the following conditions.
 *
 * The TensorFlow Authors
 * Copyright 2023 The Apache Software Foundation
 *
 * This product includes software developed at
 * The Apache Software Foundation (http://www.apache.org/).
 *
 * Licensed under the Apache License, Version 2.0 (the License); you may
 * not use this file except in compliance with the License. You may obtain a copy of the License at
 *
 * www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an AS IS BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>

#include "model.h"

// CPU compute declarations
#include "sub_0000_invoke.h"

// Buffers for CPU units
int8_t buf_serving_default_keras_tensor_0_dscnn[3920];

// Arenas for CPU units

// Model input pointers
int8_t *GetModelInputPtr_serving_default_keras_tensor_0_dscnn()
{
  return (int8_t *)(sub_0000_arena_dscnn + sub_0000_address_serving_default_keras_tensor_0_dscnn);
}

// Model output pointers
int8_t *GetModelOutputPtr_StatefulPartitionedCall_1_0_70044_dscnn()
{
  return (int8_t *)(sub_0000_arena_dscnn + sub_0000_address_StatefulPartitionedCall_1_0_70044_dscnn);
}

void RunModel_dscnn(bool clean_outputs)
{
  // Buffers for NPU units
  int8_t *buf_StatefulPartitionedCall_1_0_70044_dscnn = (int8_t *)(sub_0000_arena_dscnn + sub_0000_address_StatefulPartitionedCall_1_0_70044_dscnn);

  // NPU Unit
  sub_0000_invoke_dscnn(clean_outputs);
}

/* ============================================================ */
/* DSCNN 音频分类运行实现                                         */
/* ============================================================ */

#include "Hardware/inmp441_i2s.h"
#include "Software/logging.h"
#include "Hardware/SysTick.h"
#include "hal_data.h"

/* 类别名称 (来自 json/quantization_params.json) */
const char *const dscnn_class_names[DSCNN_NUM_CLASSES] = {
    "alarm", "break", "guandeng", "help", "kaideng", "silence", "unknown"};

extern uint8_t g_ipc1_buzzer_on_flag_2;

void DSCNN_Run_Init(void)
{
  /* 模型数据已在片内 Flash, 无需从 W25Q256 加载 */

  /* 打开 NPU (Ethos-U), 两个模型共享同一 NPU 硬件 */
  fsp_err_t err = RM_ETHOSU_Open(&g_rm_ethosu0_ctrl, &g_rm_ethosu0_cfg);
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("RM_ETHOSU_Open failed: 0x%08X", (unsigned int)err);
  }

  LOG_INFO("DSCNN Model Init Done (Flash+RAM, arena=%u bytes)",
           (unsigned int)kArenaSize_sub_0000_dscnn);
}

extern uint8_t g_sg90_sound_ctrl_active;

int8_t DSCNN_Run_Loop(DSCNN_Result_t *result)
{
  /* 检查音频特征数据是否就绪 (5Hz, 200ms) */
  if (!i2s_audio_data_get_feature_1_flag())
  {
    return 0; /* 数据未就绪, 非阻塞返回 */
  }

  uint32_t t_start = SysTick_GetMsCounter();

  /* Step 1: 拷贝 g_feature_1 (int8) -> 模型输入缓冲区 */
  int8_t *model_input = GetModelInputPtr_serving_default_keras_tensor_0_dscnn();
  memcpy(model_input, g_feature_1, DSCNN_INPUT_SIZE);
  uint32_t t_copy = SysTick_GetMsCounter() - t_start;

  /* Step 2: NPU 推理 */
  uint32_t t_run_start = SysTick_GetMsCounter();
  RunModel_dscnn(true);
  uint32_t t_run = SysTick_GetMsCounter() - t_run_start;

  /* Step 3: 读取输出 (int8[7]) 并反量化为概率 */
  uint32_t t_post_start = SysTick_GetMsCounter();
  int8_t *model_output = GetModelOutputPtr_StatefulPartitionedCall_1_0_70044_dscnn();

  if (result != NULL)
  {
    /* 反量化: float = (int8 - zero_point) * scale
     * 模型输出已是 softmax 概率, 无需再次 softmax */
    float max_val = -1e30f;
    int max_idx = 0;

    for (int i = 0; i < DSCNN_NUM_CLASSES; i++)
    {
      float val = ((float)model_output[i] - (float)DSCNN_OUTPUT_ZERO_POINT) * DSCNN_OUTPUT_SCALE;
      result->probs[i] = val;
      if (val > max_val)
      {
        max_val = val;
        max_idx = i;
      }
    }

    result->top_class = max_idx;
    result->top_prob = result->probs[max_idx];

    uint32_t t_post = SysTick_GetMsCounter() - t_post_start;
    uint32_t t_total = SysTick_GetMsCounter() - t_start;

    LOG_INFO("[DSCNN] %s (%.1f%%)  copy=%lums run=%lums post=%lums total=%lums  [%d %d %d %d %d %d %d]",
             dscnn_class_names[result->top_class],
             (double)(result->top_prob * 100.0f),
             (unsigned long)t_copy, (unsigned long)t_run,
             (unsigned long)t_post, (unsigned long)t_total,
             (int)model_output[0], (int)model_output[1], (int)model_output[2],
             (int)model_output[3], (int)model_output[4], (int)model_output[5],
             (int)model_output[6]);
    static int8_t g_ipc1_buzzer_on_flag_2_count = 0;
    if (g_ipc1_buzzer_on_flag_2_count > 0)
    {
      g_ipc1_buzzer_on_flag_2_count--;
      return 0;
    }
    if (g_ipc1_buzzer_on_flag_2)
    {
      g_ipc1_buzzer_on_flag_2 = 0;
      g_ipc1_buzzer_on_flag_2_count = 8;
      return 0;
    }
    static uint8_t last_class = 0;
    static uint8_t last_last_class = 0;
    static uint8_t last_last_last_class = 0;
    static uint8_t last_last_last_last_class = 0;
    static int32_t count = 0;
    if (count == 0)
    {
      if ((result->top_class == 0) && result->top_prob > 0.75)
      {
        // LOG_INFO("alarm");
        count = 2;
        R_IPC_MessageSend(&g_ipc0_ctrl, IPC_EVENT_alarm);
      }
      if ((result->top_class == 3) && result->top_prob > 0.85)
      {
        if (last_class == 3 && last_last_class == 3 && last_last_last_class == 3 && last_last_last_last_class == 3)
        {
          // LOG_INFO("help");
          // count = 2;
          R_IPC_MessageSend(&g_ipc0_ctrl, IPC_EVENT_help);
        }
      }

      else if (result->top_class == 1 && !g_sg90_sound_ctrl_active && result->top_prob >= 0.75)
      {
        // LOG_INFO("break");
        count = 2;
        R_IPC_MessageSend(&g_ipc0_ctrl, IPC_EVENT_break);
      }
      else if (result->top_class == 2 && result->top_prob >= 0.70)
      {
        // LOG_INFO("guandeng");
        count = 2;
        R_IPC_MessageSend(&g_ipc0_ctrl, IPC_EVENT_guandeng);
      }
      else if (result->top_class == 4 && result->top_prob >= 0.85)
      {
        // LOG_INFO("kaideng");
        count = 2;
        // if (last_class == 4)
        // {
        R_IPC_MessageSend(&g_ipc0_ctrl, IPC_EVENT_kaideng);
        // }
      }
    }
    else if (count > 0)
    {
      count--;
    }
    if (result->top_prob > 0.8)
    {
      last_class = result->top_class;
      last_last_class = last_class;
      last_last_last_class = last_last_class;
      last_last_last_last_class = last_last_last_class;
    }
  }

  return 1; /* 执行了推理 */
}
