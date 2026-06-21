# ESP32-S3 NES 掌机 — 硬件笔记

## 硬件连接

### LCD (320×240 SPI TFT)

| 信号 | ESP32 GPIO | 说明 |
|------|-----------|------|
| SCLK | 6 | SPI 时钟 |
| MOSI | 5 | SPI 数据 |
| RES  | 4 | 复位 |
| DC   | 3 | 数据/命令选择 |
| CS   | 2 | 片选 |
| BLK  | 1 | 背光 (高电平亮) |

SPI 配置：`SPI2_HOST`, Mode 0, 60MHz, 手动 CS, DMA 队列传输。

### 按键 (GPIO 上拉输入, 低电平有效)

| 功能 | GPIO | NES 映射 |
|------|------|---------|
| 左   | 46 | D-Pad Left |
| 上   | 41 | D-Pad Up |
| 右   | 17 | D-Pad Right |
| 下   | 15 | D-Pad Down |
| A    | 16 | A |
| B    | 18 | B |
| Start| 42 | Start |
| Select|45 | Select |
| 未用 | 21 | — |
| 未用 | 40 | — |

所有按键独立，无组合键。

### LED

GPIO 48, 高电平点亮。

---

## LCD 初始化

关键寄存器：
- **MADCTL (0x36)**: `0x28` — MV=1, RGB=1（横屏，无翻转）
- **COLMOD (0x3A)**: `0x55` — 16-bit/pixel
- **背光**: `LCD_BLK_Set()` 必须在 init 中调用

### 显示方向

`USE_HORIZONTAL` = 2 → `LCD_W=320, LCD_H=240`（横屏 320×240）。

---

## 颜色格式

标准 RGB565。调色板预置大端序（`__builtin_bswap16` 转换后写入 WorkFrame），DMA 直接发送无需额外字节交换。

### 调色板

使用 Firebrandx Smooth NES 64 色调色板，预交换为大端序。

---

## 画面渲染管线

```
NES PPU → WorkFrame (PSRAM, BE像素)
       → esp_cache_msync (PSRAM → 物理内存)
       → LCD_Address_Set(32, 0, 287, 239)
       → spi_device_polling_transmit 逐块 8K 像素 DMA
       → LCD 显示
```

无中间 framebuffer，WorkFrame 直接 DMA 到 LCD 的 NES 区域（列 32-287）。

侧边黑条（列 0-31 和 288-319）启动时用 `LCD_Fill` 一次性填充。

---

## 内存布局

| 区域 | 大小 | 用途 |
|------|------|------|
| 内部 SRAM | ~200KB 可用 | ChrBuf (32KB), PPURAM, CPU RAM, ROM (小游戏) |
| PSRAM | 8MB | WorkFrame (122KB), DRAM, 大 ROM, Mapper 数组 |
| Flash | 8MB | 固件 + 嵌入式 ROM (~430KB for SMB, ~785KB for SMB3) |

### PSRAM 使用注意

- WorkFrame 在 PSRAM，DMA 前需 `esp_cache_msync` 刷新 CPU 缓存
- 内部 SRAM 的 `LCD_PushFramebuffer` 缓存刷新为无害操作（地址不在缓存区域）
- 大 ROM (≥128KB PRG) 从 PSRAM 分配

---

## SPI DMA 传输

使用 `spi_device_polling_transmit` 逐块 8192 像素 (16KB) 发送，CS 手动保持低电平跨块。避免队列传输导致的画面不完整问题。

60MHz SPI 时钟下，120KB WorkFrame 传输约 16ms。

---

## ROM 转换

```bash
python convert_rom.py SMB.nes
python convert_rom.py "Super Mario Bros. 3 (USA).nes"
```

生成 `main/nes_rom.h`，包含 `nes_rom_data[]` 数组。`InfoNES_ReadRom` 忽略文件名参数，始终从嵌入式数组读取。

---

## 编译烧录

环境：ESP-IDF v6.0.1

```bash
idf.py build
idf.py -p COM8 flash
```

或运行 `build_flash.bat`。
