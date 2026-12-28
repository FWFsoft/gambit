#include "ImageResize.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>

namespace ImageResize {

namespace {

constexpr float GAMMA = 2.2f;
constexpr float SHARPEN = 0.45f;

// Which source pixels make each new one along an axis, and how much of each.
struct Share {
  int from;
  float part;
};
std::vector<std::vector<Share>> shares(int from, int to) {
  std::vector<std::vector<Share>> all(static_cast<size_t>(to));
  const float scale = static_cast<float>(from) / static_cast<float>(to);
  for (int i = 0; i < to; i++) {
    auto &mine = all[static_cast<size_t>(i)];
    if (scale <= 1.0f) {  // enlarging: between the two nearest
      const float at = (static_cast<float>(i) + 0.5f) * scale - 0.5f;
      const float low = std::floor(at);
      const int a = static_cast<int>(low);
      mine.push_back({std::clamp(a, 0, from - 1), 1.0f - (at - low)});
      mine.push_back({std::clamp(a + 1, 0, from - 1), at - low});
      continue;
    }
    const float start = static_cast<float>(i) * scale, end = start + scale;
    for (int s = static_cast<int>(start);
         s < std::min(from, static_cast<int>(std::ceil(end))); s++) {
      const float covered = std::min(end, static_cast<float>(s + 1)) -
                            std::max(start, static_cast<float>(s));
      if (covered > 0) mine.push_back({s, covered / scale});
    }
  }
  return all;
}

}  // namespace

Image resize(const Image &from, int w, int h) {
  assert(from.w > 0 && from.h > 0 && w > 0 && h > 0);
  assert(from.rgba.size() == static_cast<size_t>(from.w) * from.h * 4);
  static const std::array<float, 256> toLight = [] {
    std::array<float, 256> table{};
    for (int i = 0; i < 256; i++) {
      table[i] = std::pow(static_cast<float>(i) / 255.0f, GAMMA);
    }
    return table;
  }();
  const size_t across = static_cast<size_t>(w);

  // Across, then down. Colour counts by its cover, so a clear edge never
  // darkens it.
  std::vector<float> rows(across * from.h * 4, 0.0f);
  const auto columns = shares(from.w, w);
  for (int y = 0; y < from.h; y++) {
    const uint8_t *line = &from.rgba[static_cast<size_t>(y) * from.w * 4];
    float *out = &rows[across * y * 4];
    for (size_t x = 0; x < across; x++, out += 4) {
      for (const Share &s : columns[x]) {
        const uint8_t *p = line + s.from * 4;
        const float a = static_cast<float>(p[3]) / 255.0f * s.part;
        for (int c = 0; c < 3; c++) out[c] += toLight[p[c]] * a;
        out[3] += a;
      }
    }
  }
  const auto lines = shares(from.h, h);
  std::vector<float> made(across * h * 4, 0.0f);
  for (int y = 0; y < h; y++) {
    float *out = &made[across * y * 4];
    for (const Share &s : lines[static_cast<size_t>(y)]) {
      const float *in = &rows[across * s.from * 4];
      for (size_t i = 0; i < across * 4; i++) out[i] += in[i] * s.part;
    }
    for (size_t x = 0; x < across; x++, out += 4) {
      const float a = std::max(out[3], 1e-4f);
      for (int c = 0; c < 3; c++) {
        out[c] = std::pow(std::min(out[c] / a, 1.0f), 1.0f / GAMMA);
      }
    }
  }

  Image result{w, h, std::vector<uint8_t>(across * h * 4)};
  const bool shrunk = w < from.w || h < from.h;
  auto value = [&](int x, int y, int c) {
    x = std::clamp(x, 0, w - 1);
    y = std::clamp(y, 0, h - 1);
    return made[(across * y + static_cast<size_t>(x)) * 4 + c];
  };
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      for (int c = 0; c < 4; c++) {
        float v = value(x, y, c);
        if (shrunk && c < 3) {
          // A 3 x 3 blur of about 0.8 pixels, and away from it.
          const float soft = (value(x - 1, y - 1, c) + value(x + 1, y - 1, c) +
                              value(x - 1, y + 1, c) + value(x + 1, y + 1, c)) *
                                 0.0571f +
                             (value(x, y - 1, c) + value(x, y + 1, c) +
                              value(x - 1, y, c) + value(x + 1, y, c)) *
                                 0.1248f +
                             v * 0.2724f;
          v += (v - soft) * SHARPEN;
        }
        result.rgba[(across * y + static_cast<size_t>(x)) * 4 + c] =
            static_cast<uint8_t>(
                std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
      }
    }
  }
  return result;
}

}  // namespace ImageResize
