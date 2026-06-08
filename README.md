# ESP32-S3 NES 掌机

基于 **ESP32-S3** + **ST7735R 128×128 LCD** 的 NES 模拟器掌机。移植自 [InfoNES](http://www.geocities.co.jp/Playtown/2004/nes/) 模拟器核心。

## 硬件

| 组件 | 型号 |
|------|------|
| 主控 | ESP32-S3 (240MHz, 8MB Flash, 8MB PSRAM) |
| 屏幕 | ST7735R 1.44" 128×128 SPI TFT |
| 按键 | 6 个轻触按键 (← ↑ → ↓ 跳 冲) |
| LED | GPIO48 |

## 运行效果

| 游戏 | Mapper | ROM | 状态 |
|------|--------|-----|------|
| **Super Mario Bros.** | 0 (NROM) | 40KB | ✅ 流畅 60fps |
| **The Legend of Zelda** | 1 (MMC1) | 128KB | ✅ 流畅 60fps (支持存档) |
| **Super Mario Bros. 3** | 4 (MMC3) | 393KB | ✅ 流畅 60fps (自动跳帧) |

## 按键操作

| ESP32 按键 | NES 功能 |
|-----------|---------|
| ← → | 左右移动 |
| ↑ ↓ | 上下移动 |
| 跳 | A |
| 冲 | B |
| 跳 + 冲 (同时长按) | Start |
| 冲 (长按) | Select |

## 编译

```bash
# 设置 ESP-IDF 环境
. /path/to/esp-idf/export.sh

# 编译
idf.py build

# 烧录 (修改 COM 端口)
idf.py -p COM8 flash
```

## 目录结构

```
├── main/
│   ├── main.cpp              # 入口，初始化硬件 + 启动模拟器
│   ├── nes_frontend.cpp      # InfoNES 系统层实现 (画面/按键/存档)
│   ├── nes_rom.h             # 嵌入式 ROM (编译时嵌入)
│   ├── psram_test.c/h        # PSRAM 读写测试
│   ├── CMakeLists.txt        # ESP-IDF 组件注册
│   ├── InfoNES/              # NES 模拟器核心
│   │   └── src/
│   │       ├── InfoNES.cpp/h        # NES 主循环
│   │       ├── InfoNES_Mapper.cpp/h # Mapper 注册表
│   │       ├── InfoNES_pAPU.cpp/h   # 音频 (桩)
│   │       ├── K6502.cpp/h          # 6502 CPU 模拟
│   │       └── mapper/              # 138 个 Mapper
│   └── Drivers/              # 外设驱动
│       ├── LCD/              # ST7735R 驱动
│       ├── button/           # GPIO 按键
│       ├── LED/              # LED 控制
│       └── delay/            # 延时函数
├── CMakeLists.txt            # 顶层 CMake
├── sdkconfig.defaults        # ESP32-S3 默认配置
└── HARDWARE_NOTES.md         # 硬件连接 / 调试笔记
```

## 画面缩放

NES 256×240 → 整数 2:1 缩放 → 128×120，居中放入 128×128 屏幕，上下各 4px 黑边。无闪烁、无锯齿。

## 存档 (Zelda, Metroid 等)

- 使用 ESP32 NVS (非易失性存储) 保存 8KB SRAM
- 启动时自动加载，游戏中每 5 秒自动保存
- 串口输出 `NES: SRAM saved to flash` 确认保存

## 帧率控制

动态跳帧策略：跟踪实际耗时，跟不上 60fps 时自动跳过渲染帧，游戏时间感不变。

## Memory 架构

```
┌──────────────────────┐
│ 内部 SRAM (~200KB)   │ ← ChrBuf, PPURAM, RAM, SRAM, display_mem
├──────────────────────┤
│ PSRAM (8MB)          │ ← WorkFrame, 大 ROM (>90KB), Mapper 数组
├──────────────────────┤
│ Flash (8MB)          │ ← 固件 + 嵌入式 ROM
└──────────────────────┘
```

## 许可

本项目的 NES 模拟器核心来自 InfoNES (Jay's Factory)，遵循原项目许可。

游戏 ROM 需自行提供，本项目不包含任何版权 ROM。
