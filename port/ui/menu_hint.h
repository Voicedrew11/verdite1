#ifndef KF_UI_MENU_HINT_H
#define KF_UI_MENU_HINT_H
// The hint of the keys that open the F1 menu (port/ui/res/hint.rml), as
// holyland's: a quiet plate in the top right, fading in and out, naming F1
// or, for a controller, L3 + R3. Shown a little after the start once nothing
// covers the game, and again for a while when a controller is connected,
// until the player first opens the menu this run. Not under KF_TEST_INPUT,
// so scripted captures stay as they were. Game thread.
#include <SDL3/SDL.h>

namespace kf::ext {
// Every event the overlay sees: a controller connected shows the hint again,
// and while it shows it names the keys of the input last used.
void menu_hint_event(const SDL_Event &event);
// The menu was opened: no more hint this run.
void menu_hint_found();
// Each frame before the interface is drawn.
void menu_hint_frame();
} // namespace kf::ext

#endif // KF_UI_MENU_HINT_H
