#ifndef VERDITE_UI_KEYCAPS_H
#define VERDITE_UI_KEYCAPS_H
// The keyboard's keys and the mouse's buttons as pictures in the interface's
// documents (verdite/ui.h), as PC games of the late 2000s drew their prompts:
// a black key seen a little from the front and above, lit as plastic, its
// label printed light on it in Barlow Semi Condensed; a mouse button as a
// black mouse with that button lit. Keys are as wide as on a US keyboard
// (Tab 1.5 letter keys, Return 2.25), but Space 3. Taken from holyland.
//
// The RML these give names an image the Screen draws itself the first time a
// document shows it; a style sheet sizes it by its height (keycap img).
#include <string>
#include <string_view>

namespace verdite::ui {

enum class MouseButton : unsigned char { None, Left, Middle, Right, Back, Forward };

// A key, by SDL's name for it ("Return", "Left Shift", "Q", "Up", "Keypad 5"),
// as <keycap><img src="keycap/..."/></keycap>. A key whose label has a
// character the keys' letters lack ("Ö") is its name in <key> instead, for the
// style sheet to box.
[[nodiscard]] std::string keycap_rml(std::string_view key_name);

// A mouse button, as the mouse with it lit; None: the mouse alone ("look").
[[nodiscard]] std::string mouse_keycap_rml(MouseButton button);

// What a key's top says: capitals, five letters at most ("Escape" ESC,
// "Left Shift" SHIFT, "Up" an arrow).
[[nodiscard]] std::string keycap_label(std::string_view key_name);

// How wide a key is, in letter keys.
[[nodiscard]] float keycap_width_u(std::string_view key_name);

} // namespace verdite::ui

#endif // VERDITE_UI_KEYCAPS_H
