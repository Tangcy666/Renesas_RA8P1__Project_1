#ifndef __ML307C_H__
#define __ML307C_H__

#include "../Software/logging.h"

/* 初始化ML307C模块 */
void ML307C_Init(void);



/* 发送短信(支持UTF-8中文)
 * phone: 目标手机号(ASCII, 如"13800138000")
 * utf8_text: 短信内容(UTF-8编码)
 * 返回: 0-成功, 1-失败
 */
uint8_t ML307C_SendSMS(const char *phone, const char *utf8_text);


#endif /* __ML307C_H__ */
