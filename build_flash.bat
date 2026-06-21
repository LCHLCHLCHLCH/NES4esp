@echo off
set IDF_PATH=C:\esp\v6.0.1\esp-idf
set IDF_TOOLS_PATH=C:\Espressif\tools
set IDF_PYTHON_ENV_PATH=C:\Espressif\tools\python\v6.0.1\venv
set ESP_IDF_VERSION=6.0.1
set IDF_CCACHE_ENABLE=0

set PATH=C:\Espressif\tools\xtensa-esp-elf\esp-15.2.0_20251204\xtensa-esp-elf\bin;%PATH%
set PATH=C:\Espressif\tools\riscv32-esp-elf\esp-15.2.0_20251204\riscv32-esp-elf\bin;%PATH%
set PATH=C:\Espressif\tools\idf-exe\1.0.3;%PATH%
set PATH=C:\Espressif\tools\ninja\1.12.1;%PATH%
set PATH=C:\Espressif\tools\cmake\4.0.3\bin;%PATH%
set PATH=C:\Espressif\tools\ccache\4.12.1;%PATH%
set PATH=C:\Espressif\tools\dfu-util\0.11\dfu-util-0.11-win64;%PATH%
set PATH=C:\Espressif\tools\openocd-esp32\v0.12.0-esp32-20260304\openocd-esp32\bin;%PATH%
set PATH=C:\Espressif\tools\esp32ulp-elf\2.38_20240113\esp32ulp-elf\bin;%PATH%
set PATH=C:\Espressif\tools\python\v6.0.1\venv\Scripts;%PATH%

idf.py -p COM8 build flash
