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

// NPU unit addresses
#include "sub_0000_tensors.h"

// Arenas for NPU units
extern uint8_t sub_0000_arena_dscnn[kArenaSize_sub_0000_dscnn];

// Buffers
extern int8_t buf_StatefulPartitionedCall_1_0_70044_dscnn[7];


void RunModel_dscnn(bool clean_outputs);

  // Model input pointers
int8_t* GetModelInputPtr_serving_default_keras_tensor_0_dscnn();

  // Model output pointers
int8_t* GetModelOutputPtr_StatefulPartitionedCall_1_0_70044_dscnn();

/* ============================================================ */
/* DSCNN 音频分类运行接口                                        */
/* ============================================================ */

/* DSCNN 输出类别 */
#define DSCNN_NUM_CLASSES  (7)
#define DSCNN_INPUT_SIZE   (3920)  /* 98 x 40 x 1 */

/* DSCNN 输出反量化参数 (来自 json/quantization_params.json) */
#define DSCNN_OUTPUT_SCALE       (0.00390625f)
#define DSCNN_OUTPUT_ZERO_POINT  (-128)

/* DSCNN 分类结果 */
typedef struct
{
  int   top_class;        /* 概率最大的类别索引 (0-6) */
  float top_prob;         /* 最大概率值 (0-1) */
  float probs[DSCNN_NUM_CLASSES]; /* 全部类别概率 */
} DSCNN_Result_t;

/* 类别名称 */
extern const char *const dscnn_class_names[DSCNN_NUM_CLASSES];

/**
 * @brief 初始化 DSCNN 模型运行环境
 */
void DSCNN_Run_Init(void);

/**
 * @brief DSCNN 主循环 (非阻塞, 需在主循环中持续调用)
 *        通过 i2s_audio_data_get_feature_1_flag() 判断数据就绪
 *        就绪后拷贝 g_feature_1 -> 模型输入 -> 推理 -> 输出结果
 * @param result 输出: 分类结果 (NULL 时不输出)
 * @return 1-执行了推理, 0-未执行 (数据未就绪)
 */
int8_t DSCNN_Run_Loop(DSCNN_Result_t *result);
