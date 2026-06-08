// nes_frontend.cpp — ESP32 InfoNES System Implementation
// Replaces the Linux/SDL frontend, renders to ST7735R 128x128 LCD

#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>

#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "rom/ets_sys.h"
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

// ---- External: LCD framebuffer + SPI handle (C linkage) ----
extern "C" {
extern uint16_t display_mem[128][128];
extern spi_device_handle_t spi_port;
}

// ---- NES Palette (RGB565, 64 colors, Firebrandx Smooth) ----
WORD NesPalette[64] = {
    0x6B6D, 0x0132, 0x001B, 0x6816, 0xB00D, 0xB120, 0x9240, 0x6A40,
    0x2240, 0x0364, 0x0480, 0x0249, 0x0129, 0x0000, 0x0000, 0x0000,
    0xB5B6, 0x037B, 0x025F, 0x901F, 0xB01F, 0xF812, 0xF800, 0xDB60,
    0x9360, 0x2480, 0x0480, 0x05AD, 0x0492, 0x2124, 0x0000, 0x0000,
    0xFFFF, 0x6DBF, 0x949F, 0xB49F, 0xFC9F, 0xFB76, 0xFA49, 0xFC80,
    0xDDA0, 0x6EC0, 0x07E0, 0x4FF2, 0x07FF, 0x4A49, 0x0000, 0x0000,
    0xFFFF, 0xB6DF, 0xCE5F, 0xDDBF, 0xFEDF, 0xFDBF, 0xFDB6, 0xFED2,
    0xFFE9, 0xB7E9, 0x97ED, 0x4FFB, 0x97FF, 0xB5B6, 0x0000, 0x0000
};

// ---- DMA push framebuffer to ST7735 ----
// display_mem is maintained in BE (ST7735-native) byte order so no
// per-frame swap is needed — InfoNES_LoadFrame stores pixels via bswap16.
static void commit_framebuffer(void)
{
    LCD_Address_Set(0, 0, 127, 127);
    spi_transaction_t t = {};
    t.length = 128 * 128 * 16;
    t.tx_buffer = (uint8_t *)display_mem;
    t.user = (void *)1;
    spi_device_polling_transmit(spi_port, &t);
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

// Transfer WorkFrame (256x240 RGB565) → 128x120 → 128x128 LCD
// Integer 2:1 scale (each source pixel → 2×2 output), 4px black bars top/bottom
// WorkFrame already contains RGB565 values from PalTable[]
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

    // Black out the display (for the 4px top/bottom bars)
    memset(display_mem, 0, sizeof(display_mem));

    // Integer 2:1 scale: 256x240 → 128x120, centered vertically at y=4.
    // Store in BE byte order (ST7735 native) to avoid a separate swap pass.
    for (int dy = 0; dy < 120; dy++) {
        int sy = dy * 2;
        WORD *src_row = &WorkFrame[sy << 8];
        WORD *dst_row = &display_mem[dy + 4][0];

        for (int dx = 0; dx < 128; dx++) {
            int sx = dx * 2;
            dst_row[dx] = __builtin_bswap16(src_row[sx] & 0x7FFF);
        }
    }

    commit_framebuffer();
}

void InfoNES_PadState(DWORD *pdwPad1, DWORD *pdwPad2, DWORD *pdwSystem)
{
    // Button GPIOs (low-active: pressed = 0)
    // GPIO 1=Left, 2=Up, 3=Right, 4=Down, 5=Jump, 6=Dash
    //
    // NES pad bit layout:
    //   bit 7  6  5  4  3    2      1   0
    //       R  L  D  U  Start Select B   A
    //
    // Mapping:
    //   A      = Jump     (GPIO 5)
    //   B      = Dash     (GPIO 6)
    //   Start  = Jump + Down held 2s (120~135 frames)
    //   Select = Dash + Down held 2s (120~135 frames)

    int gpio[6];
    gpio[0] = gpio_get_level(gpio_num_t(1));  // Left
    gpio[1] = gpio_get_level(gpio_num_t(2));  // Up
    gpio[2] = gpio_get_level(gpio_num_t(3));  // Right
    gpio[3] = gpio_get_level(gpio_num_t(4));  // Down
    gpio[4] = gpio_get_level(gpio_num_t(5));  // Jump
    gpio[5] = gpio_get_level(gpio_num_t(6));  // Dash

    DWORD pad = 0;
    if (gpio[2] == 0) pad |= (1 << 7);  // Right
    if (gpio[0] == 0) pad |= (1 << 6);  // Left
    if (gpio[3] == 0) pad |= (1 << 5);  // Down
    if (gpio[1] == 0) pad |= (1 << 4);  // Up
    // ---- Long-press Start / Select ----
    // Jump held 1.5s → single-frame Start pulse, auto-rearms for next toggle
    // Dash held 1.5s → single-frame Select pulse, auto-rearms for next toggle
    static int start_hold = 0;
    static int select_hold = 0;
    bool in_start = false, in_select = false;

    if (gpio[4] == 0) {  // Jump held
        start_hold++;
        if (start_hold >= 90) {
            in_start = true;
            start_hold = 0;
        }
    } else {
        start_hold = 0;
    }

    if (gpio[5] == 0) {  // Dash held
        select_hold++;
        if (select_hold >= 90) {
            in_select = true;
            select_hold = 0;
        }
    } else {
        select_hold = 0;
    }

    if (in_start)  pad |= (1 << 3);           // Start
    if (in_select) pad |= (1 << 2);           // Select
    if (gpio[4] == 0 && !in_start) pad |= (1 << 0);  // A (suppressed during Start)
    if (gpio[5] == 0 && !in_select) pad |= (1 << 1); // B (suppressed during Select)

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
    // Dynamic frame pacing: maintain 60fps real-time with auto frame-skip.
    // If emulation is fast enough, skip no frames. If it lags, skip rendering
    // rather than slowing down game time.
    static int      wait_cnt = 0;
    static int64_t  last_frame_us = 0;
    static int      skip_dbg = 0;

    if (++wait_cnt >= 262) {  // one full NES frame
        wait_cnt = 0;
        int64_t now = esp_timer_get_time();

        if (last_frame_us != 0) {
            int64_t elapsed = now - last_frame_us;

            if (elapsed < 16667) {
                // Ahead of schedule — wait to keep 60fps
                esp_rom_delay_us((uint32_t)(16667 - elapsed));
                FrameSkip = 0;
            } else if (elapsed < 33333) {
                // ~1 frame behind — skip every other render
                FrameSkip = 1;
            } else if (elapsed < 50000) {
                // ~2 frames behind — skip 2 of 3
                FrameSkip = 2;
            } else {
                // Way behind — aggressive skip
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
