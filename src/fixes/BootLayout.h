#pragma once

#include <cstdint>

namespace melonDS::fixes {

class BootLayout
{
public:
    static BootLayout Identify(const std::uint8_t* rom, std::uint32_t size);
    bool KeepsRegion2(std::uint32_t current, std::uint32_t requested, std::uint32_t permissions) const;

private:
    bool talesInnocenceRa = false;
};

}
