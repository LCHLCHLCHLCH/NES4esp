#ifndef __LCD_INIT_H
#define __LCD_INIT_H

#include <stdint.h>
#include "driver/gpio.h"
#include "driver/spi_master.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef u8
#define u8 uint8_t
#endif
#ifndef u16
#define u16 uint16_t
#endif
#ifndef u32
#define u32 uint32_t
#endif

#define USE_HORIZONTAL 2

#if USE_HORIZONTAL==0 || USE_HORIZONTAL==1
#define LCD_W 240
#define LCD_H 320
#else
#define LCD_W 320
#define LCD_H 240
#endif

/* 引脚 */
#define LCD_SCLK_PIN   6
#define LCD_MOSI_PIN   5
#define LCD_RES_PIN    4
#define LCD_DC_PIN     3
#define LCD_CS_PIN     2
#define LCD_BLK_PIN    1

#define LCD_RES_Clr()  gpio_set_level((gpio_num_t)LCD_RES_PIN, 0)
#define LCD_RES_Set()  gpio_set_level((gpio_num_t)LCD_RES_PIN, 1)
#define LCD_DC_Clr()   gpio_set_level((gpio_num_t)LCD_DC_PIN, 0)
#define LCD_DC_Set()   gpio_set_level((gpio_num_t)LCD_DC_PIN, 1)
#define LCD_CS_Clr()   gpio_set_level((gpio_num_t)LCD_CS_PIN, 0)
#define LCD_CS_Set()   gpio_set_level((gpio_num_t)LCD_CS_PIN, 1)
#define LCD_BLK_Clr()  gpio_set_level((gpio_num_t)LCD_BLK_PIN, 0)
#define LCD_BLK_Set()  gpio_set_level((gpio_num_t)LCD_BLK_PIN, 1)

extern spi_device_handle_t spi_port;

void LCD_GPIO_Init(void);
void LCD_WR_DATA8(u8 dat);
void LCD_WR_DATA(u16 dat);
void LCD_WR_REG(u8 dat);
void LCD_Address_Set(u16 x1, u16 y1, u16 x2, u16 y2);
void LCD_Init(void);

/* 游戏核心: 将 RGB565 framebuffer 直接 DMA 推到 LCD */
void LCD_PushFramebuffer(const u16 *fb, u16 w, u16 h);

/* 内部: 批量发送像素 (lcd.c 用) */
void hw_spi_send_pixels(const u16 *pixels, u32 count);

#ifdef __cplusplus
}
#endif

#endif
