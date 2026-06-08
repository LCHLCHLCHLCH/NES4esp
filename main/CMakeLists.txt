# InfoNES core source files (mapper files are #include'd by InfoNES_Mapper.cpp)
set(INFONES_SRCS
    "InfoNES/src/InfoNES.cpp"
    "InfoNES/src/InfoNES_Mapper.cpp"
    "InfoNES/src/InfoNES_pAPU.cpp"
    "InfoNES/src/K6502.cpp"
)

idf_component_register(SRCS 
                        "main.cpp"
                        "psram_test.c"
                        "nes_frontend.cpp"
                        "Drivers/LED/led.c"
                        "Drivers/LCD/lcd.c"
                        "Drivers/LCD/lcd_init.c"
                        "Drivers/delay/delay.c"
                        "Drivers/button/button.c"
                        ${INFONES_SRCS}

                    INCLUDE_DIRS 
                        "."
                        "./InfoNES/src"
                        "./InfoNES/src/mapper"
                        "./Drivers/LED"
                        "./Drivers/LCD"
                        "./Drivers/delay"
                        "./Drivers/button"
                        "./Drivers"
                    )

# Define ESP32 platform to skip built-in BSS definitions in InfoNES
# (they are provided in nes_frontend.cpp with PSRAM placement)
target_compile_definitions(__idf_main PRIVATE INFONES_ESP32_PLATFORM)

# InfoNES is old C++ code; suppress warnings that -Werror would reject
# Use generator expressions to apply C++-only flags to C++ files only
target_compile_options(__idf_main PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-narrowing>
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-register>
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-write-strings>
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-sequence-point>
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-parentheses>
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-implicit-fallthrough>
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-aggressive-loop-optimizations>
    -Wno-type-limits
    -Wno-unused-variable
    -Wno-unused-but-set-variable
    -Wno-sign-compare
    -Wno-format
    -Wno-unused-function
    -Wno-conversion
    -Wno-maybe-uninitialized
)