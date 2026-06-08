#ifndef DELAY_H
#define DELAY_H

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifdef __cplusplus
extern "C" {
#endif

void delay_ms(int ms);

#ifdef __cplusplus
}
#endif

#endif