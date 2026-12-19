#pragma once

#include <imgui.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

#include "NetworkProtocol.h"

// The run recap screen (docs/design/DECISIONS.md, "Run recap"): after a won
// run's ending title, the numbers the server took when the last boss fell.
// The drawing is in RunRecapScreen.cpp; the rules that decide what fits are
// here, so they can be tested.
namespace RunRecapScreen {

// A count with thousands separators: 1234567 -> "1,234,567". From 100 million
// up it is "123.4M", and from a billion "4.3B", so the biggest number still fits its column.
inline std::string grouped(uint32_t n) {
  if (n >= 1000000000u) {
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "%.1fB", n / 1000000000.0);
    return buffer;
  }
  if (n >= 100000000u) {
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "%.1fM", n / 1000000.0);
    return buffer;
  }
  std::string digits = std::to_string(n), out;
  const int len = static_cast<int>(digits.size());
  for (int i = 0; i < len; i++) {
    if (i > 0 && (len - i) % 3 == 0) out.push_back(',');
    out.push_back(digits[i]);
  }
  return out;
}

// The height of one hero's row, so every hero (up to RUN_RECAP_MAX_ROWS)
// fits the table without scrolling.
constexpr float TABLE_H = 372.0f;
constexpr float MAX_ROW_H = 84.0f;
inline float rowHeight(int rows) {
  return std::min(MAX_ROW_H, TABLE_H / static_cast<float>(std::max(1, rows)));
}

// A hero's share of the crew's total, 0..1 (0 when the crew has none). Shown
// as a bar of the whole crew's number, never as a rank.
inline float share(uint32_t mine, uint64_t total) {
  return total == 0 ? 0.0f
                    : std::min(1.0f, static_cast<float>(
                                         static_cast<double>(mine) / total));
}

// Draws the recap for `localId` (marked "you"), `shownS` seconds in. UI
// units: the game's fixed 1280x720.
void draw(const RunRecapPacket& recap, uint32_t localId, float shownS,
          ImVec2 windowSize, ImVec2 framebufferScale);

}  // namespace RunRecapScreen
