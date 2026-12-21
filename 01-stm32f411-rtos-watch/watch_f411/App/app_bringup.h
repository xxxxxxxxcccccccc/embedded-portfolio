#ifndef APP_BRINGUP_H // 防止板级启动观测接口重复包含
#define APP_BRINGUP_H // 标记接口已包含
void app_bringup_init(void); // 时钟和GPIO初始化后记录本次启动状态
void app_bringup_step(void); // 仅由心跳任务调用，记录运行时间和心跳
#endif // 结束头文件保护
