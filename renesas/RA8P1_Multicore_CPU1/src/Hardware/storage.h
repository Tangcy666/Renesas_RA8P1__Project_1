#ifndef __STORAGE_H__
#define __STORAGE_H__

#include <stdint.h>
#include "../Software/g_data.h"

/* MRAM 存储布局 (最后 8KB):
 *   状态区 (1KB, 0x020FE000): 配置 + 事件循环指针
 *   事件区 (7KB, 0x020FE400): 事件记录循环存储 (最多112条)
 * 魔数用于判断 MRAM 中是否有有效数据
 */

/* 初始化存储: 打开MRAM, 读取并校验魔数, 有效则加载到 g_config, 无效则保留当前 g_config 并写入 */
int Storage_Init(void);

/* 保存 g_config 和事件状态到 MRAM 状态区 (擦除后写入) */
int Storage_Save(void);

/* 从 MRAM 加载配置和事件状态到 g_config (魔数不匹配返回失败) */
int Storage_Load(void);

/* 保存一条事件到 MRAM 事件区 (循环存储, 满后覆盖最旧)
 * content: 事件内容 (如 "alarm", 最长39字符)
 * time_str: 时间戳 "YYYYMMDD HH:MM:SS"
 * 返回 0-成功, -1-失败
 */
int Storage_EventSave(const char *content, const char *time_str);

/* 获取已存储事件数量 (上限112) */
uint32_t Storage_EventCount(void);

/* 读取指定索引的事件 (idx=0 最旧, idx=Storage_EventCount()-1 最新)
 * content/time_str 输出缓冲区 (至少 40/20 字节)
 * 返回 0-成功, -1-失败(越界或记录无效)
 */
int Storage_EventRead(uint32_t idx, char *content, char *time_str);

/* 清空所有存储的事件 (擦除事件区, 重置循环指针, 同步状态区)
 * 返回 0-成功, -1-失败
 */
int Storage_EventClear(void);

#endif /* __STORAGE_H__ */
