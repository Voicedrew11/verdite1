#ifndef VERDITE_KEYCAP_LETTERS_H
#define VERDITE_KEYCAP_LETTERS_H
// The letters printed on the keys (ui_keycaps.h): Barlow Semi Condensed
// SemiBold baked into pictures of its letters by tools/make_keycap_letters.py
// (keycap_letters_data.h). The arrow keys' arrows (code page 437's characters)
// are shapes of their own.
#include <cstdint>
#include <string_view>
#include <vector>

namespace verdite::ui {

inline constexpr char arrow_up = '\x18', arrow_down = '\x19', arrow_right = '\x1a', arrow_left = '\x1b';

// A letter's picture: its place from the pen on the baseline (left; top, rows
// above it), in rows, and where its coverage starts.
struct LetterGlyph {
    char character;
    std::int16_t left, top;
    std::uint16_t width, height, advance;
    std::uint32_t start;
};

// Whether every character of a label has a picture (or is an arrow).
[[nodiscard]] bool letters_drawable(std::string_view text);

// A line of letters laid out in a picture's texels.
class LetterText {
public:
    // Centred on (centre_x, centre_y), a capital cap_height texels tall.
    LetterText(std::string_view text, float centre_x, float centre_y, float cap_height);

    // How much of the letters' ink is at a point, 0 to 1.
    [[nodiscard]] float ink(float x, float y) const;

    // How wide text is, in texels, a capital cap_height tall.
    [[nodiscard]] static float width_for(std::string_view text, float cap_height);

private:
    struct Placed {
        int glyph = -1;     // (in the glyphs; -1: an arrow)
        char arrow = 0;
        float x0 = 0, y0 = 0;
    };
    std::vector<Placed> placed_;
    float scale_;   // (texels to a row of the letters' pictures)
    float left_ = 0, top_ = 0, right_ = 0, bottom_ = 0;
};

} // namespace verdite::ui

#endif // VERDITE_KEYCAP_LETTERS_H
