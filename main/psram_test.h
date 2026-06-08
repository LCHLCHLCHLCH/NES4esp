#ifndef PSRAM_TEST_H
#define PSRAM_TEST_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// 运行 PSRAM 读写测试，返回 true 表示全部通过
bool psram_test_run(void);

#ifdef __cplusplus
}
#endif

#endif
