#include "lcd_init.h"
#include "delay.h"
#include <stdio.h>
#include "esp_cache.h"

spi_device_handle_t spi_port;

/* ---- 内部辅助: HW SPI 发送单字节 (CS+DC 由调用者控制) ---- */
static inline void hw_spi_send_byte(u8 dat)
{
    spi_transaction_t t = { .length = 8, .tx_buffer = &dat };
    spi_device_polling_transmit(spi_port, &t);
}

static inline void hw_spi_send_word(u16 dat)
{
    u8 buf[2] = { dat >> 8, dat & 0xFF };
    spi_transaction_t t = { .length = 16, .tx_buffer = buf };
    spi_device_polling_transmit(spi_port, &t);
}

/* ---- 硬件 SPI 批量发送 (分块, 每块 ≤ 8192 像素 = 16384 字节) ---- */
#define SPI_CHUNK_PIXELS 8192

void hw_spi_send_pixels(const u16 *pixels, u32 count)
{
    u32 remain = count;
    const u16 *p = pixels;
    while (remain > 0) {
        u32 n = (remain > SPI_CHUNK_PIXELS) ? SPI_CHUNK_PIXELS : remain;
        spi_transaction_t t = {
            .length    = (size_t)n * 16,
            .tx_buffer = (const void *)p,
        };
        spi_device_polling_transmit(spi_port, &t);
        p += n;
        remain -= n;
    }
}

/******************************************************************************
      函数说明：LCD GPIO + SPI 总线初始化
******************************************************************************/
void LCD_GPIO_Init(void)
{
    // 控制引脚 (RES, DC, CS, BLK) 作为 GPIO 输出
    gpio_config_t c = {
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
        .pin_bit_mask = (1ULL << LCD_RES_PIN) |
                        (1ULL << LCD_DC_PIN)  |
                        (1ULL << LCD_CS_PIN)  |
                        (1ULL << LCD_BLK_PIN),
    };
    gpio_config(&c);
    LCD_RES_Set();
    LCD_DC_Set();
    LCD_CS_Set();
    LCD_BLK_Clr();

    // SPI 总线: Mode 0, 40MHz, 手动 CS
    spi_bus_config_t b = {
        .mosi_io_num     = LCD_MOSI_PIN,
        .miso_io_num     = -1,
        .sclk_io_num     = LCD_SCLK_PIN,
        .quadwp_io_num   = -1,
        .quadhd_io_num   = -1,
        .max_transfer_sz = LCD_W * LCD_H * 2 + 8,
    };
    spi_device_interface_config_t d = {
        .clock_speed_hz = 60 * 1000 * 1000,  // 60MHz stable
        .mode           = 0,
        .spics_io_num   = -1,    // 手动 CS
        .queue_size     = 35,    // enough for 30 chunks of 2048 pixels
    };
    spi_bus_initialize(SPI2_HOST, &b, SPI_DMA_CH_AUTO);
    spi_bus_add_device(SPI2_HOST, &d, &spi_port);
}

/******************************************************************************
      函数说明：LCD写入命令 (DC先低, 再CS低, HW SPI发送, CS高, DC恢复高)
******************************************************************************/
void LCD_WR_REG(u8 dat)
{
    LCD_DC_Clr();
    LCD_CS_Clr();
    hw_spi_send_byte(dat);
    LCD_CS_Set();
    LCD_DC_Set();
}

/******************************************************************************
      函数说明：LCD写入单字节数据
******************************************************************************/
void LCD_WR_DATA8(u8 dat)
{
    LCD_CS_Clr();
    hw_spi_send_byte(dat);
    LCD_CS_Set();
}

/******************************************************************************
      函数说明：LCD写入双字节数据 (高字节先发)
******************************************************************************/
void LCD_WR_DATA(u16 dat)
{
    LCD_CS_Clr();
    hw_spi_send_word(dat);
    LCD_CS_Set();
}

/******************************************************************************
      函数说明：设置坐标窗口
******************************************************************************/
void LCD_Address_Set(u16 x1, u16 y1, u16 x2, u16 y2)
{
    LCD_WR_REG(0x2A);
    LCD_WR_DATA(x1);
    LCD_WR_DATA(x2);
    LCD_WR_REG(0x2B);
    LCD_WR_DATA(y1);
    LCD_WR_DATA(y2);
    LCD_WR_REG(0x2C);
}

/******************************************************************************
      函数说明：LCD初始化
******************************************************************************/
void LCD_Init(void)
{
    printf("  LCD init (HW SPI 80MHz)...\n");
    LCD_GPIO_Init();

    LCD_RES_Clr(); delay_ms(100);
    LCD_RES_Set(); delay_ms(100);
    LCD_BLK_Set(); delay_ms(100);

    LCD_WR_REG(0x01); delay_ms(150);  // SWRESET
    LCD_WR_REG(0x11); delay_ms(120);  // SLPOUT
    LCD_WR_REG(0x36); LCD_WR_DATA8(0x28);  // MADCTL: MV+RGB (no flip)
    LCD_WR_REG(0x3A); LCD_WR_DATA8(0x55);  // COLMOD: 16-bit/pixel
    LCD_WR_REG(0x29);  // DISPON

    printf("  LCD init done.\n");
}

/******************************************************************************
      函数说明：将 RGB565 framebuffer DMA 推到 LCD（队列分块，DMA 无缝衔接）
******************************************************************************/
void LCD_PushFramebuffer(const u16 *fb, u16 w, u16 h)
{
    if (!fb || w == 0 || h == 0) return;

    // Set full-screen window once
    LCD_WR_REG(0x2A);
    LCD_WR_DATA(0);
    LCD_WR_DATA(w - 1);
    LCD_WR_REG(0x2B);
    LCD_WR_DATA(0);
    LCD_WR_DATA(h - 1);
    LCD_WR_REG(0x2C);

    u32 total = (u32)w * h;
    u16 *pixels = (u16 *)fb;

    // Byte-swap to BE
    for (u32 i = 0; i < total; i++) {
        pixels[i] = __builtin_bswap16(pixels[i]);
    }

    // Flush cache so DMA sees the swapped data (needed for PSRAM)
    esp_cache_msync((void *)fb, total * sizeof(u16),
                    ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);

    // Queue chunks so DMA engine processes them back-to-back
    #define CHUNK_PIX 4096  // 8KB per chunk, safe for DMA
    spi_transaction_t t[32];  // enough for 320×240 at 4K chunks (~19)
    int n_chunks = 0;
    u32 offset = 0;

    LCD_DC_Set();
    LCD_CS_Clr();

    while (offset < total) {
        u32 n = total - offset;
        if (n > CHUNK_PIX) n = CHUNK_PIX;

        t[n_chunks] = (spi_transaction_t){
            .length    = (size_t)n * 16,
            .tx_buffer = (const void *)(pixels + offset),
        };
        spi_device_queue_trans(spi_port, &t[n_chunks], portMAX_DELAY);
        n_chunks++;
        offset += n;
    }

    // Wait for all chunks to complete
    for (int i = 0; i < n_chunks; i++) {
        spi_transaction_t *ret;
        spi_device_get_trans_result(spi_port, &ret, portMAX_DELAY);
    }

    LCD_CS_Set();

    // Swap back to LE
    for (u32 i = 0; i < total; i++) {
        pixels[i] = __builtin_bswap16(pixels[i]);
    }

    // Write back the LE data too, so the next caller sees coherent memory
    esp_cache_msync((void *)fb, total * sizeof(u16),
                    ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
}
