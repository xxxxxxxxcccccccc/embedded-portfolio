#ifndef EBTN_APP_H // 防止板级启动观测接口重复包含
#define EBTN_APP_H // 标记接口已包含

#include "MyDefine.h" // 依赖全局观察量的定义

void key_init(void);
void key_scan(void);
void key_require_release(void);

#endif // 结束头文件保护


