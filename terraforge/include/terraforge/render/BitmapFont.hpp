#ifndef TERRAFORGE_RENDER_BITMAPFONT_HPP
#define TERRAFORGE_RENDER_BITMAPFONT_HPP

#include <string>

#include "Framebuffer.hpp"
#include "terraforge/core/Types.hpp"

namespace tf {

/** Tiny 3x5 bitmap font for deterministic, dependency-free HUD text. */
class BitmapFont {
 public:
  static constexpr int glyphW = 3;
  static constexpr int glyphH = 5;

  // Each glyph is 5 rows of 3 bits, row 0 in the least significant bits.
  static constexpr u32 glyph(char c) {
    if (c >= 'A' && c <= 'Z') return kLetters[c - 'A'];
    if (c >= '0' && c <= '9') return kDigits[c - '0'];
    switch (c) {
      case ' ': return 0u;
      case '.': return 0x08u;
      case ':': return 0x24u;
      case '-': return 0x1cu;
      case '/': return 0x15u;
      case '+': return 0x1du;
      case '#': return 0x3fu;
      case '!': return 0x0au;
      case '?': return 0x0bu;
      default: return 0u;
    }
  }

  static void drawText(Framebuffer& fb, int x, int y, const std::string& text,
                       u32 color, int scale = 1) {
    if (scale < 1) scale = 1;
    int cursor = x;
    for (const char c : text) {
      const u32 bits = glyph(c);
      for (int row = 0; row < glyphH; ++row) {
        for (int col = 0; col < glyphW; ++col) {
          if ((bits >> (row * glyphW + col)) & 1u) {
            fb.rect(cursor + col * scale, y + row * scale, scale, scale, color);
          }
        }
      }
      cursor += (glyphW + 1) * scale;
    }
  }

  static int textWidth(const std::string& text, int scale = 1) {
    return static_cast<int>(text.size()) * (glyphW + 1) * scale;
  }

 private:
  static constexpr u32 kLetters[26] = {
      0x15u, 0x17u, 0x11u, 0x1bu, 0x19u, 0x1du, 0x11u, 0x15u,
      0x04u, 0x0eu, 0x16u, 0x01u, 0x15u, 0x15u, 0x0eu, 0x17u,
      0x1du, 0x17u, 0x11u, 0x07u, 0x15u, 0x15u, 0x15u, 0x15u,
      0x14u, 0x0bu};
  static constexpr u32 kDigits[10] = {
      0x0eu, 0x04u, 0x1du, 0x1du, 0x13u, 0x19u, 0x19u, 0x07u,
      0x1fu, 0x1du};
};

}  // namespace tf

#endif  // TERRAFORGE_RENDER_BITMAPFONT_HPP
