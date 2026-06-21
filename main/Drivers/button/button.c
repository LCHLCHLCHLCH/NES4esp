#include "button.h"
#include <stdbool.h>

const int btn_gpios[BTN_COUNT] = {
    BTN_GPIO_1, BTN_GPIO_2, BTN_GPIO_3, BTN_GPIO_4, BTN_GPIO_5,
    BTN_GPIO_6, BTN_GPIO_7, BTN_GPIO_8, BTN_GPIO_9, BTN_GPIO_10
};

void button_gpio_init()
{
    gpio_config_t io_conf = {
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
        .pin_bit_mask = (1ULL << BTN_GPIO_1)  | (1ULL << BTN_GPIO_2)  |
                        (1ULL << BTN_GPIO_3)  | (1ULL << BTN_GPIO_4)  |
                        (1ULL << BTN_GPIO_5)  | (1ULL << BTN_GPIO_6)  |
                        (1ULL << BTN_GPIO_7)  | (1ULL << BTN_GPIO_8)  |
                        (1ULL << BTN_GPIO_9)  | (1ULL << BTN_GPIO_10),
    };
    gpio_config(&io_conf);
}

int button_read(int index)
{
    if (index < 0 || index >= BTN_COUNT) return 1;
    return gpio_get_level(btn_gpios[index]);
}

bool button_is_pressed(int index)
{
    return button_read(index) == 0;
}