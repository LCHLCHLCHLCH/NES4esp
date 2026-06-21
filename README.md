# ESP32-S3 NES 掌机

基于 **ESP32-S3** + **320×240 LCD** 的 NES 模拟器掌机。移植自 [InfoNES](https://github.com/jay-kumogata/InfoNES) 模拟器核心。

## 硬件

| 组件 | 型号 |
|------|------|
| 主控 | ESP32-S3 (240MHz, 8MB Flash, 8MB PSRAM) |
| 屏幕 | 320×240 SPI TFT |
| 按键 | 10 个轻触按键 |
| LED | GPIO48 |

## 运行效果

| 游戏 | Mapper | ROM | 状态 |
|------|--------|-----|------|
| **Super Mario Bros.** | 0 (NROM) | 40KB | ✅ 12-14fps（自动跳帧，逻辑全速） |
| **Super Mario Bros. 3** | 4 (MMC3) | 393KB | ✅ 12-14fps（自动跳帧，逻辑全速） |
| **The Legend of Zelda** | 1 (MMC1) | 128KB | 待测试（支持 SRAM 存档） |

## 按键操作

| 物理按键 | GPIO | NES 功能 |
|---------|------|---------|
| 左 | 46 | ← |
| 上 | 41 | ↑ |
| 右 | 17 | → |
| 下 | 15 | ↓ |
| 跳 | 16 | A |
| 冲 | 18 | B |
| — | 42 | Start |
| — | 45 | Select |
| — | 21 | 未使用 |
| — | 40 | 未使用 |

所有按键均为独立专用，无组合键。

## 编译

```bash
# 设置 ESP-IDF 环境
. /path/to/esp-idf/export.sh

# 编译
idf.py build

# 烧录 (修改 COM 端口)
idf.py -p COM8 flash
```

或运行 `build_flash.bat`。需要 ESP-IDF v6.0.1。

## 目录结构

```
├── main/
│   ├── main.cpp              # 入口，初始化硬件 + 启动模拟器
│   ├── nes_frontend.cpp      # InfoNES 系统层实现 (画面/按键/存档/帧率)
│   ├── nes_rom.h             # 嵌入式 ROM (convert_rom.py 生成)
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
│       ├── LCD/              # LCD 驱动 (SPI DMA)
│       ├── button/           # GPIO 按键
│       ├── LED/              # LED 控制
│       └── delay/            # 延时函数
├── CMakeLists.txt            # 顶层 CMake
├── sdkconfig.defaults        # ESP32-S3 默认配置
├── convert_rom.py            # ROM 转换工具
├── build_flash.bat           # 编译烧录脚本
└── HARDWARE_NOTES.md         # 硬件连接 / 调试笔记
```

## 画面

NES 256×240 → 1:1 像素居中放入 320×240 屏幕，左右各 32px 黑边。无缩放，无锯齿。

右上角实时显示 FPS。

## 存档 (Zelda, Metroid 等)

- 使用 ESP32 NVS (非易失性存储) 保存 8KB SRAM
- 启动时自动加载，游戏中每 5 秒自动保存

## 帧率控制

动态跳帧策略：跟踪实际耗时，跟不上 60fps 时自动跳过渲染帧（当前 12-14fps 显示，~55fps 游戏逻辑）。

## 内存架构

```
┌───────────────────────────┐
│ 内部 SRAM (~200KB)        │ ← ChrBuf (32KB), PPURAM, RAM, ROM (小游戏), bounce buffer
├───────────────────────────┤
│ PSRAM (8MB)               │ ← WorkFrame (122KB), DRAM, 大 ROM (≥90KB), Mapper 数组
├───────────────────────────┤
│ Flash (8MB)               │ ← 固件 + 嵌入式 ROM
└───────────────────────────┘
```

## 许可

本项目的 NES 模拟器核心来自 InfoNES (Jay's Factory)，遵循原项目许可。

游戏 ROM 需自行提供，本项目不包含任何版权 ROM。
