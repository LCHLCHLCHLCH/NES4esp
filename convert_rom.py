# Convert a .nes ROM file to an embedded C header (main/nes_rom.h)
# Usage: python convert_rom.py <rom_file.nes>
import sys

if len(sys.argv) < 2:
    print("Usage: python convert_rom.py <rom_file.nes>")
    print("Example: python convert_rom.py SMB.nes")
    sys.exit(1)

rom_file = sys.argv[1]

with open(rom_file, 'rb') as f:
    data = f.read()

print(f"ROM: {rom_file} ({len(data)} bytes)")

# Read header
nes_id = data[0:4]
prg_size = data[4] * 16
chr_size = data[5] * 8
flags6 = data[6]
flags7 = data[7]
mapper = (flags7 & 0xF0) | ((flags6 >> 4) & 0x0F)
print(f"PRG: {prg_size}KB  CHR: {chr_size}KB  Mapper: {mapper}")
print(f"SRAM: {'Yes' if (flags6 & 2) else 'No'}  Trainer: {'Yes' if (flags6 & 4) else 'No'}")

with open('main/nes_rom.h', 'w') as out:
    out.write(f'// Auto-generated from {rom_file}\n')
    out.write('#ifndef NES_ROM_H\n')
    out.write('#define NES_ROM_H\n\n')
    out.write(f'static const unsigned int nes_rom_size = {len(data)};\n')
    out.write(f'static const unsigned char nes_rom_data[{len(data)}] = {{\n')
    for i in range(0, len(data), 16):
        chunk = data[i:i+16]
        hex_str = ', '.join(f'0x{b:02X}' for b in chunk)
        out.write(f'    {hex_str},\n')
    out.write('};\n\n')
    out.write('#endif\n')

print('Generated main/nes_rom.h — ready to build')
