#ifndef BUTTON_H
#define BUTTON_H
#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

// 10 按键 GPIO 定义
#define BTN_GPIO_1  46
#define BTN_GPIO_2  45
#define BTN_GPIO_3  42
#define BTN_GPIO_4  41
#define BTN_GPIO_5  15
#define BTN_GPIO_6  16
#define BTN_GPIO_7  17
#define BTN_GPIO_8  18
#define BTN_GPIO_9  21
#define BTN_GPIO_10 40

#define BTN_COUNT 10

// 按键 GPIO 列表（按编号顺序）
extern const int btn_gpios[BTN_COUNT];

void button_gpio_init();
int  button_read(int index);         // 0..9, 返回 0=按下 1=释放
bool button_is_pressed(int index);   // true=按下

#ifdef __cplusplus
}
#endif

#endif