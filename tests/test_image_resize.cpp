// Shrinking art (include/ImageResize.h): lines survive, clear edges do not
// darken, and nothing reads outside the picture.
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <iostream>

#include "ImageResize.h"

using ImageResize::Image;
using ImageResize::resize;

namespace {

Image filled(int w, int h, uint8_t v, uint8_t a = 255) {
  Image i{w, h, {}};
  for (int k = 0; k < w * h; k++) {
    i.rgba.insert(i.rgba.end(), {v, v, v, a});
  }
  return i;
}

void testFlatStaysFlat() {
  for (int side : {1, 7, 75, 113, 300}) {
    const Image out = resize(filled(256, 200, 90), side, side);
    assert(out.w == side && out.h == side);
    assert(out.rgba.size() == static_cast<size_t>(side) * side * 4);
    for (size_t k = 0; k < out.rgba.size(); k += 4) {
      assert(std::abs(out.rgba[k] - 90) <= 1 && out.rgba[k + 3] == 255);
    }
  }
}

// A two-pixel ink line on white, shrunk 6.8 times: every new column it covers
// is darker, by about the same wherever the line happens to fall. Picking
// single pixels, as one crude step does, loses it at some places.
void testThinLineIsNeverLost() {
  int lightest = 0, darkest = 255;
  for (int at = 100; at < 107; at++) {
    Image in = filled(512, 8, 255);
    for (int y = 0; y < 8; y++) {
      for (int x = at; x < at + 2; x++) {
        for (int c = 0; c < 3; c++) in.rgba[(y * 512 + x) * 4 + c] = 0;
      }
    }
    const Image out = resize(in, 75, 1);
    int missing = 0;
    for (int x = 0; x < 75; x++) missing += 255 - out.rgba[x * 4];
    assert(missing > 25);
    lightest = std::max(lightest, missing);
    darkest = std::min(darkest, missing);
  }
  assert(lightest - darkest < 25);
}

// Averaged as light: half black, half white is 186, not 128.
void testAveragesLight() {
  Image in = filled(64, 64, 0);
  for (size_t k = 0; k < in.rgba.size(); k += 8) {
    for (int c = 0; c < 3; c++) in.rgba[k + c] = 255;
  }
  const Image out = resize(in, 16, 16);
  assert(std::abs(out.rgba[0] - 186) <= 2);
}

// Colour under a clear pixel does not leak into the edge.
void testClearPixelsHaveNoColour() {
  Image in = filled(8, 8, 200);
  for (int k = 0; k < 64; k += 2) {
    in.rgba[k * 4] = in.rgba[k * 4 + 1] = in.rgba[k * 4 + 2] = 0;
    in.rgba[k * 4 + 3] = 0;
  }
  const Image out = resize(in, 4, 4);
  assert(std::abs(out.rgba[0] - 200) <= 1);
  assert(std::abs(out.rgba[3] - 128) <= 1);
}

}  // namespace

int main() {
  testFlatStaysFlat();
  testThinLineIsNeverLost();
  testAveragesLight();
  testClearPixelsHaveNoColour();
  std::cout << "ImageResize tests passed\n";
  return 0;
}
