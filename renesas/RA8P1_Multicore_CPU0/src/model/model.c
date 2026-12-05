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
 * not use this file except in compliance with the License.
 * You may obtain a copy of the License at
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
#include "sub_0000_model_data.h"
#include "sub_0000_command_stream.h"
#include "sub_0002_model_data.h"
#include "sub_0002_command_stream.h"
#include "../Hardware/W25Q256.h"
#include "../Hardware/ST7735S.h"
#include "../Hardware/camera_sensor.h"
#include "../Hardware/ceu_app.h"
#include "../Hardware/SysTick.h"
#include "../Hardware/sg90.h"
#include "../Software/logging.h"
#include "../Software/shared_data.h"
#include "hal_data.h"
#include "string.h"
#include "arm_math.h" /* CMSIS-DSP */

// CPU compute declarations
#include "sub_0000_invoke.h"
#include "compute_sub_0001.h"
#include "sub_0002_invoke.h"
#include "ethosu_driver.h"
#include "common_data.h"

// Buffers for CPU units (placed in SDRAM)
/* dfl_3 张量大小: 64512 (= 1008 anchors × 64), 来自 sub_0000_invoke.c output_tensor_0 */
__attribute__((section(".sdram_noinit")))
int8_t buf_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_ultralytics_nn_modules_block_DFL_dfl_3_70489[64512];

// Arenas for CPU units
__attribute__((section(".sdram_noinit")))
uint8_t compute_arena_sub_0001[kBufferSize_sub_0001];

// Model input pointers
int8_t *GetModelInputPtr_serving_default_args_0()
{
  return (int8_t *)(sub_0000_arena + sub_0000_address_serving_default_args_0);
}

// Model output pointers
int8_t *GetModelOutputPtr_serving_default_output_0_output_70517()
{
  return (int8_t *)(sub_0002_arena + sub_0002_address_serving_default_output_0_output_70517);
}

/* 多人跌倒检测: 支持3个独立状态机实例 (对应概率最高的3人) */
#define FALL_DETECTOR_COUNT (3)

/* 前向声明: 多人目标匹配 (定义在跌倒检测实现区) */
static void fall_match_detections(const Detection_t *dets, int n_det, int match[FALL_DETECTOR_COUNT]);

/* ============================================================ */
/* 模型输入量化参数 (由用户提供)                                  */
/*   Shape:      [1, 192, 256, 3]  NHWC  (H=192, W=256)         */
/*   Dtype:      int8                                            */
/*   scale:      0.00389302                                      */
/*   zero_point: -128                                            */
/*                                                               */
/* 量化公式:                                                     */
/*   q = round((rgb/255) / scale) + zero_point                   */
/*     = round(rgb / (255 * scale)) - 128                        */
/*     = round(rgb / 0.99277010...) - 128                        */
/*     ≈ round(rgb * 1.0072785) - 128                            */
/*                                                               */
/* 定点实现 (Q16):                                               */
/*   1.0072785 * 65536 = 66010.0  -> 66010                       */
/*   q = (rgb * 66010 + 32768) >> 16 - 128                       */
/*   其中 +32768 用于四舍五入 (即 +0.5 in Q16)                    */
/* ============================================================ */
#define MODEL_INPUT_HEIGHT (192U)
#define MODEL_INPUT_WIDTH (256U)
#define MODEL_INPUT_CHANNELS (3U)
#define MODEL_INPUT_SIZE (MODEL_INPUT_HEIGHT * MODEL_INPUT_WIDTH * MODEL_INPUT_CHANNELS)
#define MODEL_INPUT_ZERO_POINT (-128)
#define MODEL_INPUT_SCALE (0.00389302f)    /* 量化 scale */
#define MODEL_INPUT_INV_SCALE_Q16 (66010)  /* round(1/(255*scale) * 65536) */
#define MODEL_INPUT_ROUND_BIAS_Q16 (32768) /* 0.5 in Q16, 用于四舍五入 */

/**
 * @brief  摄像头 RGB888 数据预处理为模型 int8 输入
 * @param  rgb888  摄像头 RGB888 缓冲区 (NHWC: HxWxC, uint8, 行序从上到下)
 * @param  width   图像宽度(像素)
 * @param  height  图像高度(行数)
 * @return 0-成功, -1-失败
 * @note   模型输入: NHWC int8 [1, 192, 256, 3]
 *         摄像头输出 256x192 已匹配模型尺寸, 无需 resize
 *         量化: q = round(rgb/255/scale) + (-128), 饱和到 [-128, 127]
 *         采用 Q16 定点实现, 避免浮点开销
 */
int Model_PreprocessFromRGB888(const uint8_t *rgb888, uint32_t width, uint32_t height)
{
  if (rgb888 == NULL)
  {
    LOG_ERROR("Preprocess input NULL");
    return -1;
  }

  if (width != MODEL_INPUT_WIDTH || height != MODEL_INPUT_HEIGHT)
  {
    LOG_ERROR("Image size %lux%lu != model input %ux%u",
              (unsigned long)width, (unsigned long)height,
              (unsigned int)MODEL_INPUT_WIDTH, (unsigned int)MODEL_INPUT_HEIGHT);
    return -1;
  }

  int8_t *model_input = GetModelInputPtr_serving_default_args_0();
  uint32_t total = MODEL_INPUT_SIZE;

  /* 定点预处理: q = (rgb * 65921 + 32768) >> 16 - 128, 饱和到 [-128, 127]
   * 注意: C 中 >> 优先级高于 +, 必须用括号分隔 (>>16) 与 (+zp) */
  for (uint32_t i = 0; i < total; i++)
  {
    int32_t v = (((int32_t)rgb888[i] * MODEL_INPUT_INV_SCALE_Q16 + MODEL_INPUT_ROUND_BIAS_Q16) >> 16) + MODEL_INPUT_ZERO_POINT;
    if (v < -128)
      v = -128;
    if (v > 127)
      v = 127;
    model_input[i] = (int8_t)v;
  }

  // LOG_INFO("Preprocess done: %lu bytes RGB888 -> int8 (scale=%.10g, zp=%d)",
  //          (unsigned long)total, MODEL_INPUT_SCALE, MODEL_INPUT_ZERO_POINT);
  return 0;
}

void RunModel(bool clean_outputs)
{
  // Buffers for NPU units
  int8_t *buf_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_40_quantized_70515 = (int8_t *)(sub_0000_arena + sub_0000_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_40_quantized_70515);
  int8_t *buf_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_45_70507 = (int8_t *)(sub_0000_arena + sub_0000_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_45_70507);
  int8_t *buf_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_47_quantized_70512 = (int8_t *)(sub_0000_arena + sub_0000_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_47_quantized_70512);
  int8_t *buf_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_ultralytics_nn_modules_block_DFL_dfl_2_70488 = (int8_t *)(sub_0000_arena + sub_0000_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_ultralytics_nn_modules_block_DFL_dfl_2_70488);

  // NPU Unit
  sub_0000_invoke(clean_outputs);

  // CPU Unit
  compute_sub_0001(compute_arena_sub_0001, buf_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_ultralytics_nn_modules_block_DFL_dfl_2_70488, buf_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_ultralytics_nn_modules_block_DFL_dfl_3_70489);

  /* 4 个张量 memcpy 大小 (来自 sub_0000_invoke.c / sub_0002_invoke.c):
   *   40_quantized_70515: 1008   (output_tensor_3 / input_tensor_1)
   *   45_70507:           34272  (output_tensor_2 / input_tensor_2)
   *   47_quantized_70512: 17136  (output_tensor_1 / input_tensor_3)
   *   dfl_3_70489:        64512  (CPU compute output / input_tensor_0) */
  memcpy((sub_0002_arena + sub_0002_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_40_quantized_70515), buf_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_40_quantized_70515, 1008);
  memcpy((sub_0002_arena + sub_0002_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_45_70507), buf_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_45_70507, 34272);
  memcpy((sub_0002_arena + sub_0002_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_47_quantized_70512), buf_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_47_quantized_70512, 17136);
  memcpy((sub_0002_arena + sub_0002_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_ultralytics_nn_modules_block_DFL_dfl_3_70489), buf_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_ultralytics_nn_modules_block_DFL_dfl_3_70489, 64512);
  // NPU Unit
  sub_0002_invoke(clean_outputs);
}

/**
 * @brief 初始化模型: 打开NPU + 从W25Q256加载sub_0000_model_data到SDRAM
 * @return 0-成功, -1-失败
 * @note  需在W25Q256_Init()之后调用
 *        sub_0000_command_stream / sub_0002_model_data / sub_0002_command_stream
 *        已通过.sdram_from_flash段由BSP启动时自动拷贝到SDRAM
 */
int Model_Init(void)
{
  /* 从W25Q256直接读取sub_0000_model_data到SDRAM (每次4KB) */
  LOG_INFO("Loading model data from W25Q256 to SDRAM (%lu bytes)...",
           (unsigned long)sub_0000_model_data_size);
  {
#define MODEL_DATA_CHUNK_SIZE (4UL * 1024UL) /* 4KB */
    uint32_t total = (uint32_t)sub_0000_model_data_size;
    uint32_t offset = 0;

    while (offset < total)
    {
      uint32_t chunk = (total - offset > MODEL_DATA_CHUNK_SIZE)
                           ? MODEL_DATA_CHUNK_SIZE
                           : (total - offset);
      fsp_err_t err = W25Q256_ReadData(offset,
                                       sub_0000_model_data_buffer + offset,
                                       chunk);
      if (err != FSP_SUCCESS)
      {
        LOG_ERROR("W25Q256_ReadData failed at 0x%08lX: 0x%08X",
                  (unsigned long)offset, (unsigned int)err);
        return -1;
      }
      offset += chunk;
      R_BSP_SoftwareDelay(100, BSP_DELAY_UNITS_MICROSECONDS);
    }
#undef MODEL_DATA_CHUNK_SIZE
  }

  /* 打开NPU (Ethos-U) */
  fsp_err_t err = RM_ETHOSU_Open(&g_rm_ethosu0_ctrl, &g_rm_ethosu0_cfg);
  if (err != FSP_SUCCESS)
  {
    LOG_ERROR("RM_ETHOSU_Open failed: 0x%08X", (unsigned int)err);
    return -1;
  }
  LOG_INFO("NPU (Ethos-U) opened");

  /* 打印所有模型数据地址 */
  LOG_INFO("sub_0000_model_data      @ 0x%08X (size=%lu, from W25Q256)",
           (unsigned int)(uintptr_t)sub_0000_model_data,
           (unsigned long)sub_0000_model_data_size);
  LOG_INFO("sub_0000_command_stream  @ 0x%08X (size=%lu, in SDRAM)",
           (unsigned int)(uintptr_t)sub_0000_command_stream,
           (unsigned long)sub_0000_command_stream_size);
  LOG_INFO("sub_0002_model_data      @ 0x%08X (size=%lu, in SDRAM)",
           (unsigned int)(uintptr_t)sub_0002_model_data,
           (unsigned long)sub_0002_model_data_size);
  LOG_INFO("sub_0002_command_stream  @ 0x%08X (size=%lu, in SDRAM)",
           (unsigned int)(uintptr_t)sub_0002_command_stream,
           (unsigned long)sub_0002_command_stream_size);
  LOG_INFO("sub_0000_arena           @ 0x%08X (size=%lu, in SRAM)",
           (unsigned int)(uintptr_t)sub_0000_arena,
           (unsigned long)kArenaSize_sub_0000);
  LOG_INFO("compute_arena_sub_0001   @ 0x%08X (size=%lu, in SDRAM)",
           (unsigned int)(uintptr_t)compute_arena_sub_0001,
           (unsigned long)kBufferSize_sub_0001);
  LOG_INFO("sub_0002_arena           @ 0x%08X (size=%lu, in SDRAM)",
           (unsigned int)(uintptr_t)sub_0002_arena,
           (unsigned long)kArenaSize_sub_0002);

  return 0;
}

/**
 * @brief 运行模型推理 (封装RunModel)
 * @param clean_outputs 是否清零输出缓冲区
 * @return 0-成功, -1-失败
 */
int Model_Run(bool clean_outputs)
{
  RunModel(clean_outputs);
  return 0;
}

/* ============================================================ */
/* 异步 NPU 流水线实现                                            */
/*   3阶段: sub_0000(NPU async) → CPU compute → sub_0002(NPU async)*/
/*   NPU callback 只设标志, ethosu_wait 在主循环调用 (ISR安全)   */
/* ============================================================ */

volatile NpuPipelineState_t g_npu_pipeline_state = NPU_PIPELINE_IDLE;

/* NPU 最近一次推理结果 (在 hal_entry.c 的 NPU callback 中更新) */
extern volatile uint8_t g_npu_last_result;

/* CPU1 通过 IPC 发来的主动抓拍请求 (边沿触发, 在 hal_entry.c IPC 回调中置 1) */
extern volatile uint8_t g_ipc1_get_img_current_flag;

/* CPU 阶段需要的中间张量指针 (与 RunModel 中一致) */
static int8_t *get_buf_40_quantized(void)
{
  return (int8_t *)(sub_0000_arena + sub_0000_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_40_quantized_70515);
}
static int8_t *get_buf_45(void)
{
  return (int8_t *)(sub_0000_arena + sub_0000_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_45_70507);
}
static int8_t *get_buf_47_quantized(void)
{
  return (int8_t *)(sub_0000_arena + sub_0000_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_47_quantized_70512);
}
static int8_t *get_buf_dfl_2(void)
{
  return (int8_t *)(sub_0000_arena + sub_0000_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_ultralytics_nn_modules_block_DFL_dfl_2_70488);
}

/* 保存当前帧 YUV422 原始数据指针 (供跌倒截图 JPEG 编码使用) */
static const uint8_t *s_current_yuv_buf = NULL;

int Model_RunAsync_Start(const uint8_t *yuv_buf)
{
  if (g_npu_pipeline_state != NPU_PIPELINE_IDLE)
    return -1;

  /* 保存 YUV422 原始数据指针 (供 Step 3 跌倒截图使用) */
  s_current_yuv_buf = yuv_buf;

  /* 1. YUV422 → RGB888 (写入 g_rgb_buf, 供后续显示) */
  yuv422_yuyv_to_rgb888(yuv_buf, g_rgb_buf,
                        CUSTOM_256x192_WIDTH, CUSTOM_256x192_HEIGHT);

  /* 2. RGB888 → int8 模型输入 (写入 NPU arena) */
  Model_PreprocessFromRGB888(g_rgb_buf,
                             CUSTOM_256x192_WIDTH, CUSTOM_256x192_HEIGHT);

  /* 3. 异步启动 sub_0000 (NPU 后台运行, 立即返回) */
  int ret = sub_0000_invoke_async(false);
  if (ret != 0)
  {
    LOG_ERROR("sub_0000_invoke_async failed: %d", ret);
    return -1;
  }

  g_npu_pipeline_state = NPU_PIPELINE_STAGE0_RUNNING;
  return 0;
}

int Model_RunAsync_Continue(void)
{
  /* 1. ethosu_wait 回收 sub_0000 (cache invalidate + reset job to IDLE) */
  int ret = ethosu_wait(&g_ethosu0, false);
  if (ret != 0)
  {
    LOG_ERROR("ethosu_wait stage0 failed: %d", ret);
    g_npu_pipeline_state = NPU_PIPELINE_IDLE;
    return -1;
  }

  /* 2. CPU 阶段: compute_sub_0001 (DFL 解码) */
  compute_sub_0001(compute_arena_sub_0001, get_buf_dfl_2(),
                   buf_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_ultralytics_nn_modules_block_DFL_dfl_3_70489);

  /* 3. memcpy 4 个张量到 sub_0002_arena */
  memcpy((sub_0002_arena + sub_0002_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_40_quantized_70515), get_buf_40_quantized(), 1008);
  memcpy((sub_0002_arena + sub_0002_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_45_70507), get_buf_45(), 34272);
  memcpy((sub_0002_arena + sub_0002_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_47_quantized_70512), get_buf_47_quantized(), 17136);
  memcpy((sub_0002_arena + sub_0002_address_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_ultralytics_nn_modules_block_DFL_dfl_3_70489), buf_ultralytics_utils_export_litert__NormalizeCoords_ultralytics_nn_tasks_PoseModel_model_ultralytics_nn_modules_head_Pose_22_ultralytics_nn_modules_block_DFL_dfl_3_70489, 64512);

  /* 4. 异步启动 sub_0002 (NPU 后台运行, 立即返回) */
  ret = sub_0002_invoke_async(false);
  if (ret != 0)
  {
    LOG_ERROR("sub_0002_invoke_async failed: %d", ret);
    g_npu_pipeline_state = NPU_PIPELINE_IDLE;
    return -1;
  }

  g_npu_pipeline_state = NPU_PIPELINE_STAGE2_RUNNING;
  return 0;
}

int Model_RunAsync_Finalize(void)
{
  /* ethosu_wait 回收 sub_0002 (cache invalidate + reset job to IDLE) */
  int ret = ethosu_wait(&g_ethosu0, false);
  if (ret != 0)
  {
    LOG_ERROR("ethosu_wait stage2 failed: %d", ret);
    g_npu_pipeline_state = NPU_PIPELINE_IDLE;
    return -1;
  }

  g_npu_pipeline_state = NPU_PIPELINE_IDLE;
  return 0;
}

/* ============================================================ */
/* 异步流水线主循环 (参考 Model_Run_Mian_Loop 封装)               */
/*   每次调用推进流水线一步, 非阻塞                               */
/*   返回: 1-完成一帧处理, 0-流水线进行中, -1-出错                */
/* ============================================================ */
int8_t Model_RunAsync_Loop(void)
{
  static PostProcessParams_t post_params;
  static bool initialized = false;
  static uint32_t frame_count = 0;
  static Detection_t detections[MAX_DETECTIONS];
  static uint32_t last_fps_log_ms = 0;
  static uint32_t fps_frame_count = 0;
  static uint32_t s_fall_jpeg_last_ms = 0; /* 上次跌倒截图时间戳 (ms) */
  static uint8_t s_fall_jpeg_in_fall = 0;  /* 是否处于跌倒期间 (用于首次立即执行) */

  if (!initialized)
  {
    Model_GetDefaultPostParams(&post_params);
    FallDetection_Init();
    JPEG_Encoder_Init();   /* 初始化 JPEG 编码器 (DCT cos 表 + Huffman 码表) */
    JPEG_SharedMem_Init(); /* 清零 JPEG 共享内存 */

    /* 上电从 W25Q256 恢复上次的跌倒图片到 fall 槽位 */
    fsp_err_t flash_err = W25Q256_LoadFallImage((uint8_t *)&g_jpeg_shared_mem.fall,
                                                sizeof(jpeg_shared_memory_t));
    if (flash_err == FSP_SUCCESS)
    {
      /* 校验 magic 字段判断数据是否有效 (未写入过的 Flash 为 0xFF) */
      // if (g_jpeg_shared_mem.fall.info.magic == 0x4A504547U &&
      //     g_jpeg_shared_mem.fall.info.has_data == 1U)
      if (g_jpeg_shared_mem.fall.info.magic == 0x4A504547U)
      {
        LOG_INFO("Fall image restored from Flash: %lu bytes",
                 (unsigned long)g_jpeg_shared_mem.fall.info.data_len);
      }
      else
      {
        /* Flash 中无有效数据, 清零恢复 */
        memset(&g_jpeg_shared_mem.fall, 0, sizeof(jpeg_shared_memory_t));
      }
    }
    else
    {
      LOG_ERROR("LoadFallImage failed: %d", flash_err);
    }

    last_fps_log_ms = SysTick_GetMsCounter();
    initialized = true;
  }

  /* Step 1: 帧就绪且 NPU 空闲 -> 启动异步推理 (预处理 + sub_0000 async) */
  if (g_frame_ready && g_npu_pipeline_state == NPU_PIPELINE_IDLE)
  {
    g_frame_ready = false;
    int ret = Model_RunAsync_Start((const uint8_t *)g_ready_buf);
    if (ret != 0)
    {
      LOG_ERROR("Model_RunAsync_Start failed: %d", ret);
    }
    return 0;
  }

  /* Step 2: sub_0000 完成 -> CPU 阶段 + 启动 sub_0002 async */
  if (g_npu_pipeline_state == NPU_PIPELINE_STAGE0_DONE)
  {
    int ret = Model_RunAsync_Continue();
    if (ret != 0)
    {
      LOG_ERROR("Model_RunAsync_Continue failed: %d", ret);
    }
    return 0;
  }

  /* Step 3: 全部完成 -> ethosu_wait + 后处理 + 显示 */
  if (g_npu_pipeline_state != NPU_PIPELINE_ALL_DONE)
  {
    return 0; /* 流水线进行中, 非阻塞返回 */
  }

  int ret = Model_RunAsync_Finalize();
  if (ret != 0)
  {
    LOG_ERROR("Model_RunAsync_Finalize failed: %d", ret);
    return -1;
  }

  /* 后处理: 反量化 + NMS + 坐标还原 */
  int n_det = 0;
  int8_t *model_output = GetModelOutputPtr_serving_default_output_0_output_70517();
  Model_PostProcess(model_output, &post_params, detections, &n_det);

  /* 跌倒检测: 对概率最高的3人分别运行独立状态机, 任一跌倒即判定跌倒 */
  /* 基于 bbox 中心 x 做贪心匹配, 避免帧间 detections 顺序变化导致身份互换 */
  int fall_match[FALL_DETECTOR_COUNT];
  fall_match_detections(detections, n_det, fall_match);

  FallResult_t fall_results[FALL_DETECTOR_COUNT];
  memset(fall_results, 0, sizeof(fall_results));
  for (int i = 0; i < FALL_DETECTOR_COUNT; i++)
  {
    if (fall_match[i] < 0)
    {
      /* 人数减少: 该实例无匹配, 立即清空状态 (不等 lost_count 超时) */
      FallDetection_ResetInstance(i);
    }
    Detection_t *det = (fall_match[i] >= 0) ? &detections[fall_match[i]] : NULL;
    FallDetection_Update(det, &fall_results[i], i);
  }
  /* 汇总: 任一人跌倒即为最终跌倒; 取首个跌倒者的结果用于显示 */
  FallResult_t fall_result;
  memset(&fall_result, 0, sizeof(fall_result));
  for (int i = 0; i < FALL_DETECTOR_COUNT; i++)
  {
    if (fall_results[i].is_fallen)
    {
      fall_result = fall_results[i];
      break;
    }
    /* 保留首个有效结果用于显示 */
    if (!fall_result.has_person && fall_results[i].has_person)
      fall_result = fall_results[i];
  }

  /* 舵机跟踪人体 (A舵机左右左正右负, B舵机上下向上度数减小) */
  SG90_TrackPerson(detections, n_det, CUSTOM_256x192_WIDTH, CUSTOM_256x192_HEIGHT);

  /* 显示: 图像 + 检测框 + 跌倒告警 */
  ST7735S_DrawRGB888Scaled(g_rgb_buf,
                           CUSTOM_256x192_WIDTH, CUSTOM_256x192_HEIGHT);
  Model_DrawDetections(detections, n_det,
                       CUSTOM_256x192_WIDTH, CUSTOM_256x192_HEIGHT,
                       post_params.kpt_thr);
  if (fall_result.is_fallen)
  {
    ST7735S_DrawRect(0, 0, ST7735S_WIDTH - 1, 12, ST7735S_COLOR_RED);
    ST7735S_DrawString(2, 2, "FALL!", ST7735S_COLOR_WHITE, ST7735S_COLOR_RED);

    /* 跌倒截图: YUV422 → JPEG, 每 5 秒一次, 首次立即执行 */
    if (s_current_yuv_buf != NULL)
    {
      /* 通知CPU1: 跌倒事件 */
      R_IPC_MessageSend(&g_ipc0_ctrl, IPC_EVENT_Fall);
      uint32_t now_ms = SysTick_GetMsCounter();
      uint8_t need_capture = 0;
      if (!s_fall_jpeg_in_fall)
      {
        /* 刚进入跌倒状态: 首次立即执行 */
        need_capture = 1;
      }
      else if ((now_ms - s_fall_jpeg_last_ms) >= 10000U)
      {
        /* 跌倒期间每 10 秒采集一次 */
        need_capture = 1;
      }

      if (need_capture)
      {
        int ret = YUV422_To_JPEG(s_current_yuv_buf,
                                 CUSTOM_256x192_WIDTH, CUSTOM_256x192_HEIGHT,
                                 &g_jpeg_shared_mem.fall);
        if (ret == 0)
        {
          LOG_INFO("Fall JPEG captured: %lu bytes", (unsigned long)g_jpeg_shared_mem.fall.info.data_len);
          /* 保存跌倒图片到 W25Q256 (断电不丢失) */
          fsp_err_t save_err = W25Q256_SaveFallImage((const uint8_t *)&g_jpeg_shared_mem.fall,
                                                     sizeof(jpeg_shared_memory_t));
          if (save_err != FSP_SUCCESS)
            LOG_ERROR("Fall image save to Flash failed: %d", save_err);
        }
        else
          LOG_ERROR("Fall JPEG encode failed");
        s_fall_jpeg_last_ms = now_ms;
      }
      s_fall_jpeg_in_fall = 1;
    }
  }
  else
  {
    /* 非跌倒状态, 重置标志 (下次跌倒首次立即执行) */
    s_fall_jpeg_in_fall = 0;
  }

  /* 主动抓拍: CPU1 请求获取当前画面 (边沿触发, 写入 capture 槽位) */
  if (g_ipc1_get_img_current_flag && s_current_yuv_buf != NULL)
  {
    g_ipc1_get_img_current_flag = 0; /* 清除标志 (边沿触发) */
    int ret = YUV422_To_JPEG(s_current_yuv_buf,
                             CUSTOM_256x192_WIDTH, CUSTOM_256x192_HEIGHT,
                             &g_jpeg_shared_mem.capture);
    if (ret == 0)
      LOG_INFO("Capture JPEG saved: %lu bytes", (unsigned long)g_jpeg_shared_mem.capture.info.data_len);
    else
      LOG_ERROR("Capture JPEG encode failed");
  }

  frame_count++;
  fps_frame_count++;

  /* 每 10 秒打印 FPS */
  uint32_t now = SysTick_GetMsCounter();
  if (now - last_fps_log_ms >= 10000)
  {
    float fps = (float)fps_frame_count * 1000.0f / (float)(now - last_fps_log_ms);
    LOG_INFO("=== Pipeline FPS: %.2f (frames=%lu) ===",
             fps, (unsigned long)fps_frame_count);
    fps_frame_count = 0;
    last_fps_log_ms = now;
    // uint32_t start_time_yuv422tojpeg = SysTick_GetMsCounter();
    // YUV422_To_JPEG(s_current_yuv_buf,
    //                CUSTOM_256x192_WIDTH, CUSTOM_256x192_HEIGHT,
    //                &g_jpeg_shared_mem.fall);
    // uint32_t end_time_yuv422tojpeg = SysTick_GetMsCounter();
    // LOG_INFO("YUV422 → JPEG time: %u ms,size=%lu bytes", end_time_yuv422tojpeg - start_time_yuv422tojpeg, g_jpeg_shared_mem.fall.info.data_len);
  }

  return 1; /* 完成一帧处理 */
}

/* ============================================================ */
/* 模型输出后处理实现                                             */
/*   输出 Shape: [1, 56, 1008]  (注意: 非 NHWC)                  */
/*   量化: scale=0.00587358, zero_point=-119                     */
/*   56 = 4(bbox) + 1(obj) + 17*3(kpt)                           */
/*   1008 = 768(stride8) + 192(stride16) + 48(stride32)          */
/*      stride 8  -> 24×32 = 768                                 */
/*      stride 16 -> 12×16 = 192                                 */
/*      stride 32 -> 6×8   = 48                                  */
/*   坐标已归一化, obj/vis 已 sigmoid (本模型融合 _NormalizeCoords)*/
/* ============================================================ */

#define OUTPUT_SCALE (0.00587358f)
#define OUTPUT_ZERO_POINT (-119)
#define OUTPUT_CHANNELS (56)
#define OUTPUT_ANCHORS (1008)
#define OUTPUT_SIZE (OUTPUT_CHANNELS * OUTPUT_ANCHORS) /* 56448 */

/* 后处理工作缓冲区 (放在 SDRAM, 避免栈溢出) */
// __attribute__((section(".sdram_noinit")))
static float s_pred[OUTPUT_ANCHORS][OUTPUT_CHANNELS]; /* 反量化后的 [1008, 56] */
// __attribute__((section(".sdram_noinit")))
static int s_keep_idx[OUTPUT_ANCHORS]; /* NMS 保留索引 */
/* 反量化行缓冲区: 每次处理一行 1008 个 int8 -> 1008 个 float */
// __attribute__((section(".sdram_noinit")))
static float s_row_f32[OUTPUT_ANCHORS]; /* 1008 floats = 4KB */

/**
 * @brief  获取默认后处理参数 (无 letterbox, 直接 256x192 输入)
 */
void Model_GetDefaultPostParams(PostProcessParams_t *params)
{
  if (params == NULL)
    return;
  params->conf_thr = 0.25f;
  params->iou_thr = 0.5f;
  params->kpt_thr = 0.3f;
  params->img_w = MODEL_INPUT_WIDTH;  /* 256 */
  params->img_h = MODEL_INPUT_HEIGHT; /* 192 */
  params->letterbox_r = 1.0f;         /* 输入与模型尺寸一致, 无缩放 */
  params->letterbox_left = 0.0f;
  params->letterbox_top = 0.0f;
}

/**
 * @brief  反量化 int8 -> float, 并转置 [56, 1008] -> [1008, 56]
 *         存入 s_pred[1008][56]
 * @note   使用 CMSIS-DSP (armdsp) 加速反量化:
 *         1. arm_q7_to_float: int8 -> float, 但会除以 128 (Q7格式)
 *         2. arm_scale_f32:   乘以 (128 * scale) 抵消 /128 并应用 scale
 *         3. arm_offset_f32:  加 (-zp * scale) 完成反量化
 *         最终: y = (q - zp) * scale
 *         每次处理 1 行 (1008 个元素), 共 56 次, 转置写入 s_pred
 */
static void dequantize_and_transpose(const int8_t *raw)
{
  /* raw 输出布局: [1, 56, 1008]
   *   raw[c * 1008 + a] = 第 c 维的第 a 个锚点值
   * 转置后: s_pred[a][c] = raw[c * 1008 + a]
   */
  const float scale_128 = 128.0f * OUTPUT_SCALE;                     /* 抵消 arm_q7_to_float 的 /128 */
  const float offset_val = -(float)OUTPUT_ZERO_POINT * OUTPUT_SCALE; /* -zp*scale = 119*scale */

  for (int c = 0; c < OUTPUT_CHANNELS; c++)
  {
    const int8_t *row_in = raw + (uint32_t)c * OUTPUT_ANCHORS;

    /* Step 1: int8 -> float (CMSIS-DSP, MVE/NEON 向量化)
     * 输出: s_row_f32[i] = (float)row_in[i] / 128.0 */
    arm_q7_to_float((const q7_t *)row_in, s_row_f32, OUTPUT_ANCHORS);

    /* Step 2: 乘以 (128 * scale) 抵消 /128 并应用 scale
     * 输出: s_row_f32[i] = (float)row_in[i] * scale */
    arm_scale_f32(s_row_f32, scale_128, s_row_f32, OUTPUT_ANCHORS);

    /* Step 3: 加 (-zp * scale) 完成反量化
     * 输出: s_row_f32[i] = (row_in[i] - zp) * scale */
    arm_offset_f32(s_row_f32, offset_val, s_row_f32, OUTPUT_ANCHORS);

    /* Step 4: 转置写入 s_pred[a][c] (无法用 CMSIS-DSP 加速, 手动循环) */
    for (int a = 0; a < OUTPUT_ANCHORS; a++)
    {
      s_pred[a][c] = s_row_f32[a];
    }
  }
}

/**
 * @brief  计算两个 xyxy 框的 IoU
 */
static float iou_xyxy(float ax1, float ay1, float ax2, float ay2,
                      float bx1, float by1, float bx2, float by2)
{
  float ix1 = (ax1 > bx1) ? ax1 : bx1;
  float iy1 = (ay1 > by1) ? ay1 : by1;
  float ix2 = (ax2 < bx2) ? ax2 : bx2;
  float iy2 = (ay2 < by2) ? ay2 : by2;

  float iw = ix2 - ix1;
  float ih = iy2 - iy1;
  if (iw <= 0.f || ih <= 0.f)
    return 0.f;

  float inter = iw * ih;
  float area_a = (ax2 - ax1) * (ay2 - ay1);
  float area_b = (bx2 - bx1) * (by2 - by1);
  float uni = area_a + area_b - inter;
  if (uni <= 0.f)
    return 0.f;
  return inter / uni;
}

/**
 * @brief  模型输出后处理: 反量化 + 置信度筛选 + NMS + 坐标还原
 */
int Model_PostProcess(const int8_t *raw_output,
                      const PostProcessParams_t *params,
                      Detection_t *detections,
                      int *num_detections)
{
  if (raw_output == NULL || detections == NULL || num_detections == NULL)
  {
    LOG_ERROR("PostProcess NULL input");
    return -1;
  }

  /* 使用默认参数 */
  PostProcessParams_t p;
  if (params == NULL)
  {
    Model_GetDefaultPostParams(&p);
    params = &p;
  }

  /* Step 1: 反量化 + 转置 -> s_pred[1008][56] (letterbox 归一化空间) */
  dequantize_and_transpose(raw_output);

  /* Step 2: 置信度筛选 + cxcywh -> xyxy (反归一化到 letterbox 像素空间)
   *   pred[a][0..3] = cx, cy, w, h (归一化)
   *   pred[a][4]    = obj (已 sigmoid)
   *   pred[a][5..56] = 17 * (kx, ky, kvis) (kx,ky 归一化; kvis 已 sigmoid)
   */
  int cand_idx[OUTPUT_ANCHORS];
  int n_cand = 0;

  for (int a = 0; a < OUTPUT_ANCHORS; a++)
  {
    float obj = s_pred[a][4];
    if (obj <= params->conf_thr)
      continue;

    /* 反归一化坐标到 letterbox 像素空间 */
    float cx = s_pred[a][0] * (float)params->img_w;
    float cy = s_pred[a][1] * (float)params->img_h;
    float w = s_pred[a][2] * (float)params->img_w;
    float h = s_pred[a][3] * (float)params->img_h;

    /* cxcywh -> xyxy, 覆盖写入 s_pred 的前 4 列 (复用空间) */
    s_pred[a][0] = cx - w * 0.5f; /* x1 */
    s_pred[a][1] = cy - h * 0.5f; /* y1 */
    s_pred[a][2] = cx + w * 0.5f; /* x2 */
    s_pred[a][3] = cy + h * 0.5f; /* y2 */
    /* obj 保留在 [4] */

    cand_idx[n_cand++] = a;
    if (n_cand >= OUTPUT_ANCHORS)
      break;
  }

  /* Step 3: NMS (按 obj 降序贪心) */
  int n_keep = 0;
  /* 简单选择排序: 每轮选出剩余中 obj 最大的 */
  for (int i = 0; i < n_cand; i++)
  {
    /* 找到 [i..n_cand) 中 obj 最大的候选 */
    int best = i;
    for (int j = i + 1; j < n_cand; j++)
    {
      if (s_pred[cand_idx[j]][4] > s_pred[cand_idx[best]][4])
        best = j;
    }
    if (best != i)
    {
      int tmp = cand_idx[i];
      cand_idx[i] = cand_idx[best];
      cand_idx[best] = tmp;
    }

    int a = cand_idx[i];
    float ax1 = s_pred[a][0], ay1 = s_pred[a][1];
    float ax2 = s_pred[a][2], ay2 = s_pred[a][3];

    /* 与已保留的框做 IoU 抑制 */
    int suppress = 0;
    for (int k = 0; k < n_keep; k++)
    {
      int b = s_keep_idx[k];
      float v = iou_xyxy(ax1, ay1, ax2, ay2,
                         s_pred[b][0], s_pred[b][1],
                         s_pred[b][2], s_pred[b][3]);
      if (v > params->iou_thr)
      {
        suppress = 1;
        break;
      }
    }
    if (suppress)
      continue;

    s_keep_idx[n_keep++] = a;
    if (n_keep >= MAX_DETECTIONS)
      break;
  }

  /* Step 4: 从 letterbox 像素空间还原到原图空间, 写入 detections */
  /*   原图坐标 = (letterbox 像素 - 平移) / 缩放系数 */
  float r = params->letterbox_r;
  float left = params->letterbox_left;
  float top = params->letterbox_top;
  float inv_r = (r > 0.f) ? (1.0f / r) : 1.0f;

  for (int i = 0; i < n_keep; i++)
  {
    int a = s_keep_idx[i];
    Detection_t *d = &detections[i];

    /* 框: letterbox xyxy -> 原图 xyxy */
    d->x1 = (s_pred[a][0] - left) * inv_r;
    d->y1 = (s_pred[a][1] - top) * inv_r;
    d->x2 = (s_pred[a][2] - left) * inv_r;
    d->y2 = (s_pred[a][3] - top) * inv_r;
    d->conf = s_pred[a][4];

    /* 关键点: pred[5+3k], pred[5+3k+1], pred[5+3k+2]
     *   kx 归一化 -> 像素 (乘 W) -> 减 left -> 除 r
     *   ky 归一化 -> 像素 (乘 H) -> 减 top  -> 除 r
     *   kvis 已 sigmoid, 直接保留 */
    for (int k = 0; k < NUM_KEYPOINTS; k++)
    {
      float kx_norm = s_pred[a][5 + 3 * k + 0];
      float ky_norm = s_pred[a][5 + 3 * k + 1];
      float kvis = s_pred[a][5 + 3 * k + 2];
      d->kpt[k][0] = (kx_norm * (float)params->img_w - left) * inv_r;
      d->kpt[k][1] = (ky_norm * (float)params->img_h - top) * inv_r;
      d->kpt[k][2] = kvis;
    }
  }

  *num_detections = n_keep;
  // LOG_INFO("PostProcess: cand=%d, keep=%d (conf>%.2f, iou>%.2f)",
  //          n_cand, n_keep, params->conf_thr, params->iou_thr);
  return 0;
}

/* ============================================================ */
/* 检测结果绘制                                                   */
/*   与 ST7735S_DrawRGB888Scaled 一致的旋转映射:                  */
/*     屏幕 x(0~127) <- 图像 y (0~src_h-1)                       */
/*     屏幕 y(0~159) <- 图像 x (0~src_w-1)                       */
/* ============================================================ */

/* COCO 17 关键点骨架连接 (索引对) */
static const int KPT_SKELETON[][2] = {
    {0, 1}, {0, 2}, {1, 3}, {2, 4}, /* 头部: nose-eye-ear */
    {5, 7},
    {7, 9},
    {6, 8},
    {8, 10}, /* 上肢 */
    {5, 11},
    {6, 12}, /* 躯干 */
    {11, 13},
    {13, 15},
    {12, 14},
    {14, 16} /* 下肢 */
};
#define NUM_SKELETON (sizeof(KPT_SKELETON) / sizeof(KPT_SKELETON[0]))

/* 关键点颜色: 头部红/橙, 上肢绿/青, 躯干黄, 下肢紫/洋红 */
static const uint16_t KPT_COLORS[NUM_KEYPOINTS] = {
    ST7735S_COLOR_RED, ST7735S_COLOR_RED, ST7735S_COLOR_RED, /* nose, L-eye, R-eye */
    ST7735S_COLOR_ORANGE, ST7735S_COLOR_ORANGE,              /* L-ear, R-ear */
    ST7735S_COLOR_GREEN, ST7735S_COLOR_GREEN,                /* L-sho, R-sho */
    ST7735S_COLOR_CYAN, ST7735S_COLOR_CYAN,                  /* L-elb, R-elb */
    ST7735S_COLOR_YELLOW, ST7735S_COLOR_YELLOW,              /* L-wri, R-wri */
    ST7735S_COLOR_MAGENTA, ST7735S_COLOR_MAGENTA,            /* L-hip, R-hip */
    ST7735S_COLOR_BLUE, ST7735S_COLOR_BLUE,                  /* L-knee, R-knee */
    ST7735S_COLOR_WHITE, ST7735S_COLOR_WHITE                 /* L-ankle, R-ankle */
};

/**
 * @brief  原图坐标 -> 屏幕坐标 (与 ST7735S_DrawRGB888Scaled 旋转方式一致)
 *         屏幕旋转 90 度横屏: sx<-orig_y, sy<-orig_x
 *         结果裁剪到屏幕范围内, 避免负值/越界导致 uint8_t 截断异常
 */
static inline void orig_to_screen(float ox, float oy, int src_w, int src_h,
                                  int16_t *sx, int16_t *sy)
{
  int16_t x = (int16_t)((int32_t)(oy * (float)ST7735S_WIDTH) / src_h);
  int16_t y = (int16_t)((int32_t)(ox * (float)ST7735S_HEIGHT) / src_w);
  if (x < 0)
    x = 0;
  if (x >= ST7735S_WIDTH)
    x = ST7735S_WIDTH - 1;
  if (y < 0)
    y = 0;
  if (y >= ST7735S_HEIGHT)
    y = ST7735S_HEIGHT - 1;
  *sx = x;
  *sy = y;
}

/**
 * @brief  在 ST7735S 屏幕上绘制检测结果 (框 + 关键点 + 骨架)
 */
void Model_DrawDetections(const Detection_t *dets, int n,
                          int src_w, int src_h, float kpt_thr)
{
  if (dets == NULL || n <= 0)
    return;

  for (int i = 0; i < n; i++)
  {
    const Detection_t *d = &dets[i];

    /* --- 1. 画检测框 (xyxy 原图空间 -> 屏幕空间) --- */
    int16_t sx1, sy1, sx2, sy2;
    orig_to_screen(d->x1, d->y1, src_w, src_h, &sx1, &sy1);
    orig_to_screen(d->x2, d->y2, src_w, src_h, &sx2, &sy2);
    /* 旋转后 x1/x2 来自原图 y, y1/y2 来自原图 x; 保证顺序正确 */
    if (sx1 > sx2)
    {
      int16_t t = sx1;
      sx1 = sx2;
      sx2 = t;
    }
    if (sy1 > sy2)
    {
      int16_t t = sy1;
      sy1 = sy2;
      sy2 = t;
    }
    ST7735S_DrawRect((uint8_t)sx1, (uint8_t)sy1,
                     (uint8_t)sx2, (uint8_t)sy2, ST7735S_COLOR_GREEN);

    /* --- 2. 画骨架连接 (只连接两端可见度均 > 阈值的关键点) --- */
    for (int s = 0; s < (int)NUM_SKELETON; s++)
    {
      int a = KPT_SKELETON[s][0];
      int b = KPT_SKELETON[s][1];
      if (d->kpt[a][2] < kpt_thr || d->kpt[b][2] < kpt_thr)
        continue;

      int16_t sax, say, sbx, sby;
      orig_to_screen(d->kpt[a][0], d->kpt[a][1], src_w, src_h, &sax, &say);
      orig_to_screen(d->kpt[b][0], d->kpt[b][1], src_w, src_h, &sbx, &sby);
      ST7735S_DrawLine(sax, say, sbx, sby, ST7735S_COLOR_YELLOW);
    }

    /* --- 3. 画关键点圆 (可见度 > 阈值) --- */
    for (int k = 0; k < NUM_KEYPOINTS; k++)
    {
      if (d->kpt[k][2] < kpt_thr)
        continue;
      int16_t kx, ky;
      orig_to_screen(d->kpt[k][0], d->kpt[k][1], src_w, src_h, &kx, &ky);
      ST7735S_DrawCircle(kx, ky, 2, KPT_COLORS[k]);
    }
  }
}

void Model_Run_Mian_Init()
{
  fsp_err_t err;
  err = (fsp_err_t)Model_Init();
  if (FSP_SUCCESS != err)
  {
    LOG_ERROR("Model_Init failed: 0x%08X", (unsigned int)err);
    __BKPT(0);
  }
}

// /**
//  * @brief  主循环: 持续运行模型处理 (内部异步捕获 + 200ms节流)
//  */
// int8_t Model_Run_Mian_Loop()
// {
//   static PostProcessParams_t post_params;
//   static bool initialized = false;
//   static uint32_t frame_count = 0;
//   static Detection_t detections[MAX_DETECTIONS];
//   static bool first_capture_started = false;
//   static uint32_t last_run_ms = 0;

//   if (!initialized)
//   {
//     Model_GetDefaultPostParams(&post_params);
//     FallDetection_Init();
//     initialized = true;
//   }

//   /* 首次调用: 启动第一帧捕获, 下次循环再处理 */
//   if (!first_capture_started)
//   {
//     fsp_err_t err = ceu_capture_start(g_image_buf_qvga);
//     if (FSP_SUCCESS != err)
//     {
//       LOG_ERROR("首次 ceu_capture_start failed: 0x%08X", (unsigned int)err);
//       ceu_capture_close();
//       ceu_capture_init();
//       ceu_capture_start(g_image_buf_qvga);
//     }
//     first_capture_started = true;
//     return -0;
//   }

//   /* 200ms 节流: 未到时间则立即返回, 非阻塞 */
//   uint32_t now = SysTick_GetMsCounter();
//   if (now - last_run_ms < 200)
//   {
//     return -1;
//   }
//   last_run_ms = now;

//   /* Step 1: 等待上一帧捕获完成 */
//   fsp_err_t err = ceu_capture_wait();
//   if (FSP_SUCCESS != err)
//   {
//     LOG_ERROR("捕获超时! 帧=%lu, HD=%lu, VD=%lu, ERR=0x%08lX",
//               (unsigned long)frame_count,
//               (unsigned long)g_ceu_hd_count,
//               (unsigned long)g_ceu_vd_count,
//               (unsigned long)g_ceu_error_event);
//     if (0 == g_ceu_vd_count && 0 == g_ceu_hd_count)
//     {
//       LOG_ERROR("没有收到任何同步信号! 检查VSYNC/HREF/PCLK");
//     }
//     else if (0 == g_ceu_vd_count && g_ceu_hd_count > 0)
//     {
//       LOG_ERROR("有行同步但无场同步! 检查VSYNC极性");
//     }
//     else if (g_ceu_vd_count > 0)
//     {
//       LOG_ERROR("有场同步但帧未完成! 检查数据位宽和顺序");
//     }
//     ceu_capture_close();
//     ceu_capture_init();
//     ceu_capture_start(g_image_buf_qvga);
//     frame_count++;
//     return -1;
//   }

//   /* Step 2: YUV422 -> RGB888 转换 */
//   yuv422_yuyv_to_rgb888(g_image_buf_qvga, g_rgb_buf,
//                         CUSTOM_256x192_WIDTH, CUSTOM_256x192_HEIGHT);

//   /* Step 3: 立即启动下一帧捕获 (异步, 与下方推理并行) */
//   err = ceu_capture_start(g_image_buf_qvga);
//   if (FSP_SUCCESS != err)
//   {
//     LOG_ERROR("ceu_capture_start failed: 0x%08X", (unsigned int)err);
//     ceu_capture_close();
//     ceu_capture_init();
//     ceu_capture_start(g_image_buf_qvga);
//   }

//   /* 第一帧调试: 打印 RGB 缓冲区统计信息 */
//   if (0 == frame_count)
//   {
//     uint8_t min_v = 255, max_v = 0;
//     uint32_t sum_v = 0;
//     uint32_t total_px = (uint32_t)CUSTOM_256x192_WIDTH * CUSTOM_256x192_HEIGHT * 3;
//     for (uint32_t i = 0; i < total_px; i++)
//     {
//       uint8_t v = g_rgb_buf[i];
//       if (v < min_v)
//         min_v = v;
//       if (v > max_v)
//         max_v = v;
//       sum_v += v;
//     }
//     LOG_INFO("RGB buf: min=%u max=%u avg=%lu (size=%lu)",
//              (unsigned)min_v, (unsigned)max_v,
//              (unsigned long)(sum_v / total_px), (unsigned long)total_px);
//     LOG_INFO("RGB[0..11]=%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u",
//              (unsigned)g_rgb_buf[0], (unsigned)g_rgb_buf[1], (unsigned)g_rgb_buf[2],
//              (unsigned)g_rgb_buf[3], (unsigned)g_rgb_buf[4], (unsigned)g_rgb_buf[5],
//              (unsigned)g_rgb_buf[6], (unsigned)g_rgb_buf[7], (unsigned)g_rgb_buf[8],
//              (unsigned)g_rgb_buf[9], (unsigned)g_rgb_buf[10], (unsigned)g_rgb_buf[11]);
//   }

//   int n_det = 0;
//   uint32_t t_start = SysTick_GetMsCounter();

//   /* Step 4: 预处理 RGB888 -> int8 模型输入 */
//   Model_PreprocessFromRGB888(g_rgb_buf,
//                              CUSTOM_256x192_WIDTH, CUSTOM_256x192_HEIGHT);
//   uint32_t t_pre = SysTick_GetMsCounter() - t_start;

//   /* Step 5: 模型推理 (期间下一帧在后台捕获) */
//   uint32_t t_run_start = SysTick_GetMsCounter();
//   int run_ret = Model_Run(false);
//   uint32_t t_run = SysTick_GetMsCounter() - t_run_start;
//   if (0 != run_ret)
//   {
//     LOG_ERROR("Model_Run failed: %d", run_ret);
//     frame_count++;
//     return -1;
//   }

//   /* Step 6: 后处理 (反量化 + 置信度筛选 + NMS + 坐标还原) */
//   uint32_t t_post_start = SysTick_GetMsCounter();
//   int8_t *model_output = GetModelOutputPtr_serving_default_output_0_output_70517();
//   Model_PostProcess(model_output, &post_params, detections, &n_det);
//   uint32_t t_post = SysTick_GetMsCounter() - t_post_start;

//   /* Step 6.5: 跌倒检测 (5Hz, 取第一个人) */
//   FallResult_t fall_result;
//   Detection_t *det_ptr = (n_det > 0) ? &detections[0] : NULL;
//   FallDetection_Update(det_ptr, &fall_result);
//   if (fall_result.has_person && 0 == (frame_count & 0x03))
//   {
//     const char *state_str[] = {"NORMAL", "SUSPECTED", "CONFIRMING", "FALLEN", "RECOVERING"};
//     LOG_INFO("[跌倒] 状态=%s 角度=%.1f 宽高比=%.2f 速度=%.1fpx/s 归一化=%.2f/s 跌倒=%d",
//              state_str[fall_result.state],
//              (double)fall_result.torso_angle,
//              (double)fall_result.aspect_ratio,
//              (double)fall_result.vertical_velocity,
//              (double)fall_result.vertical_velocity_norm,
//              (int)fall_result.is_fallen);
//   }

//   /* Step 7: 显示图像 + 检测结果 */
//   uint32_t t_draw_start = SysTick_GetMsCounter();
//   ST7735S_DrawRGB888Scaled(g_rgb_buf,
//                            CUSTOM_256x192_WIDTH, CUSTOM_256x192_HEIGHT);
//   Model_DrawDetections(detections, n_det,
//                        CUSTOM_256x192_WIDTH, CUSTOM_256x192_HEIGHT,
//                        post_params.kpt_thr);
//   /* 跌倒时屏幕顶部显示红色告警条 */
//   if (fall_result.is_fallen)
//   {
//     ST7735S_DrawRect(0, 0, ST7735S_WIDTH - 1, 12, ST7735S_COLOR_RED);
//     ST7735S_DrawString(2, 2, "FALL!", ST7735S_COLOR_WHITE, ST7735S_COLOR_RED);
//     /* 通知CPU1: 跌倒事件 */
//     R_IPC_MessageSend(&g_ipc0_ctrl, IPC_EVENT_Fall);
//   }
//   uint32_t t_draw = SysTick_GetMsCounter() - t_draw_start;

//   /* 每 4 帧打印一次耗时统计 */
//   if (0 == (frame_count & 0x03))
//   {
//     uint32_t t_proc = t_pre + t_run + t_post + t_draw;
//     LOG_INFO("模型帧=%lu  检测=%d  耗时: pre=%lums run=%lums post=%lums draw=%lums total=%lums",
//              (unsigned long)frame_count, n_det,
//              (unsigned long)t_pre, (unsigned long)t_run,
//              (unsigned long)t_post, (unsigned long)t_draw, (unsigned long)t_proc);
//   }
//   frame_count++;
//   return 1; // 执行了模型处理
// }

/* ============================================================ */
/* 跌倒检测实现 (基于状态机, 7.5Hz / 133ms, 五状态)               */
/*   指标:
 *     1. 躯干角度: 肩中心→髋中心向量与垂直方向夹角 (站立≈0°, 跌倒≈90°)
 *     2. 垂直速度: 身体中心 y 坐标变化率 (px/s, 正=向下)
 *     3. 归一化速度: 垂直速度 / 身体框高度 (身高倍/秒)
 *     4. 宽高比:   边界框 w/h (站立<1, 跌倒>1)
 * ============================================================ */

/* COCO 关键点索引 */
#define KPT_L_SHOULDER (5)
#define KPT_R_SHOULDER (6)
#define KPT_L_HIP (11)
#define KPT_R_HIP (12)

/* 跌倒检测阈值 */
#define FALL_SAMPLE_RATE_HZ (7.5f)                        /* 调用频率 7.5Hz */
#define FALL_SAMPLE_PERIOD_S (1.0f / FALL_SAMPLE_RATE_HZ) /* 约 0.13333s */
#define FALL_SECONDS_TO_FRAMES_CEIL(seconds) \
  ((uint16_t)(((seconds) * FALL_SAMPLE_RATE_HZ) + 0.999999f))

#define FALL_DETECTION_CONF_TH (0.25f)       /* 检测框置信度阈值 */
#define FALL_KPT_VIS_TH (0.30f)              /* 关键点可见度阈值 */
#define FALL_TORSO_HORIZONTAL_TH_DEG (60.0f) /* 躯干角度横倒阈值 (度) */
#define FALL_TORSO_NORMAL_TH_DEG (30.0f)     /* 躯干角度正常阈值 (度) */
#define FALL_ASPECT_HORIZONTAL_TH (1.20f)    /* 宽高比横倒阈值 */
#define FALL_ASPECT_NORMAL_MAX (1.10f)       /* 宽高比正常上限 */
// #define FALL_DROP_SPEED_NORM_TH (0.35f)      /* 归一化下降速度阈值 (身高倍/s) */
#define FALL_DROP_SPEED_NORM_TH (0.6f) /* 归一化下降速度阈值 (身高倍/s) */

#define FALL_MIN_NORMAL_HISTORY_FRAMES FALL_SECONDS_TO_FRAMES_CEIL(0.40f) /* 3帧 */
#define FALL_SUSPECT_TIMEOUT_FRAMES FALL_SECONDS_TO_FRAMES_CEIL(1.00f)    /* 8帧 */
#define FALL_CONFIRM_FRAMES FALL_SECONDS_TO_FRAMES_CEIL(1.00f)            /* 8帧 */
#define FALL_RECOVER_FRAMES FALL_SECONDS_TO_FRAMES_CEIL(1.00f)            /* 8帧 */
#define FALL_MAX_LOST_FRAMES FALL_SECONDS_TO_FRAMES_CEIL(0.60f)           /* 5帧 */
#define FALL_MAX_FALLEN_LOST_FRAMES FALL_SECONDS_TO_FRAMES_CEIL(30.00f)  /* 225帧, 跌倒后人体丢失超时自动复位 */

#define RA8P1_ALGO_PI (3.14159265358979323846f)

/* 跌倒检测器内部状态 */
typedef struct
{
  FallState_t state;        /* 当前状态 */
  float prev_body_center_y; /* 上一帧身体中心 y (像素) */
  float prev_bbox_height;   /* 上一帧边界框高度 */
  float prev_bbox_center_x; /* 上一帧边界框中心 x (像素, 用于多人目标匹配) */
  bool prev_valid;          /* 上一帧是否有效 */

  uint16_t normal_history_count; /* 正常姿态连续帧数 */
  uint16_t suspect_age_count;    /* 疑似状态持续帧数 */
  uint16_t confirm_count;        /* 跌倒确认计数器 */
  uint16_t recover_count;        /* 恢复确认计数器 */
  uint16_t lost_count;           /* 目标丢失计数器 */
} FallDetector_t;

/* 多人跌倒检测: 状态机实例池 (3个独立实例, 用指针切换当前实例) */
static FallDetector_t s_fall_det_pool[FALL_DETECTOR_COUNT];
static FallDetector_t *s_fall_det = s_fall_det_pool;

/* 饱和递增 (uint16_t, 防止溢出) */
static uint16_t sat_inc_u16(uint16_t value)
{
  return (value < UINT16_MAX) ? (uint16_t)(value + 1U) : value;
}

/* 复位至 NORMAL 状态 */
static void fall_reset_to_normal(bool clear_motion_history)
{
  s_fall_det->state = FALL_STATE_NORMAL;
  s_fall_det->suspect_age_count = 0U;
  s_fall_det->confirm_count = 0U;
  s_fall_det->recover_count = 0U;
  s_fall_det->lost_count = 0U;

  if (clear_motion_history)
  {
    s_fall_det->prev_valid = false;
    s_fall_det->normal_history_count = 0U;
  }
}

/* ============================================================ */
/* 多人目标匹配: 基于 bbox 中心 x 的贪心最近匹配               */
/*   避免帧间 detections 数组顺序变化导致身份互换              */
/* ============================================================ */

/**
 * @brief  将检测分配给3个跌倒检测器实例 (基于 bbox 中心 x 的贪心最近匹配)
 * @param  dets    检测结果数组
 * @param  n_det   检测数量
 * @param  match   输出: match[i] = 分配给实例 i 的检测索引, -1 表示无匹配
 * @note   匹配策略:
 *         1) 有 prev_bbox_center_x 的实例优先与最近的检测匹配
 *         2) 未匹配的检测分配给空闲实例 (prev_valid=false 或 lost_count 超时)
 *         3) 多个检测竞争同一实例时取距离最小的
 */
static void fall_match_detections(const Detection_t *dets, int n_det, int match[FALL_DETECTOR_COUNT])
{
  /* 初始化: 所有实例无匹配 */
  for (int i = 0; i < FALL_DETECTOR_COUNT; i++)
    match[i] = -1;

  if (n_det <= 0)
    return;

  int n = (n_det > FALL_DETECTOR_COUNT) ? FALL_DETECTOR_COUNT : n_det;
  uint8_t det_used[FALL_DETECTOR_COUNT] = {0}; /* 检测是否已被分配 */

  /* 第一轮: 有 prev_valid 的实例与最近的检测贪心匹配 */
  for (int round = 0; round < FALL_DETECTOR_COUNT; round++)
  {
    /* 找到 (实例, 检测) 距离最小的未配对组合 */
    float best_dist = 1.0e30f;
    int best_inst = -1;
    int best_det = -1;

    for (int inst = 0; inst < FALL_DETECTOR_COUNT; inst++)
    {
      /* 只匹配有历史位置且未被占用的实例 */
      if (match[inst] >= 0)
        continue;
      if (!s_fall_det_pool[inst].prev_valid)
        continue;

      for (int d = 0; d < n; d++)
      {
        if (det_used[d])
          continue;

        float det_cx = 0.5f * (dets[d].x1 + dets[d].x2);
        float dist = fabsf(det_cx - s_fall_det_pool[inst].prev_bbox_center_x);
        if (dist < best_dist)
        {
          best_dist = dist;
          best_inst = inst;
          best_det = d;
        }
      }
    }

    if (best_inst < 0 || best_det < 0)
      break; /* 没有更多可匹配的组合 */

    match[best_inst] = best_det;
    det_used[best_det] = 1;
  }

  /* 第二轮: 剩余未分配的检测分给空闲实例 (prev_valid=false) */
  for (int d = 0; d < n; d++)
  {
    if (det_used[d])
      continue;

    /* 找一个空闲实例 */
    for (int inst = 0; inst < FALL_DETECTOR_COUNT; inst++)
    {
      if (match[inst] >= 0)
        continue;
      match[inst] = d;
      det_used[d] = 1;
      break;
    }
  }
}

void FallDetection_Init(void)
{
  memset(s_fall_det_pool, 0, sizeof(s_fall_det_pool));
  for (int i = 0; i < FALL_DETECTOR_COUNT; i++)
  {
    s_fall_det_pool[i].state = FALL_STATE_NORMAL;
  }
}

void FallDetection_Reset(void)
{
  FallDetection_Init();
}

void FallDetection_ResetInstance(int index)
{
  if (index < 0 || index >= FALL_DETECTOR_COUNT)
    return;
  memset(&s_fall_det_pool[index], 0, sizeof(s_fall_det_pool[index]));
  s_fall_det_pool[index].state = FALL_STATE_NORMAL;
}

/* 判断指定关键点是否可见 */
static bool fall_visible(const Detection_t *det, uint32_t index)
{
  return det->kpt[index][2] >= FALL_KPT_VIS_TH;
}

/* 计算左右关键对的中点 */
static bool fall_pair_center(const Detection_t *det,
                             uint32_t left_index,
                             uint32_t right_index,
                             float *center_x,
                             float *center_y)
{
  const bool left_ok = fall_visible(det, left_index);
  const bool right_ok = fall_visible(det, right_index);

  if (!left_ok && !right_ok)
    return false;

  if (left_ok && right_ok)
  {
    *center_x = 0.5f * (det->kpt[left_index][0] + det->kpt[right_index][0]);
    *center_y = 0.5f * (det->kpt[left_index][1] + det->kpt[right_index][1]);
  }
  else
  {
    const uint32_t index = left_ok ? left_index : right_index;
    *center_x = det->kpt[index][0];
    *center_y = det->kpt[index][1];
  }
  return true;
}

/* 从检测结果提取躯干特征 */
static bool fall_extract_torso(const Detection_t *det,
                               float *torso_angle_deg,
                               float *body_center_y)
{
  float shoulder_x = 0.0f, shoulder_y = 0.0f;
  float hip_x = 0.0f, hip_y = 0.0f;

  if (!fall_pair_center(det, KPT_L_SHOULDER, KPT_R_SHOULDER, &shoulder_x, &shoulder_y))
    return false;
  if (!fall_pair_center(det, KPT_L_HIP, KPT_R_HIP, &hip_x, &hip_y))
    return false;

  const float dx = hip_x - shoulder_x;
  const float dy = hip_y - shoulder_y;

  if ((fabsf(dx) < 1.0e-4f) && (fabsf(dy) < 1.0e-4f))
    return false;

  *torso_angle_deg = atan2f(fabsf(dx), fabsf(dy)) * (180.0f / RA8P1_ALGO_PI);
  *body_center_y = 0.5f * (shoulder_y + hip_y);
  return true;
}

void FallDetection_Update(const Detection_t *det, FallResult_t *result, int index)
{
  if (result == NULL)
    return;

  /* 切换到指定的跌倒检测器实例 (多人独立状态机) */
  if (index < 0 || index >= FALL_DETECTOR_COUNT)
    index = 0;
  s_fall_det = &s_fall_det_pool[index];

  /* 默认输出 */
  memset(result, 0, sizeof(*result));
  result->state = s_fall_det->state;

  /* 检测结果有效性校验 */
  const bool valid_detection =
      (det != NULL) &&
      isfinite(det->conf) &&
      (det->conf >= FALL_DETECTION_CONF_TH) &&
      isfinite(det->x1) && isfinite(det->y1) &&
      isfinite(det->x2) && isfinite(det->y2) &&
      (det->x2 > det->x1) && (det->y2 > det->y1);

  /* 无有效检测: 处理目标丢失 */
  if (!valid_detection)
  {
    s_fall_det->lost_count = sat_inc_u16(s_fall_det->lost_count);

    if (s_fall_det->lost_count >= FALL_MAX_LOST_FRAMES)
    {
      s_fall_det->prev_valid = false;
      s_fall_det->normal_history_count = 0U;

      if ((s_fall_det->state == FALL_STATE_SUSPECTED) ||
          (s_fall_det->state == FALL_STATE_CONFIRMING))
      {
        fall_reset_to_normal(true);
      }
      /* 跌倒确认后 (FALLEN/RECOVERING) 人体长时间丢失,
       * 可能是人走出画面或被永久遮挡, 30秒后自动复位取消报警,
       * 避免报警永久保持 */
      else if ((s_fall_det->state == FALL_STATE_FALLEN) ||
               (s_fall_det->state == FALL_STATE_RECOVERING))
      {
        if (s_fall_det->lost_count >= FALL_MAX_FALLEN_LOST_FRAMES)
        {
          LOG_INFO("[跌倒检测] 跌倒后人体丢失超过 30 秒, 自动复位取消报警");
          fall_reset_to_normal(true);
        }
      }
    }

    result->state = s_fall_det->state;
    result->is_suspected =
        (s_fall_det->state == FALL_STATE_SUSPECTED) ||
        (s_fall_det->state == FALL_STATE_CONFIRMING);
    result->is_fallen =
        (s_fall_det->state == FALL_STATE_FALLEN) ||
        (s_fall_det->state == FALL_STATE_RECOVERING);
    return;
  }

  /* 有效检测: 重置丢失计数 */
  result->has_person = true;
  s_fall_det->lost_count = 0U;

  /* 计算边界框宽高比 */
  const float bbox_width = det->x2 - det->x1;
  const float bbox_height = det->y2 - det->y1;
  result->aspect_ratio = bbox_width / bbox_height;

  /* 提取躯干特征 */
  float torso_angle_deg = 0.0f;
  float body_center_y = 0.0f;
  const bool torso_valid =
      fall_extract_torso(det, &torso_angle_deg, &body_center_y);

  result->torso_valid = torso_valid;
  result->torso_angle = torso_valid ? torso_angle_deg : 0.0f;

  /* 计算垂直速度 (px/s) 与归一化速度 (身高倍/s) */
  float velocity_px_s = 0.0f;
  float velocity_norm_s = 0.0f;

  if (torso_valid && s_fall_det->prev_valid)
  {
    velocity_px_s =
        (body_center_y - s_fall_det->prev_body_center_y) /
        FALL_SAMPLE_PERIOD_S;

    const float reference_height =
        fmaxf(1.0f,
              0.5f * (bbox_height + s_fall_det->prev_bbox_height));
    velocity_norm_s = velocity_px_s / reference_height;
  }

  result->vertical_velocity = velocity_px_s;
  result->vertical_velocity_norm = velocity_norm_s;

  /* 更新运动历史 */
  if (torso_valid)
  {
    s_fall_det->prev_body_center_y = body_center_y;
    s_fall_det->prev_bbox_height = bbox_height;
    s_fall_det->prev_bbox_center_x = 0.5f * (det->x1 + det->x2);
    s_fall_det->prev_valid = true;
  }
  else
  {
    s_fall_det->prev_valid = false;
  }

  /* ===== 姿态判定 ===== */
  const bool normal_posture =
      torso_valid &&
      (torso_angle_deg <= FALL_TORSO_NORMAL_TH_DEG) &&
      (result->aspect_ratio <= FALL_ASPECT_NORMAL_MAX);

  const bool horizontal_posture =
      torso_valid &&
      (torso_angle_deg >= FALL_TORSO_HORIZONTAL_TH_DEG) &&
      (result->aspect_ratio >= FALL_ASPECT_HORIZONTAL_TH);

  const bool fast_downward_motion =
      torso_valid &&
      (velocity_norm_s >= FALL_DROP_SPEED_NORM_TH);

  /* ===== 跌倒检测协同: 通知B舵机冻结 =====
   * 检测到快速下降瞬间, 通知 sg90.c 冻结B舵机垂直跟踪 1 秒,
   * 让画面不动, 避免摄像头跟随削弱 velocity_px_s 估计;
   * 冻结期间若检测到横躺姿态, 可立即判定跌倒 (见下方快捷路径)
   */
  if (fast_downward_motion)
  {
    SG90_NotifyFastDownwardMotion();
  }

  // /* ===== 声音触发后 2 秒窗口内: 简化判定 (检测到横躺即跌倒, 跳过状态机) =====
  //  * 声音触发后舵机转动, 画面剧烈变化导致速度估计失真,
  //  * 2 秒窗口内跳过 "快速下降 -> 疑似 -> 连续8帧确认" 流程,
  //  * 直接用横躺姿态 (躯干角度≥60° 且 宽高比≥1.2) 判定跌倒。
  //  */
  // if (SG90_IsSoundControllingServo() && horizontal_posture)
  // {
  //   if (s_fall_det->state != FALL_STATE_FALLEN)
  //   {
  //     s_fall_det->state = FALL_STATE_FALLEN;
  //     s_fall_det->recover_count = 0U;
  //     LOG_INFO("[跌倒检测] 声音控制期间确认跌倒! 角度=%.1f 宽高比=%.2f",
  //              (double)torso_angle_deg, (double)result->aspect_ratio);
  //   }
  // }

  /* ===== B舵机慢速恢复期间的横躺立即判定 (快捷路径) =====
   * 检测到快速下降后:
   *   1) B舵机冻结 1 秒 → 画面不动 → 走正常状态机逻辑 (SUSPECTED→CONFIRMING→FALLEN)
   *   2) 冻结结束后, B舵机缓慢向下移动将人拉回中心 → 慢速恢复期 2 秒
   * 慢速恢复期间画面缓慢下移, 若此时检测到横躺姿态,
   * 直接判定跌倒, 跳过 "SUSPECTED → CONFIRMING 连续8帧" 流程,
   * 因为快速下降+横躺的组合已足够确认跌倒, 无需再等 1.07s。
   * 注意: 仅在非 FALLEN/RECOVERING 状态下触发, 避免重复进入。
   */
  if (SG90_IsBSlowRecover() && horizontal_posture &&
      (s_fall_det->state != FALL_STATE_FALLEN) &&
      (s_fall_det->state != FALL_STATE_RECOVERING))
  {
    s_fall_det->state = FALL_STATE_FALLEN;
    s_fall_det->recover_count = 0U;
    s_fall_det->confirm_count = 0U;
    s_fall_det->suspect_age_count = 0U;
    LOG_INFO("[跌倒检测] B舵机慢速恢复期间确认跌倒! 角度=%.1f 宽高比=%.2f 归一化速度=%.2f",
             (double)torso_angle_deg, (double)result->aspect_ratio,
             (double)velocity_norm_s);

    result->state = s_fall_det->state;
    result->is_fallen = true;
    return;
  }

  /* ===== 状态机转移 ===== */
  switch (s_fall_det->state)
  {
  case FALL_STATE_NORMAL:
  {
    const bool had_normal_history =
        s_fall_det->normal_history_count >=
        FALL_MIN_NORMAL_HISTORY_FRAMES;

    if (normal_posture)
    {
      s_fall_det->normal_history_count =
          sat_inc_u16(s_fall_det->normal_history_count);
    }
    else if (!fast_downward_motion && !horizontal_posture)
    {
      s_fall_det->normal_history_count = 0U;
    }

    if (fast_downward_motion &&
        (had_normal_history ||
         (s_fall_det->normal_history_count >=
          FALL_MIN_NORMAL_HISTORY_FRAMES)))
    {
      s_fall_det->state = FALL_STATE_SUSPECTED;
      s_fall_det->suspect_age_count = 0U;
      s_fall_det->confirm_count = 0U;
    }
    break;
  }

  case FALL_STATE_SUSPECTED:
    s_fall_det->suspect_age_count =
        sat_inc_u16(s_fall_det->suspect_age_count);

    if (horizontal_posture)
    {
      s_fall_det->state = FALL_STATE_CONFIRMING;
      s_fall_det->confirm_count = 1U;
    }
    else if (normal_posture ||
             (s_fall_det->suspect_age_count >=
              FALL_SUSPECT_TIMEOUT_FRAMES))
    {
      fall_reset_to_normal(false);
      s_fall_det->normal_history_count =
          normal_posture ? 1U : 0U;
    }
    break;

  case FALL_STATE_CONFIRMING:
    s_fall_det->suspect_age_count =
        sat_inc_u16(s_fall_det->suspect_age_count);

    if (horizontal_posture)
    {
      s_fall_det->confirm_count =
          sat_inc_u16(s_fall_det->confirm_count);

      if (s_fall_det->confirm_count >= FALL_CONFIRM_FRAMES)
      {
        s_fall_det->state = FALL_STATE_FALLEN;
        s_fall_det->recover_count = 0U;
        LOG_INFO("[跌倒检测] 确认跌倒! 角度=%.1f 宽高比=%.2f 归一化速度=%.2f",
                 (double)torso_angle_deg, (double)result->aspect_ratio,
                 (double)velocity_norm_s);
      }
    }
    else
    {
      s_fall_det->confirm_count = 0U;

      if (normal_posture ||
          (s_fall_det->suspect_age_count >=
           FALL_SUSPECT_TIMEOUT_FRAMES))
      {
        fall_reset_to_normal(false);
        s_fall_det->normal_history_count =
            normal_posture ? 1U : 0U;
      }
      else
      {
        s_fall_det->state = FALL_STATE_SUSPECTED;
      }
    }
    break;

  case FALL_STATE_FALLEN:
    if (normal_posture)
    {
      s_fall_det->state = FALL_STATE_RECOVERING;
      s_fall_det->recover_count = 1U;
    }
    break;

  case FALL_STATE_RECOVERING:
    if (normal_posture)
    {
      s_fall_det->recover_count =
          sat_inc_u16(s_fall_det->recover_count);

      if (s_fall_det->recover_count >= FALL_RECOVER_FRAMES)
      {
        fall_reset_to_normal(false);
        s_fall_det->normal_history_count = 1U;
        LOG_INFO("[跌倒检测] 已恢复正常");
      }
    }
    else if (horizontal_posture)
    {
      s_fall_det->state = FALL_STATE_FALLEN;
      s_fall_det->recover_count = 0U;
    }
    else
    {
      s_fall_det->recover_count = 0U;
    }
    break;

  default:
    fall_reset_to_normal(true);
    break;
  }

  /* 输出最终状态 */
  result->state = s_fall_det->state;
  result->is_suspected =
      (s_fall_det->state == FALL_STATE_SUSPECTED) ||
      (s_fall_det->state == FALL_STATE_CONFIRMING);
  result->is_fallen =
      (s_fall_det->state == FALL_STATE_FALLEN) ||
      (s_fall_det->state == FALL_STATE_RECOVERING);
}
