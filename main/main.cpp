#include <stdio.h>
#include <delay.h>

#include "lcd.h"
#include "lcd_init.h"
#include "Drivers/LED/led.h"
#include "Drivers/button/button.h"

#include "esp_task_wdt.h"
#include "psram_test.h"
#include "nvs_flash.h"

// InfoNES
#include "InfoNES.h"

extern "C" void app_main(void)
{
    esp_task_wdt_deinit();

    // ---- PSRAM Read/Write Test ----
    psram_test_run();

    // ---- Init NVS (for save games) ----
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    printf("NES Emulator starting\n");
    LedGpioConfing();
    button_gpio_init();
    LCD_Init();

    // Load ROM from embedded array
    if (InfoNES_Load("zelda.nes") == 0)
    {
        printf("ROM loaded, starting emulation...\n");
        // FrameSkip is dynamically managed by InfoNES_Wait

        // Run the emulator (this never returns)
        InfoNES_Main();
    }
    else
    {
        printf("ERROR: Failed to load ROM!\n");
        while (1) { delay_ms(1000); }
    }
}
