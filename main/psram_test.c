#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "esp_system.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

#include "psram_test.h"

#define TEST_SIZE (512 * 1024)   // 512KB test buffer

static bool test_sequential_rw(uint8_t *buf, size_t size)
{
    printf("  [1/3] Sequential write (0x00..0xFF pattern)... ");
    for (size_t i = 0; i < size; i++) {
        buf[i] = (uint8_t)(i & 0xFF);
    }

    printf("readback... ");
    for (size_t i = 0; i < size; i++) {
        if (buf[i] != (uint8_t)(i & 0xFF)) {
            printf("FAIL at offset %u: wrote 0x%02X, read 0x%02X\n",
                   (unsigned)i, (unsigned)(i & 0xFF), buf[i]);
            return false;
        }
    }
    printf("OK\n");
    return true;
}

static bool test_inverse_pattern(uint8_t *buf, size_t size)
{
    printf("  [2/3] Inverse pattern (0xAA / 0x55)... ");

    // Write 0xAA
    memset(buf, 0xAA, size);
    // Verify 0xAA
    for (size_t i = 0; i < size; i++) {
        if (buf[i] != 0xAA) {
            printf("FAIL at offset %u (0xAA): read 0x%02X\n",
                   (unsigned)i, buf[i]);
            return false;
        }
    }

    // Write 0x55
    memset(buf, 0x55, size);
    // Verify 0x55
    for (size_t i = 0; i < size; i++) {
        if (buf[i] != 0x55) {
            printf("FAIL at offset %u (0x55): read 0x%02X\n",
                   (unsigned)i, buf[i]);
            return false;
        }
    }

    printf("OK\n");
    return true;
}

static bool test_random_access(uint8_t *buf, size_t size)
{
    printf("  [3/3] Random access (64 sparse locations)... ");

    // Clear the buffer
    memset(buf, 0x00, size);

    // Write 64 random-ish locations
    uint32_t seed = 0xDEADBEEF;
    struct { size_t offset; uint32_t value; } spots[64];

    for (int i = 0; i < 64; i++) {
        seed = seed * 1103515245 + 12345;
        spots[i].offset = seed % (size - 4);
        spots[i].value  = seed;
        *(uint32_t *)(buf + spots[i].offset) = spots[i].value;
    }

    // Read back and verify
    for (int i = 0; i < 64; i++) {
        uint32_t val = *(uint32_t *)(buf + spots[i].offset);
        if (val != spots[i].value) {
            printf("FAIL at offset %u: wrote 0x%08lX, read 0x%08lX\n",
                   (unsigned)spots[i].offset, spots[i].value, val);
            return false;
        }
    }

    printf("OK\n");
    return true;
}

bool psram_test_run(void)
{
    printf("\n");
    printf("========================================\n");
    printf("  PSRAM Read/Write Test\n");
    printf("========================================\n");

    // -- Check PSRAM availability --
    size_t psram_size = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    printf("PSRAM free size: %u bytes (%u KB)\n",
           (unsigned)psram_size, (unsigned)(psram_size / 1024));

    if (psram_size == 0) {
        printf("\n");
        printf("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!\n");
        printf("  ERROR: No PSRAM detected!\n");
        printf("  Check hardware and sdkconfig.\n");
        printf("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!\n");
        return false;
    }

    // -- Allocate test buffer from PSRAM --
    printf("Allocating %u KB from PSRAM... ", (unsigned)(TEST_SIZE / 1024));
    uint8_t *buf = (uint8_t *)heap_caps_malloc(TEST_SIZE, MALLOC_CAP_SPIRAM);
    if (!buf) {
        printf("FAIL (malloc returned NULL)\n");
        return false;
    }
    printf("OK (ptr=%p)\n", (void *)buf);

    // -- Run tests --
    bool pass = true;
    pass = test_sequential_rw(buf, TEST_SIZE) && pass;
    pass = test_inverse_pattern(buf, TEST_SIZE)   && pass;
    pass = test_random_access(buf, TEST_SIZE)     && pass;

    // -- Cleanup --
    heap_caps_free(buf);
    printf("Buffer freed.\n");

    // -- Summary --
    printf("\n");
    if (pass) {
        printf("========================================\n");
        printf("  ALL TESTS PASSED - PSRAM is working!\n");
        printf("========================================\n");
    } else {
        printf("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!\n");
        printf("  SOME TESTS FAILED - check hardware\n");
        printf("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!\n");
    }
    printf("\n");

    return pass;
}
