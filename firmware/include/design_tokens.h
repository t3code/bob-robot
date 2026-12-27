// Erzeugt aus design/tokens.json mit tools/gen_tokens.py. Nicht von Hand ändern.
#pragma once
#include <cstdint>

namespace tokens {
constexpr uint32_t kColorBackgroundRgb = 0x060A0B;
constexpr uint32_t kColorSurfaceRgb = 0x0B1213;
constexpr uint32_t kColorLineRgb = 0x1D3A38;
constexpr uint32_t kColorHudRgb = 0x73FFD9;
constexpr uint32_t kColorTextMutedRgb = 0x5D8580;
constexpr uint32_t kColorActiveRgb = 0xFF8A1F;
constexpr uint32_t kColorAlarmRgb = 0xFF3B30;
constexpr uint32_t kColorAlarmFillRgb = 0xA81C16;
constexpr int16_t kCornerCutPx = 8;
constexpr int16_t kLineWidthPx = 1;
constexpr int16_t kTouchMinPhonePx = 44;
constexpr int16_t kTouchMinDisplayPx = 56;
constexpr int16_t kDisplaySafeInsetPx = 16;
}  // namespace tokens
