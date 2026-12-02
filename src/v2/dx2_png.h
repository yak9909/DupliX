#pragma once

#include <cstdint>
#include <string>

namespace dx2 {

// Writes top-down, straight-alpha BGRA pixels to a PNG.
bool SavePngBgra(const std::wstring& path, const uint8_t* bgra, int width, int height, int stride);

}  // namespace dx2
