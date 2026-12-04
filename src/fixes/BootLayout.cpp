#include "BootLayout.h"
#include "../teakra/src/makedsp1/sha256.h"

#include <array>
#include <cstring>

namespace melonDS::fixes {

BootLayout BootLayout::Identify(const std::uint8_t* rom, std::uint32_t size)
{
    BootLayout layout;
    if (!rom || size != (128u << 20) || std::memcmp(rom + 12, "AYTJ", 4) != 0)
        return layout;

    constexpr std::array<BYTE, 32> talesInnocenceRaSha256 = {
        0xf7, 0xe0, 0xa5, 0x32, 0xfc, 0x7f, 0x92, 0x73,
        0x62, 0x36, 0xe8, 0x72, 0x4d, 0x8d, 0x64, 0xad,
        0x01, 0xd3, 0x8e, 0x10, 0x7a, 0x1a, 0xd0, 0xe2,
        0x58, 0x6a, 0x45, 0xe0, 0xbd, 0xc0, 0x9f, 0xff
    };
    SHA256_CTX context;
    std::array<BYTE, 32> digest;
    sha256_init(&context);
    sha256_update(&context, rom, size);
    sha256_final(&context, digest.data());
    layout.talesInnocenceRa = digest == talesInnocenceRaSha256;
    return layout;
}

bool BootLayout::KeepsRegion2(std::uint32_t current, std::uint32_t requested,
                              std::uint32_t permissions) const
{
    constexpr auto ezdsLayout = 0x027E0021u;
    constexpr auto directLayout = 0x023E0021u;
    constexpr auto bootPermissions = 0x05100011u;
    return talesInnocenceRa && current == ezdsLayout && requested == directLayout
        && permissions == bootPermissions;
}

}
