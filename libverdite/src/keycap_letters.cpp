// The keys' letters (keycap_letters.h): Barlow's pictures read between their
// rows, the arrows as a shaft and a head.
#include "keycap_letters.h"

#include "keycap_letters_data.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>

namespace verdite::ui {
namespace {
namespace data = keycap_letters_data;

// An arrow's advance and parts, in capitals' heights.
constexpr float arrow_advance = 0.95f;
constexpr float arrow_shaft = 0.24f, arrow_head = 0.52f, arrow_head_width = 0.95f;

bool is_arrow(char c) {
    return c == arrow_up || c == arrow_down || c == arrow_left || c == arrow_right;
}

std::optional<std::size_t> glyph_of(char c) {
    for (std::size_t i = 0; i < data::glyphs.size(); ++i)
        if (data::glyphs[i].character == c)
            return i;
    return std::nullopt;
}

// A character's advance, in rows; 0 for one without a picture.
float advance_of(char c) {
    if (is_arrow(c))
        return arrow_advance * static_cast<float>(data::cap_height);
    const std::optional<std::size_t> g = glyph_of(c);
    return g ? static_cast<float>(data::glyphs[*g].advance) : 0.0f;
}

float coverage_texel(const LetterGlyph &g, int x, int y) {
    if (x < 0 || y < 0 || x >= g.width || y >= g.height)
        return 0.0f;
    const std::size_t at = g.start + (static_cast<std::size_t>(y) * g.width) + static_cast<std::size_t>(x);
    return at < data::coverage.size() ? static_cast<float>(data::coverage[at]) / 255.0f : 0.0f;
}

// A glyph's coverage at a point of its picture (rows from its corner), between its rows.
float coverage_at(const LetterGlyph &g, float u, float v) {
    u -= 0.5f;
    v -= 0.5f;
    const int x0 = static_cast<int>(std::floor(u)), y0 = static_cast<int>(std::floor(v));
    const float fx = u - static_cast<float>(x0), fy = v - static_cast<float>(y0);
    const float top = coverage_texel(g, x0, y0) + ((coverage_texel(g, x0 + 1, y0) - coverage_texel(g, x0, y0)) * fx);
    const float bottom =
        coverage_texel(g, x0, y0 + 1) + ((coverage_texel(g, x0 + 1, y0 + 1) - coverage_texel(g, x0, y0 + 1)) * fx);
    return top + ((bottom - top) * fy);
}

// Whether a point is on an arrow pointing up: across and along it from its
// middle, in shares of its height (along: up).
bool on_up_arrow(float across, float along) {
    constexpr float tip = 0.5f, head_base = tip - arrow_head;
    if (along > tip || along < -0.5f)
        return false;
    if (along >= head_base)
        return std::abs(across) <= (tip - along) / arrow_head * arrow_head_width / 2;
    return std::abs(across) <= arrow_shaft / 2;
}

bool on_arrow(char arrow, float across, float along) {
    switch (arrow) {
    case arrow_up: return on_up_arrow(across, along);
    case arrow_down: return on_up_arrow(across, -along);
    case arrow_right: return on_up_arrow(along, across);
    default: return on_up_arrow(along, -across);
    }
}
} // namespace

bool letters_drawable(std::string_view text) {
    return std::ranges::all_of(text, [](char c) { return is_arrow(c) || glyph_of(c).has_value(); });
}

LetterText::LetterText(std::string_view text, float centre_x, float centre_y, float cap_height)
    : scale_(cap_height / static_cast<float>(data::cap_height)) {
    float pen = centre_x - (width_for(text, cap_height) / 2);
    const float baseline = centre_y + (cap_height / 2);
    left_ = top_ = std::numeric_limits<float>::infinity();
    right_ = bottom_ = -std::numeric_limits<float>::infinity();
    for (const char c : text) {
        Placed p;
        float x1 = 0, y1 = 0;
        if (is_arrow(c)) {
            p.arrow = c;
            p.x0 = pen;
            p.y0 = baseline - cap_height;
            x1 = pen + (arrow_advance * cap_height);
            y1 = baseline;
        } else if (const std::optional<std::size_t> g = glyph_of(c)) {
            const LetterGlyph &glyph = data::glyphs[*g];
            p.glyph = static_cast<int>(*g);
            p.x0 = pen + (static_cast<float>(glyph.left) * scale_);
            p.y0 = baseline - (static_cast<float>(glyph.top) * scale_);
            x1 = p.x0 + (static_cast<float>(glyph.width) * scale_);
            y1 = p.y0 + (static_cast<float>(glyph.height) * scale_);
        } else {
            continue;
        }
        pen += advance_of(c) * scale_;
        left_ = std::min(left_, p.x0);
        top_ = std::min(top_, p.y0);
        right_ = std::max(right_, x1);
        bottom_ = std::max(bottom_, y1);
        placed_.push_back(p);
    }
}

float LetterText::ink(float x, float y) const {
    if (x < left_ || x > right_ || y < top_ || y > bottom_)
        return 0.0f;
    float out = 0.0f;
    const float size = static_cast<float>(data::cap_height) * scale_;
    for (const Placed &p : placed_) {
        if (p.glyph >= 0) {
            const LetterGlyph &g = data::glyphs[static_cast<std::size_t>(p.glyph)];
            out = std::max(out, coverage_at(g, (x - p.x0) / scale_, (y - p.y0) / scale_));
            continue;
        }
        const float across = (x - (p.x0 + (arrow_advance * size / 2))) / size;
        const float along = -(y - (p.y0 + (size / 2))) / size;
        if (on_arrow(p.arrow, across, along))
            out = 1.0f;
    }
    return out;
}

float LetterText::width_for(std::string_view text, float cap_height) {
    float rows = 0.0f;
    for (const char c : text)
        rows += advance_of(c);
    return rows * cap_height / static_cast<float>(data::cap_height);
}

} // namespace verdite::ui
