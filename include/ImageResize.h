#pragma once

// Shrinking inked art without losing its lines. No window needed, so it is
// tested (tests/test_image_resize.cpp).

#include <cstdint>
#include <vector>

namespace ImageResize {

struct Image {
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;  // w * h * 4, rows from the top
};

// `from` at w x h: every source pixel counts by how much of it falls in each
// new one, averaged as light rather than as screen values, so thin black ink
// keeps its weight, then sharpened a touch for the size. Enlarging is smooth.
Image resize(const Image &from, int w, int h);

}  // namespace ImageResize
