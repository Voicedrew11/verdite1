// The keys and the mouse in the interface's documents (verdite/ui_keycaps.h):
// their names, the RML naming their images, and those images read back
// (keycap_pictures.h). A key's name travels in its image's source as hex, so
// any name is a safe attribute.
#include <verdite/ui_keycaps.h>

#include "keycap_letters.h"
#include "keycap_pictures.h"

#include <verdite/rml_text.h>

#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace verdite::ui {
namespace {
constexpr std::string_view key_prefix = "keycap/key-", mouse_prefix = "keycap/mouse-";
constexpr std::uint32_t picture_scale = 3;   // (69 texels tall: sharp at the 28 to 32 dp a style sheet shows)

constexpr std::array<std::pair<std::string_view, std::string_view>, 25> labels = {{
    {"Escape", "ESC"},        {"Space", "SPACE"},      {"Tab", "TAB"},         {"Return", "ENTER"},
    {"Keypad Enter", "ENTER"}, {"Backspace", "BKSP"},  {"Left Shift", "SHIFT"}, {"Right Shift", "SHIFT"},
    {"Left Ctrl", "CTRL"},    {"Right Ctrl", "CTRL"},  {"Left Alt", "ALT"},    {"Right Alt", "ALT"},
    {"Left GUI", "SUPER"},    {"Right GUI", "SUPER"},  {"CapsLock", "CAPS"},   {"Delete", "DEL"},
    {"Insert", "INS"},        {"Home", "HOME"},        {"End", "END"},         {"PageUp", "PGUP"},
    {"PageDown", "PGDN"},     {"Up", "\x18"},          {"Down", "\x19"},       {"Right", "\x1a"},
    {"Left", "\x1b"},
}};

// A US keyboard's widths, but Space 3 units, not 6.25, so a line of prompts still fits.
constexpr std::array<std::pair<std::string_view, float>, 14> widths = {{
    {"Tab", 1.5f},         {"CapsLock", 1.75f},    {"Backspace", 2.0f},  {"Return", 2.25f},
    {"Left Shift", 2.25f}, {"Right Shift", 2.75f}, {"Left Ctrl", 1.25f}, {"Right Ctrl", 1.25f},
    {"Left Alt", 1.25f},   {"Right Alt", 1.25f},   {"Left GUI", 1.25f},  {"Right GUI", 1.25f},
    {"Space", 3.0f},       {"Keypad 0", 2.0f},
}};

constexpr std::array<MouseButton, 6> mouse_buttons = {MouseButton::None,  MouseButton::Left, MouseButton::Middle,
                                                      MouseButton::Right, MouseButton::Back, MouseButton::Forward};

int hex_digit(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

std::optional<std::string> from_hex(std::string_view hex) {
    if (hex.empty() || hex.size() % 2 != 0)
        return std::nullopt;
    std::string out;
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        const int high = hex_digit(hex[i]), low = hex_digit(hex[i + 1]);
        if (high < 0 || low < 0)
            return std::nullopt;
        out += static_cast<char>((high * 16) + low);
    }
    return out;
}

std::string image_rml(std::string_view source) {
    return "<keycap><img src=\"" + std::string(source) + "\"/></keycap>";
}

std::optional<TextureUpload> key_image(std::string_view hex) {
    const std::optional<std::string> name = from_hex(hex);
    if (!name)
        return std::nullopt;
    return draw_key(*name, picture_scale);
}

std::optional<TextureUpload> mouse_image(std::string_view digit) {
    if (digit.size() != 1 || digit[0] < '0' || static_cast<std::size_t>(digit[0] - '0') >= mouse_buttons.size())
        return std::nullopt;
    return draw_mouse(mouse_buttons[static_cast<std::size_t>(digit[0] - '0')], picture_scale);
}
} // namespace

std::string keycap_label(std::string_view key_name) {
    for (const auto &[name, label] : labels)
        if (name == key_name)
            return std::string(label);
    constexpr std::string_view keypad = "Keypad ";   // (the keypad's keys by their own: "Keypad 5" 5)
    if (key_name.starts_with(keypad))
        key_name.remove_prefix(keypad.size());
    std::string out;
    for (const char c : key_name.substr(0, 5))
        out += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

float keycap_width_u(std::string_view key_name) {
    for (const auto &[name, width] : widths)
        if (name == key_name)
            return width;
    return 1.0f;
}

std::string keycap_rml(std::string_view key_name) {
    const std::string label = keycap_label(key_name);
    if (label.empty() || !letters_drawable(label))
        return "<key>" + rml_escaped(key_name) + "</key>";
    static constexpr std::string_view digits = "0123456789abcdef";
    std::string source(key_prefix);
    for (const char c : key_name) {
        const auto byte = static_cast<unsigned char>(c);
        source += digits[byte >> 4U];
        source += digits[byte & 15U];
    }
    return image_rml(source);
}

std::string mouse_keycap_rml(MouseButton button) {
    return image_rml(std::string(mouse_prefix) + static_cast<char>('0' + static_cast<int>(button)));
}

std::optional<TextureUpload> keycap_image(std::string_view source) {
    if (source.starts_with(key_prefix))
        return key_image(source.substr(key_prefix.size()));
    if (source.starts_with(mouse_prefix))
        return mouse_image(source.substr(mouse_prefix.size()));
    return std::nullopt;
}

} // namespace verdite::ui
