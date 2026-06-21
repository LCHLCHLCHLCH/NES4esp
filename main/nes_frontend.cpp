// nes_frontend.cpp — ESP32 InfoNES System Implementation
// Renders NES 256×240 → LCD 320×240 (centered, 1:1 pixels)

#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>

#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "esp_cache.h"
#include "nvs_flash.h"
#include "nvs.h"

#include "lcd.h"
#include "lcd_init.h"
#include "nes_rom.h"

// INFONES_ESP32_PLATFORM is defined via CMake (target_compile_definitions)
// InfoNES headers
#include "InfoNES.h"
#include "InfoNES_System.h"
#include "InfoNES_pAPU.h"

// Access CPU state for diagnostics (defined in K6502.cpp/InfoNES.cpp)
extern WORD PC;
extern BYTE A, X, Y, SP, F;
extern int  SpriteJustHit;
extern BYTE NMI_State;
extern BYTE NMI_Wiring;
extern BYTE IRQ_State;
extern BYTE IRQ_Wiring;

// ---- Large BSS arrays placed in PSRAM ----
EXT_RAM_BSS_ATTR WORD WorkFrame[ NES_DISP_WIDTH * NES_DISP_HEIGHT ];
// ChrBuf is accessed randomly by PPU during sprite 0 hit detection;
// keep in internal SRAM to avoid PSRAM cache coherency issues
BYTE ChrBuf[ 256 * 2 * 8 * 8 ];
EXT_RAM_BSS_ATTR BYTE DRAM[ 0xA000 ];

// ---- External: SPI handle (C linkage) ----
extern "C" {
extern spi_device_handle_t spi_port;
}

// ---- NES Palette (RGB565, 64 colors, Firebrandx Smooth) ----
// Stored in big-endian (byte-swapped) so WorkFrame pixels need no swap before DMA.
WORD NesPalette[64] = {
    0x6D6B, 0x3201, 0x1B00, 0x1668, 0x0DB0, 0x20B1, 0x4092, 0x406A,
    0x4022, 0x6403, 0x8004, 0x4902, 0x2901, 0x0000, 0x0000, 0x0000,
    0xB6B5, 0x7B03, 0x5F02, 0x1F90, 0x1FB0, 0x12F8, 0x00F8, 0x60DB,
    0x6093, 0x8024, 0x8004, 0xAD05, 0x9204, 0x2421, 0x0000, 0x0000,
    0xFFFF, 0xBF6D, 0x9F94, 0x9FB4, 0x9FFC, 0x76FB, 0x49FA, 0x80FC,
    0xA0DD, 0xC06E, 0xE007, 0xF24F, 0xFF07, 0x494A, 0x0000, 0x0000,
    0xFFFF, 0xDFB6, 0x5FCE, 0xBFDD, 0xDFFE, 0xBFFD, 0xB6FD, 0xD2FE,
    0xE9FF, 0xE9B7, 0xED97, 0xFB4F, 0xFF97, 0xB6B5, 0x0000, 0x0000
};

// ---- Push WorkFrame to LCD (columns 32..287) ----
// WorkFrame pixels are already BE (palette pre-swapped); just flush + DMA.
static void commit_framebuffer(void)
{
    u32 total = NES_DISP_WIDTH * NES_DISP_HEIGHT;

    esp_cache_msync((void *)WorkFrame, total * sizeof(WORD),
                    ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);

    LCD_Address_Set(32, 0, 287, 239);
    LCD_DC_Set();
    LCD_CS_Clr();

    #define CHUNK 8192
    u32 off = 0;
    while (off < total) {
        u32 sz = total - off;
        if (sz > CHUNK) sz = CHUNK;
        spi_transaction_t t = {};
        t.length    = sz * 16;
        t.tx_buffer = (const void *)(WorkFrame + off);
        spi_device_polling_transmit(spi_port, &t);
        off += sz;
    }

    LCD_CS_Set();
}

// ==================== SRAM Save/Load via NVS ====================

#define SRAM_NVS_NAMESPACE "nes_sram"

static bool sram_load_from_nvs(void)
{
    nvs_handle_t handle;
    if (nvs_open(SRAM_NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK)
        return false;

    // Load SRAM in two 4KB chunks
    size_t sz0 = 4096, sz1 = 4096;
    bool ok = (nvs_get_blob(handle, "sram0", SRAM, &sz0) == ESP_OK &&
               nvs_get_blob(handle, "sram1", SRAM + 4096, &sz1) == ESP_OK);
    nvs_close(handle);

    if (ok) {
        printf("NES: SRAM loaded from flash (%u+%u bytes)\n",
               (unsigned)sz0, (unsigned)sz1);
    }
    return ok;
}

static void sram_save_to_nvs(void)
{
    nvs_handle_t handle;
    if (nvs_open(SRAM_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
        printf("NES: NVS open failed!\n");
        return;
    }

    // Save SRAM in two 4KB chunks
    bool ok = (nvs_set_blob(handle, "sram0", SRAM, 4096) == ESP_OK &&
               nvs_set_blob(handle, "sram1", SRAM + 4096, 4096) == ESP_OK);

    if (ok) {
        nvs_commit(handle);
    } else {
        printf("NES: NVS write failed!\n");
    }
    nvs_close(handle);
    if (ok) printf("NES: SRAM saved to flash (2 x 4KB)\n");
}

// ---- Auto-save tracking ----
static uint32_t sram_crc32(void)
{
    uint32_t crc = 0xFFFFFFFF;
    for (int i = 0; i < SRAM_SIZE; i++) {
        crc ^= SRAM[i];
        for (int j = 0; j < 8; j++)
            crc = (crc >> 1) ^ (0xEDB88320 & -(crc & 1));
    }
    return ~crc;
}

static uint32_t last_sram_crc = 0;
static int      auto_save_timer = 0;

// ==================== InfoNES System Callbacks ====================

int InfoNES_Menu(void)
{
    return 0;  // No menu, just run
}

int InfoNES_ReadRom(const char *pszFileName)
{
    (void)pszFileName;

    const unsigned char *p = nes_rom_data;

    // Read 16-byte .nes header
    memcpy(&NesHeader, p, sizeof(NesHeader));
    p += sizeof(NesHeader);

    if (memcmp(NesHeader.byID, "NES\x1a", 4) != 0) {
        printf("NES: bad ROM signature\n");
        return -1;
    }

    printf("NES: PRG=%dKB CHR=%dKB Mapper=%d\n",
           NesHeader.byRomSize * 16,
           NesHeader.byVRomSize * 8,
           (NesHeader.byInfo1 >> 4) | (NesHeader.byInfo2 & 0xF0));

    // Clear SRAM
    memset(SRAM, 0, SRAM_SIZE);

    // Trainer (512 bytes at 0x7000)
    if (NesHeader.byInfo1 & 4) {
        memcpy(&SRAM[0x1000], p, 512);
        p += 512;
    }

    // PRG ROM — try internal SRAM first, fall back to PSRAM for large ROMs
    size_t rom_size = NesHeader.byRomSize * 0x4000;
    ROM = (BYTE *)heap_caps_malloc(rom_size,
                                    MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!ROM) {
        ROM = (BYTE *)malloc(rom_size);
        if (ROM) printf("NES: ROM allocated from PSRAM (%u KB)\n",
                        (unsigned)(rom_size / 1024));
    }
    if (!ROM) { printf("NES: ROM malloc failed\n"); return -1; }
    memcpy(ROM, p, rom_size);
    p += rom_size;

    // CHR ROM (VROM)
    if (NesHeader.byVRomSize > 0) {
        size_t vrom_size = NesHeader.byVRomSize * 0x2000;
        VROM = (BYTE *)heap_caps_malloc(vrom_size,
                                         MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (!VROM) {
            VROM = (BYTE *)malloc(vrom_size);
            if (VROM) printf("NES: VROM allocated from PSRAM (%u KB)\n",
                            (unsigned)(vrom_size / 1024));
        }
        if (!VROM) { printf("NES: VROM malloc failed\n"); return -1; }
        memcpy(VROM, p, vrom_size);
    } else {
        VROM = NULL;
    }

    // Try to load saved SRAM from NVS
    if (ROM_SRAM) {
        if (sram_load_from_nvs()) {
            last_sram_crc = sram_crc32();
        } else {
            printf("NES: no save found, starting fresh\n");
            last_sram_crc = sram_crc32();
        }
    }

    printf("NES: ROM loaded OK\n");
    return 0;
}

void InfoNES_ReleaseRom(void)
{
    if (ROM)  { free(ROM);  ROM  = NULL; }
    if (VROM) { free(VROM); VROM = NULL; }
}

// Transfer WorkFrame (256×240 RGB565) → 320×240 LCD, centered with 32px side bars.
// 1:1 pixel mapping — no scaling artifacts.
// WorkFrame already contains RGB565 values from PalTable[].
void InfoNES_LoadFrame(void)
{
    // ---- Auto-save SRAM every ~5 seconds if changed ----
    if (ROM_SRAM) {
        auto_save_timer++;
        if (auto_save_timer >= 300) {  // ~5 seconds at 60fps
            auto_save_timer = 0;
            uint32_t crc = sram_crc32();
            if (crc != last_sram_crc) {
                sram_save_to_nvs();
                last_sram_crc = crc;
            }
        }
    }

    // WorkFrame already contains the NES frame (256×240 RGB565).
    // commit_framebuffer pushes it directly to LCD columns 32..287.
    commit_framebuffer();

    // ---- FPS counter (drawn on right side bar via LCD_ShowString) ----
    {
        static int      fps_frames = 0;
        static int64_t  fps_last_us = 0;
        static int      fps_value = 0;
        fps_frames++;
        int64_t now = esp_timer_get_time();
        if (now - fps_last_us >= 1000000) {
            fps_value = fps_frames;
            fps_frames = 0;
            fps_last_us = now;
        }
        char buf[8];
        snprintf(buf, sizeof(buf), "%d", fps_value);
        // Erase previous text area, then draw new FPS
        LCD_Fill(290, 2, 318, 18, BLACK);
        LCD_ShowString(292, 4, (const uint8_t *)buf, WHITE, BLACK, 16, 0);
    }
}

void InfoNES_PadState(DWORD *pdwPad1, DWORD *pdwPad2, DWORD *pdwSystem)
{
    // Button GPIOs (low-active: pressed = 0):
    //   Up=41, Down=15, Left=46, Right=17, A=16, B=18, Start=42, Select=45
    //
    // NES pad bit layout:
    //   bit 7  6  5  4  3    2      1   0
    //       R  L  D  U  Start Select B   A

    int left   = gpio_get_level(gpio_num_t(46));
    int up     = gpio_get_level(gpio_num_t(41));
    int right  = gpio_get_level(gpio_num_t(17));
    int down   = gpio_get_level(gpio_num_t(15));
    int a      = gpio_get_level(gpio_num_t(16));
    int b      = gpio_get_level(gpio_num_t(18));
    int start  = gpio_get_level(gpio_num_t(42));
    int select = gpio_get_level(gpio_num_t(45));

    DWORD pad = 0;
    if (right  == 0) pad |= (1 << 7);
    if (left   == 0) pad |= (1 << 6);
    if (down   == 0) pad |= (1 << 5);
    if (up     == 0) pad |= (1 << 4);
    if (start  == 0) pad |= (1 << 3);
    if (select == 0) pad |= (1 << 2);
    if (b      == 0) pad |= (1 << 1);
    if (a      == 0) pad |= (1 << 0);

    *pdwPad1   = pad;
    *pdwPad2   = 0;
    *pdwSystem = 0;
}

void *InfoNES_MemoryCopy(void *dest, const void *src, int count)
{
    return memcpy(dest, src, count);
}

void *InfoNES_MemorySet(void *dest, int c, int count)
{
    return memset(dest, c, count);
}

void InfoNES_DebugPrint(char *pszMsg)
{
    printf("NES: %s\n", pszMsg);
}

void InfoNES_Wait(void)
{
    static int      wait_cnt = 0;
    static int64_t  last_frame_us = 0;

    if (++wait_cnt >= 262) {
        wait_cnt = 0;
        int64_t now = esp_timer_get_time();

        if (last_frame_us != 0) {
            int64_t elapsed = now - last_frame_us;

            if (elapsed < 16667) {
                esp_rom_delay_us((uint32_t)(16667 - elapsed));
                FrameSkip = 0;
            } else if (elapsed < 33333) {
                FrameSkip = 1;
            } else if (elapsed < 50000) {
                FrameSkip = 2;
            } else {
                FrameSkip = 3;
            }
        }
        last_frame_us = esp_timer_get_time();
    }
}

// ---- Sound stubs (no audio hardware) ----
void InfoNES_SoundInit(void) {}
int  InfoNES_SoundOpen(int samples_per_sync, int sample_rate)
{
    (void)samples_per_sync; (void)sample_rate;
    return 0;
}
void InfoNES_SoundClose(void) {}
void InfoNES_SoundOutput(int samples, BYTE *wave1, BYTE *wave2,
                          BYTE *wave3, BYTE *wave4, BYTE *wave5)
{
    (void)samples; (void)wave1; (void)wave2;
    (void)wave3; (void)wave4; (void)wave5;
}

void InfoNES_MessageBox(char *pszMsg, ...)
{
    va_list args;
    va_start(args, pszMsg);
    printf("NES MSG: ");
    vprintf(pszMsg, args);
    printf("\n");
    va_end(args);
}
