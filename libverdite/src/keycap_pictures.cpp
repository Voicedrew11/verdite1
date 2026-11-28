// The keys and the mouse as pictures (keycap_pictures.h): each a height above
// the board at each point and a light legend on it, lit, sampled four by four
// in each texel. Taken from holyland's key_pictures.cpp.
#include "keycap_pictures.h"

#include "keycap_letters.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>

namespace verdite::ui {
namespace {
using Vec3 = std::array<double, 3>;

// What a key or the mouse is drawn as, in texels from its picture's corner.
class Shape {
public:
    virtual ~Shape() = default;
    // How far outside its outline a point is (negative: inside).
    [[nodiscard]] virtual float outside(float x, float y) const = 0;
    // How high it stands at a point inside it, in texels.
    [[nodiscard]] virtual float height(float x, float y) const = 0;
    // How much of the legend's colour a point inside it has, 0 to 1.
    [[nodiscard]] virtual float legend(float x, float y) const = 0;
    [[nodiscard]] virtual float tallest() const = 0;
};

constexpr int draw_samples = 4;   // (across a texel, each way)

struct RoundedBox {
    float x0, y0, x1, y1, radius;

    [[nodiscard]] float distance(float x, float y) const {
        const float dx = x - std::clamp(x, x0 + radius, x1 - radius);
        const float dy = y - std::clamp(y, y0 + radius, y1 - radius);
        return std::sqrt((dx * dx) + (dy * dy)) - radius;
    }
};

// A letter key is a unit square with a gap round it; each unit more adds a unit, as a keyboard spaces them.
constexpr float key_gap = 3.0f;
constexpr float key_height = keycap_unit - key_gap;
// How much of its sides shows (seen a little from the front) and how tall it stands.
constexpr float key_side = 1.9f, key_back = 0.8f, key_front = 3.6f, key_tall = 2.6f;
constexpr float key_corner = 1.7f, key_top_corner = 1.5f;
constexpr float key_dish = 0.22f;   // (how deep its top is scooped, side to side)
constexpr float shadow_dy = 0.7f, shadow_soft = 1.4f, shadow_alpha = 0.6f;
constexpr float key_label_margin = 1.6f, key_label_height = 7.0f;

// The plastic and the light, linear. Lit from above, behind and to the left, as a room is.
struct Material {
    double plastic, legend;   // (how much of the light each gives back)
    double ambient;
    double gloss, sheen;      // (a sharp highlight's strength and a broad one's)
    double gloss_power, sheen_power;
};
constexpr Material material = {0.012, 0.62, 0.45, 0.22, 0.012, 70.0, 6.0};
constexpr Vec3 light_from = {-0.38, -0.62, 0.69};   // (x right, y down the picture, z toward the eye)
constexpr Vec3 eye_at = {0.0, 0.42, 0.91};
constexpr Vec3 tint = {1.0, 1.0, 1.04};             // (the plastic's: a little cool)

Vec3 normalised(Vec3 v) {
    const double length = std::sqrt((v[0] * v[0]) + (v[1] * v[1]) + (v[2] * v[2]));
    return {v[0] / length, v[1] / length, v[2] / length};
}

double dot(const Vec3 &a, const Vec3 &b) {
    return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]);
}

double srgb(double linear) {
    linear = std::clamp(linear, 0.0, 1.0);
    return linear <= 0.0031308 ? 12.92 * linear : (1.055 * std::pow(linear, 1 / 2.4)) - 0.055;
}

std::uint8_t byte(double share) {
    return static_cast<std::uint8_t>(std::clamp(std::lround(255 * share), 0L, 255L));
}

// A shape's colour at a point inside it, linear.
Vec3 lit(const Shape &shape, float x, float y) {
    constexpr float e = 0.12f;
    const Vec3 normal = normalised({-(shape.height(x + e, y) - shape.height(x - e, y)) / (2 * e),
                                    -(shape.height(x, y + e) - shape.height(x, y - e)) / (2 * e), 1.0});
    const Vec3 light = normalised(light_from), eye = normalised(eye_at);
    const Vec3 half = normalised({light[0] + eye[0], light[1] + eye[1], light[2] + eye[2]});
    const double ink = shape.legend(x, y);
    const double albedo = material.plastic + ((material.legend - material.plastic) * ink);
    const double facing = std::max(dot(normal, light), 0.0), towards_half = std::max(dot(normal, half), 0.0);
    // (darker where it meets the board)
    const double occlusion =
        0.45 + (0.55 * std::clamp(static_cast<double>(shape.height(x, y)) / (0.6 * shape.tallest()), 0.0, 1.0));
    const double diffuse = albedo * ((material.ambient * (0.6 + (0.4 * normal[2]))) + facing) * occlusion;
    const double shine = ((material.gloss * (1 - (ink * 0.7)) * std::pow(towards_half, material.gloss_power)) +
                          (material.sheen * std::pow(towards_half, material.sheen_power))) *
                         occlusion;
    return {(diffuse * tint[0]) + shine, (diffuse * tint[1]) + shine, (diffuse * tint[2]) + shine};
}

// A key: its body where it meets the board, its top face and its label.
class Key final : public Shape {
public:
    Key(std::string_view label, float width_u)
        : body_{key_gap / 2, key_gap / 2, (key_gap / 2) + (keycap_unit * width_u) - key_gap, (key_gap / 2) + key_height,
                key_corner},
          top_{body_.x0 + key_side, body_.y0 + key_back, body_.x1 - key_side, body_.y1 - key_front, key_top_corner},
          label_(fitted_label(label, top_)) {}

    [[nodiscard]] float outside(float x, float y) const override { return body_.distance(x, y); }
    [[nodiscard]] float height(float x, float y) const override {
        const float outside_top = top_.distance(x, y);
        if (outside_top <= 0) {
            const float across = ((2 * x) - top_.x0 - top_.x1) / (top_.x1 - top_.x0);
            return key_tall - (key_dish * (1 - (across * across)));
        }
        const float inside_body = std::max(-body_.distance(x, y), 0.0f);
        const float s = inside_body / (inside_body + outside_top);   // (0 at the board, 1 at the top's edge)
        return key_tall * static_cast<float>(1 - std::pow(1 - s, 2.4));
    }
    [[nodiscard]] float legend(float x, float y) const override {
        return top_.distance(x, y) <= 0 ? label_.ink(x, y) : 0.0f;
    }
    [[nodiscard]] float tallest() const override { return key_tall; }

private:
    static LetterText fitted_label(std::string_view label, const RoundedBox &top) {
        float height = key_label_height;
        const float room = top.x1 - top.x0 - (2 * key_label_margin);
        if (const float unit_width = LetterText::width_for(label, 1); unit_width > 0)
            height = std::min(height, room / unit_width);
        return {label, (top.x0 + top.x1) / 2, (top.y0 + top.y1) / 2, height};
    }

    RoundedBox body_, top_;
    LetterText label_;
};

// A mouse seen from above, its front up: two buttons split by a groove, the
// wheel between them, two side buttons on its left; the button asked lit.
constexpr float mouse_x = keycap_unit / 2, mouse_y = (keycap_unit / 2) - 0.3f;
constexpr float mouse_half_width = 5.9f, mouse_half_length = 9.4f;
constexpr float mouse_tall = 2.8f;
constexpr float mouse_squareness = 2.7f;   // (its outline's power: 2 an ellipse, higher squarer)
constexpr float mouse_split = mouse_y - (0.2f * mouse_half_length);   // (where the buttons end)
constexpr float groove_width = 0.35f, groove_depth = 0.45f;

class Mouse final : public Shape {
public:
    explicit Mouse(MouseButton lit) : lit_(lit) {}

    [[nodiscard]] float outside(float x, float y) const override { return (reach(x, y) - 1.0f) * mouse_half_width; }
    [[nodiscard]] float height(float x, float y) const override {
        const float r = std::min(reach(x, y), 1.0f);
        // (a low dome, highest behind its middle where the palm lies)
        const float back = 0.85f + (0.15f * std::clamp(((y - mouse_y) / mouse_half_length) + 0.3f, 0.0f, 1.0f));
        float h = mouse_tall * back * std::pow(1.0f - std::pow(r, 4.0f), 0.45f);
        if (y < mouse_split)
            h -= groove(x - mouse_x);
        if (std::abs(x - mouse_x) < mouse_half_width)
            h -= groove(y - mouse_split);
        if (on_wheel(x, y))
            h += 0.25f;
        return std::max(h, 0.0f);
    }
    [[nodiscard]] float legend(float x, float y) const override { return lit_at(x, y) ? 1.0f : 0.0f; }
    [[nodiscard]] float tallest() const override { return mouse_tall; }

private:
    [[nodiscard]] bool lit_at(float x, float y) const {
        const float side = mouse_half_width * width_at(y) * 0.74f;
        const bool front = y < mouse_split - groove_width && !on_wheel(x, y);
        switch (lit_) {
        case MouseButton::Left: return front && x < mouse_x - groove_width;
        case MouseButton::Right: return front && x > mouse_x + groove_width;
        case MouseButton::Middle: return on_wheel(x, y);
        case MouseButton::Back: return x < mouse_x - side && y > mouse_y + 0.4f && y < mouse_y + 3.4f;
        case MouseButton::Forward: return x < mouse_x - side && y > mouse_y - 3.0f && y < mouse_y - 0.2f;
        case MouseButton::None: return false;
        }
        return false;
    }
    // (a little narrower at its front than its back)
    static float width_at(float y) {
        return 1.0f + (0.1f * std::clamp((y - mouse_y) / mouse_half_length, -1.0f, 1.0f));
    }
    // How far out a point is, its outline 1.
    static float reach(float x, float y) {
        const float dx = std::abs(x - mouse_x) / (mouse_half_width * width_at(y));
        const float dy = std::abs(y - mouse_y) / mouse_half_length;
        return std::pow(std::pow(dx, mouse_squareness) + std::pow(dy, mouse_squareness), 1.0f / mouse_squareness);
    }
    static float groove(float d) { return groove_depth * std::exp(-(d * d) / (groove_width * groove_width)); }
    static bool on_wheel(float x, float y) {
        return std::abs(x - mouse_x) < 1.0f && y > mouse_y - (0.66f * mouse_half_length) &&
               y < mouse_y - (0.3f * mouse_half_length);
    }

    MouseButton lit_;
};

struct Texel {
    Vec3 linear{};   // (the shape's colour; black where only its shadow is)
    double share = 0;   // (how much of the texel the shape and its shadow cover)
};

// One texel of the picture, (x, y) to (x + size, y + size) in a scale-1 picture's texels.
Texel texel_at(const Shape &shape, float x, float y, float size) {
    Texel out;
    double cover = 0, shadow = 0;
    for (int sy = 0; sy < draw_samples; ++sy) {
        for (int sx = 0; sx < draw_samples; ++sx) {
            const float px = x + (size * (static_cast<float>(sx) + 0.5f) / draw_samples);
            const float py = y + (size * (static_cast<float>(sy) + 0.5f) / draw_samples);
            if (shape.outside(px, py) <= 0) {
                const Vec3 c = lit(shape, px, py);
                for (std::size_t i = 0; i < 3; ++i)
                    out.linear[i] += c[i];
                cover += 1;
                continue;
            }
            const float fade = std::clamp(1.0f - (shape.outside(px, py - shadow_dy) / shadow_soft), 0.0f, 1.0f);
            shadow += shadow_alpha * fade * fade;
        }
    }
    constexpr double samples = draw_samples * draw_samples;
    out.share = (cover + shadow) / samples;
    for (double &c : out.linear)
        c = cover + shadow > 0 ? c / (cover + shadow) : 0;
    return out;
}

TextureUpload drawn(const Shape &shape, float width_u, std::uint32_t scale) {
    TextureUpload out;
    out.width_px = static_cast<std::int32_t>(std::ceil(width_u * keycap_unit) * static_cast<float>(scale));
    out.height_px = static_cast<std::int32_t>(keycap_unit * static_cast<float>(scale));
    out.rgba.resize(static_cast<std::size_t>(out.width_px) * static_cast<std::size_t>(out.height_px) * 4);
    const float step = 1.0f / static_cast<float>(scale);
    std::size_t at = 0;
    for (std::int32_t y = 0; y < out.height_px; ++y) {
        for (std::int32_t x = 0; x < out.width_px; ++x) {
            const Texel texel = texel_at(shape, static_cast<float>(x) * step, static_cast<float>(y) * step, step);
            for (const double c : texel.linear)
                out.rgba[at++] = byte(srgb(c) * texel.share);   // (premultiplied)
            out.rgba[at++] = byte(texel.share);
        }
    }
    return out;
}
} // namespace

TextureUpload draw_key(std::string_view key_name, std::uint32_t scale) {
    const float width_u = keycap_width_u(key_name);
    return drawn(Key(keycap_label(key_name), width_u), width_u, scale);
}

TextureUpload draw_mouse(MouseButton button, std::uint32_t scale) {
    return drawn(Mouse(button), 1.0f, scale);
}

} // namespace verdite::ui
