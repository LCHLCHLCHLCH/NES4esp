# ESP32-S3 NES 掌机 — 硬件笔记

## 硬件连接

### LCD (ST7735R 1.44" 128×128, SPI)

| 信号 | ESP32 GPIO | 说明 |
|------|-----------|------|
| SCL  | 14 | SPI 时钟 |
| MOSI | 13 | SPI 数据 |
| RES  | 12 | 复位 |
| DC   | 11 | 数据/命令选择 |
| CS   | 10 | 片选 |
| BLK  | 9  | 背光 (高电平亮) |

SPI 配置：`SPI2_HOST`, Mode 3, 80MHz, DMA 传输。

### 按键 (GPIO 上拉输入, 低电平有效)

| 功能 | GPIO | NES 映射 |
|------|------|---------|
| 左   | 1  | D-Pad Left |
| 上   | 2  | D-Pad Up |
| 右   | 3  | D-Pad Right |
| 下   | 4  | D-Pad Down |
| 跳   | 5  | A |
| 冲   | 6  | B |

### 按键组合

| 组合 | NES 功能 |
|------|---------|
| 跳 + 冲 同时长按 | Start |
| 冲 长按 | Select |

### LED

GPIO 48, 低电平点亮。

---

## LCD 初始化

必须使用 `send_init_command2()`（对应商家的 ST7735R 初始化序列）。

关键寄存器：
- **MADCTL (0x36)**: `0xC8` — MX=1, MY=1, RGB=1
- **COLMOD (0x3A)**: `0x55` — 16-bit/pixel
- **背光**: `LCD_BLK_Set()` 必须在 init 中调用

---

## 颜色格式

标准 RGB565：`(R>>3)<<11 | (G>>2)<<5 | (B>>3)`

ESP32 是小端序，DMA 发 `uint16_t` 时低字节先发。ST7735 期望高字节先发。传输前用 `__builtin_bswap16()` 交换字节序。

---

## 内存布局

| 区域 | 大小 | 用途 |
|------|------|------|
| 内部 SRAM | ~200KB 可用 | ChrBuf (32KB), PPURAM (16KB), CPU RAM (8KB), SRAM (8KB), display_mem (32KB), ROM/VROM (小游戏) |
| PSRAM | 8MB | WorkFrame (122KB), 大 ROM (≥128KB), 大 mapper 数组 |
| Flash | 8MB | 固件 + 嵌入式 ROM (~770KB for SMB3) |

### PSRAM 使用策略

- **适合放 PSRAM**: 顺序访问 (WorkFrame), 大块不频繁访问 (Mapper RAM)
- **必须内部 SRAM**: PPU 随机访问 (ChrBuf), CPU 取指 (ROM < 90KB 时), display_mem (DMA)

---

## 编译烧录

环境：ESP-IDF v6.0.1

```bash
idf.py build
idf.py -p COM8 flash
```

或直接运行 `build_flash.bat`。

---

## 调色板

使用 Firebrandx Smooth NES 64 色调色板，转换为 RGB565 格式。
