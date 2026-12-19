// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>

namespace save_compat {
// Dawn of Sorrow (ACVJ) passes a 32-bit initial value to the ARM9 CRC16
// service. Previous HD builds truncate it to 16 bits. Use that BIOS for
// existing HD saves, and the libretro/melonDS BIOS for new or shared saves.
// This check only reads the header. It never edits or re-signs game data.
constexpr bool usesPreviousHD(const uint8_t *save, size_t size) {
    if (!save || size != 8192 || save[0] != 0xdf || save[1] != 0xc0 ||
        save[2] != 0xad || save[3] != 0xde)
        return false;
    uint16_t crc = save[0x90] | (save[0x91] << 8);
    for (size_t i = 0; i < 0x70; ++i) {
        crc ^= save[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xa001 : 0);
    }
    return crc == (save[0x80] | (save[0x81] << 8));
}
} // namespace save_compat
