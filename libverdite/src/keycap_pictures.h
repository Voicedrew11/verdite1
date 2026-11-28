#ifndef VERDITE_KEYCAP_PICTURES_H
#define VERDITE_KEYCAP_PICTURES_H
// The keys and the mouse drawn (ui_keycaps.h), and the images the Screen
// draws them as: each a shape standing on the board, lit as black plastic
// from one light, its shadow under it.
#include <verdite/ui_frame.h>
#include <verdite/ui_keycaps.h>

#include <cstdint>
#include <optional>
#include <string_view>

namespace verdite::ui {

// A letter key's width and height, in a picture's texels at scale 1.
inline constexpr float keycap_unit = 23.0f;

// A key, keycap_width_u wide, keycap_unit * scale texels tall; premultiplied.
[[nodiscard]] TextureUpload draw_key(std::string_view key_name, std::uint32_t scale);
// The mouse, a letter key's size, with a button lit.
[[nodiscard]] TextureUpload draw_mouse(MouseButton button, std::uint32_t scale);

// The image an <img src> of keycap_rml or mouse_keycap_rml names; nothing
// when the source is not one (ui_keycaps.cpp).
[[nodiscard]] std::optional<TextureUpload> keycap_image(std::string_view source);

} // namespace verdite::ui

#endif // VERDITE_KEYCAP_PICTURES_H
