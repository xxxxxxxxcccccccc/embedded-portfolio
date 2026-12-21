#include "app_touch.h" // 核对公开接口
#include "bsp_touch.h" // 板级采样不依赖LVGL
#include "lvgl.h" // 当前LVGL8.2输入设备接口
volatile uint32_t g_touch_stage; // 0未开始、1初始化中、2注册成功、3初始化失败
volatile uint32_t g_touch_pressed; // 最近报告给LVGL的按压状态，1按下、0松开
volatile uint32_t g_touch_x; // 最后有效X坐标，单位像素
volatile uint32_t g_touch_y; // 最后有效Y坐标，单位像素
volatile uint32_t g_touch_down_count; // 从松开到有效按下的次数，不等于页面切换次数
static lv_indev_drv_t s_driver; // 输入驱动描述
static lv_indev_t *s_input; // 注册成功的唯一输入对象
static void touch_read(lv_indev_drv_t *driver, lv_indev_data_t *data) // 由GUI线程的LVGL处理循环定期调用
{ // 输入回调开始
  bsp_touch_sample_t sample; // 本次临时采样，只在成功时使用
  (void)driver; // 当前仅一个触摸设备
  data->state = LV_INDEV_STATE_RELEASED; // 先给出释放默认值，故障时另行取消按压
  if (bsp_touch_read(&sample) == 0U) // NACK、休眠或非法坐标均不可当成正常松开
  { // 无效输入开始
    lv_indev_reset(s_input, NULL); // 取消当前对象按压，避免通信错误生成假点击
    g_touch_pressed = 0U; // 诊断状态标记为未按下
  } // 无效输入结束
  else if (sample.pressed != 0U) // 只有有效按下才更新位置
  { // 按下开始
    if (g_touch_pressed == 0U) g_touch_down_count++; // 只在按下边沿计数，不按轮询次数累加
    g_touch_pressed = 1U; // 保存当前状态
    g_touch_x = sample.x; // 原始坐标先直接映射，不擅自旋转
    g_touch_y = sample.y; // 不加显示控制器显存偏移
    data->state = LV_INDEV_STATE_PRESSED; // 由LVGL识别按钮命中与后续事件
  } // 按下结束
  else // 有效松开由LVGL完成点击判断
  { // 松开开始
    g_touch_pressed = 0U; // 更新诊断状态
  } // 松开结束
  data->point.x = (lv_coord_t)g_touch_x; // 松开时保留最后有效坐标
  data->point.y = (lv_coord_t)g_touch_y; // 两轴均使用屏幕逻辑像素
} // 输入回调结束
void app_touch_init(void) // GUI任务内且显示器已注册
{ // 输入初始化开始
  g_touch_stage = 1U; // 进入初始化阶段
  if (bsp_touch_init() == 0U) // 未读到有效身份时不注册输入
  { // 板级失败开始
    g_touch_stage = 3U; // 表盘可继续运行，触摸故障单独观察
    return; // 不不断自动复位芯片掩盖问题
  } // 板级失败结束
  lv_indev_drv_init(&s_driver); // 初始化LVGL默认输入属性
  s_driver.type = LV_INDEV_TYPE_POINTER; // 触摸与Ubuntu鼠标属于同类坐标输入
  s_driver.read_cb = touch_read; // 注册回调，不在这里主动调用它
  s_input = lv_indev_drv_register(&s_driver); // 默认关联已注册显示器
  g_touch_stage = (s_input != NULL) ? 2U : 3U; // 区分注册成功与内存分配失败
} // 输入初始化结束

void app_touch_set_enabled(uint8_t enabled)
{
  if (s_input == NULL)
  {
    return;
  }

  lv_indev_reset(s_input, NULL);
  g_touch_pressed = 0U;
  if (enabled != 0U)
  {
    lv_indev_wait_release(s_input);
  }
  lv_indev_enable(s_input, enabled != 0U);
}
