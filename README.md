# 基于 RA8P1 的多模态居家安全监护系统

[English](README.en.md) | **简体中文**

面向独居人群居家安全场景的多模态感知与告警系统。以瑞萨 RA8P1 双核异构 MCU 为控制核心，融合视觉姿态估计、声学事件识别、声源方位估计与环境传感四类感知通道，通过 MQTT 消息总线贯通 ESP8266 通信网关、微信小程序客户端与串口屏本地终端，实现对跌倒、燃气泄漏、火灾、玻璃破损、异常位移等风险的实时监测、分级告警与远程干预。

---

## 1. 系统总体架构

系统采用「端—边—云」三层结构。边缘侧以双核 MCU 承担全部感知与推理负载，云侧仅作消息中继，不参与实时判定，以此保证断网工况下的核心告警能力不受影响。

```
┌─────────────────────────────────────────────────────────────────────┐
│  应用层  微信小程序客户端（10 页面）  ·  串口屏本地终端（DGUS/T5L）      │
└──────────────────────────┬──────────────────────────────────────────┘
                           │ MQTT over WebSocket/TLS (8084)  ·  UART
                           ▼
┌─────────────────────────────────────────────────────────────────────┐
│  网络层  EMQX Broker  ←→  ESP8266 网关（WiFi 接入 / NTP 授时 / 桥接）  │
└──────────────────────────┬──────────────────────────────────────────┘
                           │ UART 115200 8N1
                           ▼
┌─────────────────────────────────────────────────────────────────────┐
│  边缘层  RA8P1 双核异构平台（Cortex-M85 @1GHz + Cortex-M33）           │
│                                                                     │
│  ┌────────────────────────────┐  ┌────────────────────────────────┐ │
│  │ CPU0 — 感知推理主核         │  │ CPU1 — 环境告警从核             │ │
│  │  · MIPI-CSI 图像采集        │  │  · 多路 I²C 传感轮询            │ │
│  │  · NPU 姿态估计（Ethos-U55）│  │  · ADC 气体浓度换算             │ │
│  │  · DSCNN 声学分类           │  │  · 4G 短信告警下发              │ │
│  │  · GCC-PHAT 声源方位估计    │  │  · 串口屏交互                   │ │
│  │  · 二维云台伺服             │  │  · 系统状态机与阈值管理          │ │
│  └────────────────────────────┘  └────────────────────────────────┘ │
│                    ↕ IPC 信号量 / 消息 / 共享内存                     │
└─────────────────────────────────────────────────────────────────────┘
```

### 1.1 双核任务划分

任务划分遵循「计算密集与 I/O 密集分离」原则，避免传感轮询阻塞推理流水线。

| 维度 | CPU0（Cortex-M85） | CPU1（Cortex-M33） |
|---|---|---|
| 定位 | 感知推理主核 | 环境告警从核 |
| 计算负载 | NPU 推理、DSP 变换、云台伺服 | 传感轮询、协议解析、状态机 |
| 外设 | MIPI-CSI、I²S、GPT(PWM)、SPI | I²C ×4、ADC、UART ×5 |
| 实时性要求 | 帧同步，7.5 Hz 硬节拍 | 100 ms 软节拍 |
| 核间通信 | IPC 消息（事件上报） | 共享内存（图像、配置） |

核间同步由 FSP IPC 模块的信号量与消息队列承担；图像数据经共享内存区传递，避免大块数据拷贝。共享区采用魔数校验（`0x4A504547`，"JPEG"）与有效标志位，防止跨核读取到未完成写入的帧。

---

## 2. 硬件组成

| 类别 | 器件 | 接口 | 关键参数 |
|---|---|---|---|
| 主控 | R7KA8P1KFLCAC（Cortex-M85 1 GHz + Cortex-M33 250 MHz） | — | 1 MB MRAM / 2 MB ECC SRAM，内置 Ethos-U55 NPU（256 GOPS @500 MHz） |
| 图像传感 | OV5640 | MIPI-CSI2 / I²C | 输出 256×192 @ 7.5 fps |
| 声学采集 | INMP441 ×2 | I²S | 16 kHz / 16 bit 双通道同步采样 |
| 音频回放 | PCM5102 | I²S | TTS 语音提示 |
| 云台 | SG90 ×2 | GPT PWM | 水平 ±90°，垂直 ±45° |
| 姿态传感 | MPU6050 | I²C @0x68 | ±2 g / ±250 °/s，20 Hz |
| 温湿度 | AHT20 | I²C | ±0.3 ℃ / ±2 %RH |
| 照度 | BH1750 | I²C | 1–65535 lx |
| 可燃气体 | MQ-2 | ADC12 | 经负载电阻分压换算浓度 |
| 4G 通信 | ML307C | UART | SMS 告警 |
| 通信网关 | ESP-12E（ESP8266） | UART | WiFi 2.4 GHz / TLS 1.2 |
| 本地显示 | 串口屏（DGUS） | UART | 变量地址驱动 |
| 外部存储 | W25Q256 | OSPI | 64 MB，模型与跌倒截图持久化 |
| 外部内存 | W9812G2KB | SDRAM | 64 MB，NPU arena 与图像缓冲 |

---

## 3. 感知通道实现

### 3.1 视觉通道：姿态估计与跌倒判定

视觉链路为「采集—推理—后处理—判定」四级流水，采用双缓冲 ping-pong 机制实现采集与推理并行，规避帧间等待。

**推理配置**

| 项目 | 取值 |
|---|---|
| 模型 | YOLOv8n-pose（INT8 量化） |
| 输入张量 | NHWC `[1, 192, 256, 3]`，int8 |
| 输出 | 17 关键点 + 检测框 |
| 推理单元 | Ethos-U55 NPU（异步调用） |
| 帧率 | 7.5 fps（PCLK ≈ 28 MHz） |
| 单帧时延 | < 90 ms |
| 权重存放 | W25Q256，启动时加载至 SDRAM |

**跌倒判定状态机**

判定不依赖单一阈值，而是采用五态有限状态机，以「快速下降 + 持续水平姿态」双条件抑制误报（如坐下、弯腰）。

```
                    ┌──────────┐
       ┌───────────→│  NORMAL  │←───────────┐
       │            └────┬─────┘            │
       │  躯干角<30°      │ 下降速度>0.6 H/s  │ 躯干角<30°
       │  且宽高比<1.10   │                  │ 持续 1.0 s
       │                 ▼                  │
       │            ┌──────────┐            │
       │            │ SUSPECTED│            │
       │            └────┬─────┘       ┌────┴─────┐
       │      1.0 s 内未  │  持续水平     │RECOVERING│
       │      转入确认    │  姿态 1.0 s   └────┬─────┘
       │                 ▼                  │
       │            ┌──────────┐            │
       └────────────│CONFIRMING│            │
                    └────┬─────┘            │
                         │ 确认完成          │
                         ▼                  │
                    ┌──────────┐            │
                    │  FALLEN  │────────────┘
                    └──────────┘  姿态恢复
```

| 判据 | 阈值 | 说明 |
|---|---|---|
| 检测框置信度 | 0.25 | 低于此值丢弃 |
| 关键点可见度 | 0.30 | 参与躯干计算的准入条件 |
| 躯干横倒角 | ≥ 60° | 判定为水平姿态 |
| 躯干正常角 | < 30° | 判定为直立姿态 |
| 宽高比横倒 | ≥ 1.20 | 辅助判据 |
| 宽高比正常 | < 1.10 | 辅助判据 |
| 归一化下降速度 | > 0.6 身高/s | 触发疑似跌倒 |
| 正常姿态历史 | 3 帧（0.40 s） | 状态机准入前提 |
| 疑似超时 | 8 帧（1.00 s） | 超时回退 NORMAL |
| 确认帧数 | 8 帧（1.00 s） | 持续水平姿态确认 |
| 恢复帧数 | 8 帧（1.00 s） | 姿态恢复确认 |
| 目标丢失上限 | 5 帧（0.60 s） | 短时遮挡容忍 |
| 跌倒后丢失上限 | 225 帧（30 s） | 超时自动复位 |

**多人支持**：状态机实例池预置 3 个独立实例，通过边界框中心 x 坐标进行跨帧目标匹配（最近邻关联），支持最多 3 人并行跌倒监测。

> 模型结构、量化参数、转换链路与内存布局详见[第 4 章](#4-模型与转换)。

### 3.2 声学通道：事件分类与声源定位

**特征提取**

| 参数 | 取值 |
|---|---|
| 采样率 | 16 kHz |
| 窗长 / 帧移 | 480 / 160 采样点（30 ms / 10 ms） |
| FFT 点数 | 512 |
| Mel 滤波器组 | 40 通道 |
| 帧数 | 98 |
| 频率范围 | 20 – 7600 Hz |
| 特征张量 | `[1, 98, 40, 1]`，log-Mel |
| 数值稳定项 | ε = 1×10⁻⁶ |

**分类模型**

DSCNN（Depthwise Separable CNN），INT8 量化，输入 3920 元素（98×40×1），输出 7 类：

| 索引 | 类别 | 语义 | 联动动作 |
|---|---|---|---|
| 0 | `alarm` | 呼救 / 报警声 | 上报事件，触发告警 |
| 1 | `break` | 玻璃破损声 | 上报事件 |
| 2 | `guandeng` | 「关灯」指令 | 关闭 LED |
| 3 | `help` | 求救语音 | 上报 SOS 事件 |
| 4 | `kaideng` | 「开灯」指令 | 点亮 LED |
| 5 | `silence` | 静音 / 无事件 | 忽略 |
| 6 | `unknown` | 未知声学事件 | 忽略 |

输出反量化：`real = (int8 - zero_point) × scale`，其中 `zero_point = -128`、`scale = 0.00390625`（即 1/256）。单帧推理时延 < 1 ms。

**声源方位估计**

采用 GCC-PHAT（广义互相关—相位变换）估计双麦时延，经远场几何关系换算入射角。

| 参数 | 取值 |
|---|---|
| 算法 | GCC-PHAT（基于 CMSIS-DSP RFFT，float32） |
| 麦克风间距 d | 0.08 m |
| 最大理论时延 | 0.256 ms |
| 峰值置信下限 | 0.02 |
| 静音帧处理 | 返回 360.0°（无效标志） |

换算关系：路径差 Δl = d·sinθ，时延 τ = Δl / c，故 θ = arcsin(τ·c / d)。τ = 0 对应声源正前方，输出范围 [−90°, 90°]，正值表示声源偏向 sig1 一侧。

**云台联动策略**：检测到异常高音量声学事件时，依据方位角驱动二维云台转向声源，触发视觉通道复核，形成「听—看」跨模态验证，显著降低单一通道误报率。

> 模型结构、逐通道标准化参数与转换链路详见[第 4 章](#4-模型与转换)。

### 3.3 环境通道：多传感融合

CPU1 以 100 ms 节拍轮询四类传感，融合判定环境风险。

| 传感 | 采集量 | 判据 | 关联事件 |
|---|---|---|---|
| MQ-2 | 可燃气体浓度 | > `smoke_threshold`（默认 300 ppm） | `gas_leak` |
| AHT20 | 温度 | > `temp_fire`（默认 50 ℃） | `fire` |
| AHT20 | 温度 | 超出 [`temp_L`, `temp_H`]（默认 20–40 ℃） | `temp_outside` |
| BH1750 | 照度 | 超上限，影响成像 | `light_high` |
| MPU6050 | 姿态角 + Z 轴加速度 | 见下表 | `move` |

**MPU6050 位移检测**

采用基线差分法：上电后采集 50 次（2.5 s）建立静止基线，此后以滑动滤波后的 roll/pitch 与 Z 轴加速度相对基线偏差作为判据。

| 参数 | 取值 | 说明 |
|---|---|---|
| 采样周期 | 50 ms（20 Hz） | — |
| 基线样本数 | 50（2.5 s） | 上电自校准 |
| 倾角偏差阈值 | 5.0° | roll/pitch 相对基线 |
| 加速度偏差阈值 | 800 LSB（≈0.1 g） | Z 轴线性加速度 |
| 进入移动状态 | 连续 3 次（150 ms） | 快触发 |
| 退出移动状态 | 连续 10 次（500 ms） | 慢释放，抑制抖动 |

### 3.4 跨模态协同逻辑

单一通道的判定结果并非直接上报，而是经过协同仲裁：

| 场景 | 主导通道 | 协同通道 | 仲裁逻辑 |
|---|---|---|---|
| 跌倒 | 视觉 | 声学 | 视觉确认跌倒 → 声学方位 → 云台复核 |
| 呼救 | 声学 | 视觉 | 识别 `alarm`/`help` → 云台转向 → 姿态复核 |
| 火灾 | 环境 | 视觉 | 温度超阈 → 视觉确认烟雾/明火迹象 |
| 燃气泄漏 | 环境 | — | 浓度超阈直接上报（时效优先） |
| 设备位移 | 环境 | — | 姿态偏移 + 加速度突变 |

---

## 4. 模型与转换

本章说明视觉与声学两个模型的结构、量化参数、转换链路与内存布局。工程内的推理代码由 RUHMI AI Compiler 自动生成，非手写实现。

### 4.1 模型清单

| 模型 | 任务 | 输入张量 | 输出 | 源文件 | 体积 |
|---|---|---|---|---|---|
| YOLOv8n-pose | 人体姿态估计 | NHWC `[1, 192, 256, 3]` int8 | 17 关键点 + 检测框 | `yolov8n-pose_int8_io_256x192_fixed_notrans.tflite` | 3.46 MB |
| DS-CNN | 声学事件分类 | NHWC `[1, 98, 40, 1]` int8 | 7 类 logits | `ds_cnn_model_int8.tflite` | 92 KB |

两个模型均为 **INT8 全整数量化**（`is_quantized: true`），权重与激活均为 int8，不依赖浮点回退。

### 4.2 转换链路

模型经由瑞萨 **RUHMI AI Compiler** 转换为 NPU 可执行的命令流，调用入口为 e² studio 插件 `renesas_aicompiler_caller/cli.py`。

| 组件 | 版本 | 作用 |
|---|---|---|
| mera | 2.6.0+pkg.4815 | 模型解析、算子切分（NPU / Host CPU） |
| ethos-u-vela | 4.2.0 | 编译为 Ethos-U55 命令流 |
| tflite | 2.18.0 | TFLite 解析后端 |
| onnx | 1.17.0 | ONNX 解析后端（本项目未使用） |
| 目标加速器 | ethos-u55 | — |

处理流程：

```
TFLite(INT8)
  → mera 解析计算图，判定算子归属（NPU 可加速 / 需 Host CPU 回退）
  → Vela 编译为 NPU 命令流，计算 arena 需求
  → 生成 sub_XXXX_command_stream.c / sub_XXXX_model_data.c / sub_XXXX_invoke.c
```

转换记录保存在 `RA8P1_Multicore_CPU0/conversion_results/`，含完整日志与中间配置，可用于复现。

### 4.3 张量量化参数

**YOLOv8n-pose**

| 项 | 输入 | 输出 |
|---|---|---|
| scale | 0.00389302 | 0.00587358 |
| zero_point | −128 | −119 |
| dtype | int8 | int8 |

输入量化公式：`q = round((rgb / 255) / scale) + zero_point`，即先将 8 bit RGB 归一化至 [0, 1]，再按量化参数转换为 int8。实现见 `src/model/model.c`。

**DS-CNN**

| 项 | 输入 | 输出 |
|---|---|---|
| scale | 0.03136763349175453 | 0.00390625 |
| zero_point | 9 | −128 |

输入量化公式：`q = round(x / scale) + zero_point`，其中 `x` 为逐通道标准化后的 log-Mel 值：

```
x' = (x − mean[i]) / std[i]     i ∈ [0, 39]
```

40 组逐通道 `mean` / `std` 常数内置于 `src/Hardware/inmp441_i2s.c`，原始参数见 `json/normalization_params.json`。标准化在特征域进行，而非全局归一化，用于消除各 Mel 频带的静态偏置差异。

### 4.4 NPU 内存布局

| 模型 | 子图 | 执行单元 | 权重 | Arena | 存放方式 |
|---|---|---|---|---|---|
| YOLO | `sub_0000` | Ethos-U55 NPU | 2,923,200 B | 398,560 B | W25Q256 @`0x000000` → 启动时载入 SDRAM |
| YOLO | `sub_0001` | Cortex-M85（Host） | — | 9 B | 编译内嵌（`compute_sub_0001.c`） |
| YOLO | `sub_0002` | Ethos-U55 NPU | 6,352 B | 1,342,656 B | `.sdram_from_flash` 段 |
| DS-CNN | `sub_0000` | Ethos-U55 NPU | 77,312 B | 48,704 B | 编译内嵌常量数组 |

**YOLO 权重不驻留 Flash 执行。** `Model_Init()` 以 4 KB 为单位，将 2.79 MB 权重从 W25Q256 搬运至 SDRAM 的 `.sdram_nocache` 区（避免与 D-Cache 一致性维护冲突），再由 NPU 直接读取。此设计使 Flash 容量不受 NPU arena 挤压，代价是约 2.8 MB SDRAM 常驻占用。

**YOLO 被切分为三段执行。** Vela 将 Ethos-U55 无法加速的算子剥离至主机端，形成 `NPU → Host CPU → NPU` 的交错结构。其中 `sub_0001` 即主机端计算段，其 C 实现位于 `compute_sub_0001.c`，由 `Model_Run` 在两次 NPU 调用之间同步执行：

| 子图 | 承接算子 | 说明 |
|---|---|---|
| `sub_0000` | Backbone / Neck | 卷积主干与特征融合，NPU 加速 |
| `sub_0001` | `NormalizeCoords` + `DFL` | 坐标归一化与 Distribution Focal Loss，这两个算子在 Ethos-U55 上无对应指令，回退 Cortex-M85 执行；张量尺寸 `[1,4,16,1008]`，计算本身极轻，arena 仅 9 B |
| `sub_0002` | Pose Head 剩余部分 | 回 NPU 完成最终输出 |

DS-CNN 结构简单，全部算子均可映射至 NPU，编译为单一子图。

NPU arena 合计约 1.71 MB，全部位于外部 SDRAM（W9812G2KB，64 MB）。

### 4.5 部署约束

| 约束 | 说明 |
|---|---|
| 输入尺寸对齐 | YOLO 固定接受 256×192（宽×高）。摄像头 CEU 直接输出该分辨率，代码按无 letterbox 方式将整帧送入网络，故不涉及坐标逆变换 |
| 音频片段长度 | DS-CNN 期望 98 帧 × 40 Mel，对应 16000 采样点（1 s @ 16 kHz）。环形缓冲按此长度切片 |
| 替换模型 | 需重新执行 RUHMI 转换，并同步更新 `model/model.h`、`model_dscnn/model.h` 中的 scale / zero_point 宏，否则后处理数值全错 |
| 算子回退 | 若新模型引入 Ethos-U55 不支持的算子，Vela 会回退至 Host CPU 执行，推理时延显著上升，需实测确认 |

---

## 5. 通信协议

### 5.1 链路拓扑

| 链路 | 物理层 | 协议 | 端口 |
|---|---|---|---|
| 小程序 ↔ Broker | WiFi / 蜂窝 | MQTT over WebSocket + TLS | 8084 |
| ESP8266 ↔ Broker | WiFi | MQTT over TLS 1.2 | 8883 |
| MCU ↔ ESP8266 | UART | 自定义行协议 | 115200 8N1 |
| MCU ↔ 串口屏 | UART | DGUS 变量协议 | 115200 8N1 |

ESP8266 承担协议转换职责：串口侧接收 `mqtt:<payload>` 前缀行并发布至 Broker；Broker 下行消息直接透传至串口。此设计使 MCU 侧无需实现 TLS 与 TCP/IP 栈，降低资源占用与集成复杂度。

### 5.2 主题定义

| 方向 | 主题 | 载荷 |
|---|---|---|
| 上行 | `esp8266/tx` | 环境数据、事件、图像分帧 |
| 下行 | `esp8266/rx` | 阈值配置、上报间隔、查询指令 |

### 5.3 报文格式

**环境数据上报**

```json
{"cmd":"env","temp":28.2,"humi":53.1,"light":41,"gas":35}
```

**事件上报**

```json
{"cmd":"event","content":"fall","time":"20260606 14:13:12"}
```

事件类型枚举：

| content | 语义 |
|---|---|
| `fall` | 检测到跌倒 |
| `gas_leak` | 检测到可燃气体或烟雾 |
| `fire` | 检测到火灾 |
| `alarm` | 检测到呼救与报警声 |
| `break` | 检测到玻璃破损声 |
| `move` | 检测到设备被移动 |
| `light_high` | 光照异常，影响摄像头工作 |
| `temp_outside` | 温度超出设定范围 |
| `sos` | 紧急求救信号 |

**图像分帧传输**

JPEG 图像经分帧封装，单帧载荷上限受 `MQTT_MAX_PACKET_SIZE = 4300` 约束。

```json
{"cmd":"jpeg","frame_index":0,"frame_total":3,"frame_len":1000,
 "data_len_total":1322,"time":"20260606 14:13:12","content":"<hex>"}
```

**下行控制指令**

| 指令 | 格式 | 说明 |
|---|---|---|
| 阈值配置 | `{"cmd":"THR","temp_L":20.0,"temp_H":35.0,"gas_H":100,"temp_fire":50.0}` | 动态更新告警阈值 |
| 上报间隔 | `{"cmd":"Up_Time","up_time":5}` | 单位：秒 |
| 查询配置 | `get.Config` | 文本指令 |
| 查询事件 | `get.event` | 文本指令 |
| 清除记录 | `set.clean` | 文本指令 |

小程序侧实现了括号匹配的 JSON 分帧解析器，可处理多报文粘连（如 `{...}{...}`）与非 JSON 文本（如 `OK`、`get.Config`）混传场景。

---

## 6. 软件架构

### 6.1 工程组成

| 目录 | 技术栈 | 说明 |
|---|---|---|
| `renesas/` | e² studio 2025-12 + FSP 6.4.0（LLVM ATfE 21.1.1） | RA8P1 双核工程（3 个子工程） |
| `esp8266/` | PlatformIO Core 6.2.0 + Arduino（espressif8266 4.2.1） | 通信网关固件 |
| `wxapp/` | 原生微信小程序（基础库 3.16.1） | 客户端，10 个页面 |
| `hmi/` | DGUS / T5L | 串口屏 UI 工程 |
| `docs/` | — | 协议与开发说明 |

### 6.2 模块划分

**CPU0（`renesas/RA8P1_Multicore_CPU0/src/`）**

| 模块 | 文件 | 职责 |
|---|---|---|
| 硬件抽象 | `Hardware/ceu_app.c` | CEU 连续捕获、双缓冲管理 |
| | `Hardware/camera_sensor.c` | OV5640 寄存器配置 |
| | `Hardware/inmp441_i2s.c` | 双通道 I²S 采集 |
| | `Hardware/sg90.c` | PWM 云台伺服 |
| | `Hardware/W25Q256.c` | OSPI Flash 读写 |
| | `Hardware/ST7735S.c` | SPI 显示驱动 |
| | `Hardware/PCM5102.c` | I²S 音频回放 |
| 算法 | `Software/log_mel.c` | log-Mel 特征提取 |
| | `Software/gcc_phat.c` | 声源方位估计 |
| | `model/model.c` | YOLO 后处理、跌倒状态机 |
| | `model_dscnn/model.c` | DSCNN 推理与事件分发 |
| 基础设施 | `Software/shared_data.c` | 核间共享内存 |
| | `Software/ring_buffer.c` | 音频环形缓冲 |
| | `Software/logging.c` | 分级日志 |

**CPU1（`renesas/RA8P1_Multicore_CPU1/src/`）**

| 模块 | 文件 | 职责 |
|---|---|---|
| 传感 | `Hardware/mpu6050.c` | 姿态解算、位移检测 |
| | `Hardware/AHT20.c` / `BH1750.c` / `MQ2.c` | 温湿度、照度、气体 |
| 通信 | `Hardware/ESP8266.c` | 与网关的 UART 协议 |
| | `Hardware/ML307C.c` | 4G 短信（UCS2 编码） |
| | `Hardware/HMI.c` | 串口屏变量读写 |
| | `Hardware/TTS.c` | 语音合成 |
| 业务 | `Software/g_data.c` | 配置与运行态数据 |
| | `hal_entry.c` | 主状态机（564 行） |

### 6.3 CPU1 主循环时序

主循环采用「100 ms 基准节拍 + 事件驱动」混合模型：

| 周期 | 任务 |
|---|---|
| 每 100 ms | 传感采样、串口轮询、HMI 刷新、LED 心跳 |
| 按 `update_interval`（默认 2 s） | 环境数据上报 |
| 事件触发 | 告警上报、短信下发、TTS 播报 |
| 启动时 | NTP 授时、传感自校准、从 Flash 恢复跌倒截图 |

---

## 7. 关键指标

| 指标 | 实测值 | 条件 |
|---|---|---|
| 视觉推理帧率 | 7.5 fps | 256×192，双缓冲 ping-pong |
| 单帧推理时延 | < 90 ms | Ethos-U55 异步调用 |
| 声学推理时延 | < 1 ms | DSCNN INT8，3920 元素输入 |
| 声源方位精度 | ±15°（典型） | 8 cm 间距，信噪比 > 10 dB |
| 跌倒确认时延 | ≈ 2.1 s | 疑似 1.0 s + 确认 1.0 s + 帧对齐 |
| 环境采样周期 | 100 ms | CPU1 主循环节拍 |
| 短信告警时延 | < 5 s | 4G 网络正常 |
| 端到端事件时延 | < 2 s | 传感触发至小程序弹出 |

---

## 8. 开发环境

### 8.1 环境规格

以下版本取自工程构建元数据（`.cproject`、`compile_commands.json`、`fsp_version.h`）与本机实际安装记录，非估计值。

**瑞萨侧**

| 组件 | 版本 | 说明 |
|---|---|---|
| e² studio | 2025-12 | Eclipse 2025-06 / CDT 12.1 基线 |
| FSP | 6.4.0 | `FSP_VERSION_MAJOR/MINOR/PATCH = 6/4/0` |
| 编译器 | LLVM for ARM ATfE 21.1.1 | `toolchain.id = clang_arm` |
| 编译目标 | `arm-none-eabi` / `cortex-m85` / thumb / hard-float | 由 `-mcpu=cortex-m85` 指定 |
| C 标准 | C99 | `-std=c99` |
| 优化级别 | `-Og`（Debug 配置） | Debug 构建保持可调试性 |
| 调试器 | SEGGER J-Link 9.14a | 随 FSP 6.4.0 配套 |
| 安装路径 | `D:\Renesas\RA\e2studio_v2025-12_fsp_v6.4.0\` | 工程内绝对路径引用 |

> **工具链说明**：FSP 6.4.0 官方同时提供 Arm GNU Toolchain 13.2 与 LLVM Embedded Toolchain for Arm 21.1.1。本项目选用 **LLVM/Clang**，未使用 GCC。二者在优化行为与警告诊断上存在差异，若改用 GCC 需重新校验编译结果。自 FSP 6.3.0 起，LLVM 在 RA8 系列的默认优化级别为 `-Os`（等效 GCC 的 `-O2`），本项目 Debug 配置显式指定 `-Og`。

**ESP8266 侧**

| 组件 | 版本 |
|---|---|
| PlatformIO Core | 6.2.0 |
| 平台 | espressif8266 4.2.1 |
| Arduino 框架 | framework-arduinoespressif8266 3.30102.0 |
| 编译器 | toolchain-xtensa 2.100300.220621 |
| MQTT 库 | knolleary/PubSubClient 2.8 |

**小程序侧**

| 组件 | 版本 |
|---|---|
| 基础库 | 3.16.1（`project.config.json`） |
| MQTT 客户端 | mqtt.js（`utils/mqtt.min.js`，WebSocket 传输） |

### 8.2 瑞萨工程构建

e² studio 导入 `renesas/` 目录，工作区含三个工程：

- `RA8P1_Multicore` — 多核解决方案（Solution 容器）
- `RA8P1_Multicore_CPU0` — 主核
- `RA8P1_Multicore_CPU1` — 从核

双核一次性烧录：使用 `RA8P1_Multicore_CPU1 Debug_Multicore Launch Group.launch`。

仓库已包含 `Debug/` 编译产物（`.elf` / `.map` / `.srec` / `.rpd`），可直接烧录验证。重新构建需 e² studio 2025-12、FSP 6.4.0 与 RA8P1 器件包（`R7KA8P1KFLCAC`）。

**注意**：`Debug/compile_commands.json` 内嵌原始开发机的绝对路径（`D:/Renesas/RA/e2studio_v2025-12_fsp_v6.4.0/...`、`E:/Renesas_Workspace/...`）。在不同机器上构建时，e² studio 会在首次编译时重新生成该文件，但若静态分析工具（clangd、IntelliSense）报路径错误，需手动触发一次构建或删除该文件。

### 8.3 ESP8266 网关构建

```bash
cd esp8266
# 编辑 src/main.cpp，填入 WiFi 与 MQTT 凭据
pio run -e esp12e              # 编译
pio run -e esp12e -t upload    # 烧录
pio device monitor -b 115200   # 串口监视
```

目标板 `esp12e`（ESP-12E），框架 Arduino。`platformio.ini` 中 `build_flags` 设置 `MQTT_MAX_PACKET_SIZE=4300`，用于支撑 JPEG 分帧传输。

### 8.4 微信小程序

微信开发者工具导入 `wxapp/`，在 `utils/config.js` 填写 Broker 地址与凭据。

| 页面 | 功能 |
|---|---|
| `data` | 数据总览与告警弹窗 |
| `env-data` | 环境数据趋势 |
| `event-list` | 事件历史（本地缓存） |
| `image-view` | 跌倒截图查看 |
| `settings` | 设置入口 |
| `threshold` | 告警阈值配置 |
| `update-interval` | 上报间隔配置 |
| `device-config` | 设备配网与短信号码 |
| `message-send` | 下行消息下发 |
| `mqtt-debug` | MQTT 调试面板 |

### 8.5 串口屏

DGUS 工具打开 `hmi/Renesas.HMI`，字库 `中文.zi`、`时间.zi` 需一并下载至屏幕 Flash。屏幕通过变量地址 `t0`（时间）、系统状态、消息三个字符串变量与 MCU 交互，协议格式为 `id.txt="content"\xFF\xFF\xFF`。

---

## 9. 凭据配置

为便于公开分享，仓库内所有敏感凭据已替换为占位符。部署前须自行填写：

| 文件 | 占位符 | 说明 |
|---|---|---|
| `esp8266/src/main.cpp` | `YOUR_WIFI_SSID` | WiFi 名称 |
| `esp8266/src/main.cpp` | `YOUR_WIFI_PASSWORD` | WiFi 密码 |
| `esp8266/src/main.cpp` | `YOUR_EMQX_BROKER.example.com` | Broker 地址 |
| `esp8266/src/main.cpp` | `YOUR_MQTT_USERNAME` | MQTT 用户名 |
| `esp8266/src/main.cpp` | `YOUR_MQTT_PASSWORD` | MQTT 密码 |
| `wxapp/utils/config.js` | 同上 | 小程序端配置 |
| `wxapp/project.config.json` | `touristappid` | 小程序 AppID，替换为自有 AppID 方可上传 |

**注意**：仓库内的 `esp8266/.pio/build/` 固件产物基于占位符编译，直接烧录无法联网，须先填写凭据并重新构建。

`renesas/` 中 `g_data.c` 的默认短信号码为示例值 `13100000000`，运行时可经小程序 `device-config` 页面或 `THR` 指令下发实际号码。

### 关于小程序 AppID

`wxapp/project.config.json` 的 `appid` 字段已置为 `touristappid`（微信开发者工具游客模式标识），可直接导入运行与调试，但无法上传发布。替换为自有 AppID 的步骤：

1. 登录 [微信公众平台](https://mp.weixin.qq.com)，进入「开发 → 开发管理 → 开发设置」获取 AppID
2. 修改 `wxapp/project.config.json` 中的 `appid` 字段
3. 重新导入微信开发者工具

**说明**：AppID 是应用的公开标识符，本身不构成安全风险——微信官方明确其可公开使用，真正的密钥是 AppSecret，且必须仅保存在服务端。本项目未使用任何服务端接口，因此仓库内不含 AppSecret。此处置为占位符的目的是避免他人误用本项目所属的 AppID。

---

## 10. 目录说明

```
.
├── renesas/                    RA8P1 双核工程
│   ├── RA8P1_Multicore/        多核解决方案容器
│   ├── RA8P1_Multicore_CPU0/   主核（视觉 + 声学）
│   │   ├── src/Hardware/       外设驱动
│   │   ├── src/Software/       算法与基础设施
│   │   ├── src/model/          YOLOv8n-pose 推理（NPU + Host 三段式）
│   │   ├── src/model_dscnn/    DSCNN 推理（单 NPU 子图）
│   │   ├── conversion_results/ RUHMI 转换日志与中间配置
│   │   ├── json/               量化与标准化参数
│   │   └── ra/                 FSP 与 CMSIS-DSP/NN 库
│   ├── RA8P1_Multicore_CPU1/   从核（环境 + 告警）
│   ├── *.tflite                模型原始文件（INT8）
│   └── 短信发送中文.txt          ML307C UCS2 编码调试记录
├── esp8266/                    通信网关（PlatformIO）
│   └── src/
│       ├── main.cpp            WiFi / NTP / 串口-MQTT 桥接
│       └── EMQX/               MQTT 客户端封装（TLS）
├── wxapp/                      微信小程序
│   ├── pages/                  10 个功能页面
│   └── utils/                  MQTT 封装、配置、工具函数
├── hmi/                        串口屏工程（DGUS）
└── docs/                       协议与开发说明
```

---

## 11. 许可与声明

`renesas/` 目录中的 `ra/` 子目录与 `model/model.h`、`model_dscnn/` 部分文件版权归 Renesas Electronics Corporation、EdgeCortix Inc.、Arm Limited 与 The TensorFlow Authors 所有，分别遵循 Apache License 2.0 及各自随附条款。使用前请阅读相应文件头部的许可声明。

其余原创代码仅供学习与参考。
