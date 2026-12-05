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
#include <stdbool.h>

// NPU unit addresses
#include "sub_0000_tensors.h"
#include "sub_0002_tensors.h"

// Arenas for NPU units
extern uint8_t sub_0000_arena[kArenaSize_sub_0000];
extern uint8_t sub_0002_arena[kArenaSize_sub_0002];

void RunModel(bool clean_outputs);

// Model input pointers
int8_t *GetModelInputPtr_serving_default_args_0();

// Model output pointers
int8_t *GetModelOutputPtr_serving_default_output_0_output_70517();

/**
 * @brief  摄像头 RGB888 数据预处理为模型 int8 输入
 * @param  rgb888  摄像头 RGB888 缓冲区 (NHWC: HxWxC, uint8)
 * @param  width   图像宽度(像素)
 * @param  height  图像高度(行数)
 * @return 0-成功, -1-失败
 * @note   需先调用 Model_Init()
 *         模型输入: NHWC int8 [1, 192, 256, 3], 摄像头需为 256x192
 *         量化参数: scale=0.00389302, zero_point=-128
 *         量化公式: q = round(rgb/255/scale) + (-128), 饱和到 [-128, 127]
 *         采用 Q16 定点实现, 避免浮点开销
 */
int Model_PreprocessFromRGB888(const uint8_t *rgb888, uint32_t width, uint32_t height);

/**
 * @brief 初始化模型: 打开NPU + 从W25Q256加载sub_0000_model_data到SDRAM
 * @return 0-成功, -1-失败
 * @note  需在W25Q256_Init()之后调用
 */
int Model_Init(void);

/**
 * @brief 运行模型推理
 * @param clean_outputs 是否清零输出缓冲区
 * @return 0-成功, -1-失败
 */
int Model_Run(bool clean_outputs);

/* ============================================================ */
/* 后处理数据结构与接口                                          */
/* ============================================================ */

#define NUM_KEYPOINTS (17)  /* COCO 17 关键点 */
#define MAX_DETECTIONS (32) /* 最多保留检测数 */

/* 单个检测结果 (全部为原图像素坐标) */
typedef struct Detection_t
{
    float x1, y1, x2, y2;        /* 边界框 xyxy */
    float conf;                  /* 框置信度 (已 sigmoid) */
    float kpt[NUM_KEYPOINTS][3]; /* 17 关键点 (x, y, vis) */
} Detection_t;

/* 后处理参数 */
typedef struct
{
    float conf_thr;       /* 置信度阈值 (典型 0.25) */
    float iou_thr;        /* NMS IoU 阈值 (典型 0.5) */
    float kpt_thr;        /* 关键点可见度阈值 (典型 0.3) */
    int img_w;            /* 模型输入宽度 (256) */
    int img_h;            /* 模型输入高度 (192) */
    float letterbox_r;    /* letterbox 缩放系数 (无 padding 时 =1) */
    float letterbox_left; /* letterbox 左填充 (无 padding 时 =0) */
    float letterbox_top;  /* letterbox 上填充 (无 padding 时 =0) */
} PostProcessParams_t;

/**
 * @brief  模型输出后处理: 反量化 + 置信度筛选 + NMS + 坐标还原
 * @param  raw_output       模型 int8 原始输出 ([1, 56, 1008])
 * @param  params           后处理参数 (NULL 则用默认值)
 * @param  detections       输出: 检测结果数组 (调用方分配, 容量 MAX_DETECTIONS)
 * @param  num_detections   输出: 实际检测数
 * @return 0-成功, -1-失败
 * @note   输出量化参数: scale=0.00587358, zero_point=-119
 *         输出已融合 sigmoid (obj/vis 不要再 sigmoid)
 *         坐标已归一化 (x 类除以 W=256, y 类除以 H=192)
 */
int Model_PostProcess(const int8_t *raw_output,
                      const PostProcessParams_t *params,
                      Detection_t *detections,
                      int *num_detections);

/**
 * @brief  获取默认后处理参数 (无 letterbox, 直接 256x192 输入)
 */
void Model_GetDefaultPostParams(PostProcessParams_t *params);

/**
 * @brief  在 ST7735S 屏幕上绘制检测结果 (与 ST7735S_DrawRGB888Scaled 旋转方式一致)
 * @param  dets       检测结果数组
 * @param  n          检测数
 * @param  src_w      原图宽度 (与 ST7735S_DrawRGB888Scaled 一致, 256)
 * @param  src_h      原图高度 (与 ST7735S_DrawRGB888Scaled 一致, 192)
 * @param  kpt_thr    关键点可见度阈值 (小于此值不绘制)
 * @note   坐标映射: 屏幕 x <- 图像 y (旋转 90 度横屏显示)
 *         屏幕 sx = orig_y * ST7735S_WIDTH  / src_h
 *         屏幕 sy = orig_x * ST7735S_HEIGHT / src_w
 */
void Model_DrawDetections(const Detection_t *dets, int n,
                          int src_w, int src_h, float kpt_thr);

/**
 * @brief  main
 */
void Model_Run_Mian_Init();
int8_t Model_Run_Mian_Loop();

/* ============================================================ */
/* 异步 NPU 流水线 (CEU连续捕获 + NPU异步推理 + 主循环显示)      */
/* ============================================================ */

/* 流水线状态 */
typedef enum
{
    NPU_PIPELINE_IDLE = 0,       /* 空闲, 等待新帧 */
    NPU_PIPELINE_STAGE0_RUNNING, /* sub_0000 NPU 异步运行中 */
    NPU_PIPELINE_STAGE0_DONE,    /* sub_0000 完成, 待主循环做 CPU 阶段 + 启动 sub_0002 */
    NPU_PIPELINE_STAGE2_RUNNING, /* sub_0002 NPU 异步运行中 */
    NPU_PIPELINE_ALL_DONE,       /* 全部完成, 待主循环后处理 + 显示 */
} NpuPipelineState_t;

extern volatile NpuPipelineState_t g_npu_pipeline_state;

/**
 * @brief  启动异步推理: 预处理 + sub_0000 async
 *         主循环在帧就绪时调用, NPU 后台运行 sub_0000
 * @return 0-成功, -1-失败
 */
int Model_RunAsync_Start(const uint8_t *yuv_buf);

/**
 * @brief  继续异步推理: ethosu_wait(sub_0000) + CPU阶段 + sub_0002 async
 *         主循环在 STAGE0_DONE 时调用
 * @return 0-成功, -1-失败
 */
int Model_RunAsync_Continue(void);

/**
 * @brief  完成异步推理: ethosu_wait(sub_0002)
 *         主循环在 ALL_DONE 时调用, 之后做后处理 + 显示
 * @return 0-成功, -1-失败
 */
int Model_RunAsync_Finalize(void);

/**
 * @brief  异步流水线主循环 (参考 Model_Run_Mian_Loop 封装)
 *         每次调用推进流水线一步, 非阻塞
 * @return 1-完成一帧处理, 0-流水线进行中, -1-出错
 */
int8_t Model_RunAsync_Loop(void);

/* ============================================================ */
/* 跌倒检测 (基于状态机, 数据频率 7.5Hz / 133ms)                  */
/* ============================================================ */

/* 跌倒检测状态 (五状态) */
typedef enum
{
    FALL_STATE_NORMAL = 0,  /* 正常站立/坐立 */
    FALL_STATE_SUSPECTED,   /* 疑似跌倒: 检测到快速下降 */
    FALL_STATE_CONFIRMING,  /* 确认中: 持续水平姿态 */
    FALL_STATE_FALLEN,      /* 已跌倒: 确认完成 */
    FALL_STATE_RECOVERING,  /* 恢复中: 告警保持至恢复完成 */
} FallState_t;

/* 跌倒检测结果 */
typedef struct
{
    FallState_t state;              /* 当前状态 */
    float torso_angle;              /* 躯干角度 (度, 0=站立, 90=横躺) */
    float aspect_ratio;             /* 边界框宽高比 (w/h, <1站立, >1横躺) */
    float vertical_velocity;        /* 垂直速度 (px/s, 正=向下) */
    float vertical_velocity_norm;   /* 归一化速度 (身高倍/s) */
    bool has_person;                /* 本帧是否检测到人 */
    bool torso_valid;               /* 躯干特征是否有效 */
    bool is_suspected;              /* 是否处于疑似/确认中 */
    bool is_fallen;                 /* 是否跌倒 (含恢复中) */
} FallResult_t;

/**
 * @brief 初始化跌倒检测器 (复位状态机)
 */
void FallDetection_Init(void);

/**
 * @brief 重置跌倒检测器 (等同 Init)
 */
void FallDetection_Reset(void);

/**
 * @brief  重置指定实例的跌倒检测器 (人数减少时清空多余实例)
 * @param  index  实例索引 [0, FALL_DETECTOR_COUNT-1]
 */
void FallDetection_ResetInstance(int index);

/**
 * @brief  更新跌倒检测状态机 (7.5Hz, 平均每 133ms 调用一次)
 * @param  det     模型检测结果 (NULL 表示未检测到人)
 * @param  result  输出: 跌倒检测结果
 * @param  index   跌倒检测器实例索引 [0,2], 对应概率最高的3人
 *                 每个实例维护独立状态机, 任一实例检测到跌倒即为跌倒
 * @note   基于躯干角度 + 归一化垂直速度 + 边界框宽高比综合判断
 *         状态转移:
 *           NORMAL    -> SUSPECTED:  快速下降 且 已有正常姿态历史 (≥3帧)
 *           SUSPECTED -> CONFIRMING: 进入水平横倒姿态
 *           SUSPECTED -> NORMAL:    恢复正常姿态 或 超时 (1.0s)
 *           CONFIRMING-> FALLEN:    水平姿态持续 8 帧 (约1.07s)
 *           CONFIRMING-> SUSPECTED: 水平姿态中断 (但未超时)
 *           CONFIRMING-> NORMAL:    恢复正常姿态 或 超时
 *           FALLEN    -> RECOVERING: 恢复正常姿态
 *           RECOVERING-> NORMAL:    正常姿态持续 8 帧 (约1.07s)
 *           RECOVERING-> FALLEN:    再次进入水平姿态
 */
void FallDetection_Update(const Detection_t *det, FallResult_t *result, int index);
