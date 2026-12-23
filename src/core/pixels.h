#pragma once
#include <cstdint>
#include <vector>

// An image in memory: premultiplied BGRA, top row first, w*h*4 bytes (what Direct2D and the shell's icons use).
struct Pixels {
    int w = 0, h = 0;
    std::vector<uint8_t> bgra;
    bool Empty() const { return bgra.empty(); }
};
