// The hint of the keys that open the F1 menu (menu_hint.h)
#include "menu_hint.h"

#include "internal.hpp"
#include "menu.h"
#include "shell.h"

#include <verdite/ui.h>
#include <verdite/ui_keycaps.h>

#include <cstdint>
#include <cstdlib>

namespace kf::ext {
namespace {
constexpr const char *document_path = "hint.rml";
constexpr std::uint64_t start_delay_ms = 2000;   // after the game is first uncovered
constexpr std::uint64_t first_ms = 8000;         // the hint at the start
constexpr std::uint64_t again_ms = 5000;         // the hint when a controller is connected
constexpr std::uint64_t fade_out_ms = 1000;      // (hint.rml's transition, then the document hides)

struct Hint {
    bool found = false;                // the menu was opened this run
    bool started = false;              // the first hint has been timed
    bool pad = false;                  // names L3 + R3, not F1
    std::uint64_t first_at_ms = 0;     // the first hint shows from then; 0: not yet timed
    std::uint64_t until_ms = 0;        // shown until then; 0: not showing
    std::uint64_t hide_at_ms = 0;      // the document hides then, faded out
};
Hint hint;

bool scripted() {
    static const bool script = std::getenv("KF_TEST_INPUT") != nullptr;
    return script;
}

bool covered() { return menu_open() || setup_open() || update_notice_open(); }

verdite::ui::Document *document() {
    verdite::ui::Screen *screen = interface_screen();
    return screen ? screen->load(document_path) : nullptr;
}

void show_for(std::uint64_t ms) {
    if (hint.found || scripted())
        return;
    hint.until_ms = SDL_GetTicks() + ms;
    hint.hide_at_ms = 0;
}

void write(verdite::ui::Document &page) {
    page.set_rml("hint", hint.pad ? "<key>L3</key><plus>+</plus><key>R3</key><what>Settings</what>"
                                  : verdite::ui::keycap_rml("F1") + "<what>Settings</what>");
}

// The first hint, once the game has been uncovered for a moment.
void time_first(std::uint64_t now) {
    if (hint.started || covered())
        return;
    if (hint.first_at_ms == 0) {
        hint.first_at_ms = now + start_delay_ms;
        return;
    }
    if (now < hint.first_at_ms)
        return;
    hint.started = true;
    hint.pad = SDL_HasGamepad();
    show_for(first_ms);
}
} // namespace

void menu_hint_event(const SDL_Event &event) {
    if (event.type == SDL_EVENT_GAMEPAD_ADDED && hint.started) {
        hint.pad = true;
        show_for(again_ms);
    }
    if (hint.until_ms == 0)
        return;
    if (event.type == SDL_EVENT_KEY_DOWN)
        hint.pad = false;
    else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
        hint.pad = true;
}

void menu_hint_found() {
    hint.found = true;
    hint.started = true;
}

void menu_hint_frame() {
    const std::uint64_t now = SDL_GetTicks();
    time_first(now);
    verdite::ui::Document *page = nullptr;
    const bool showing = hint.until_ms != 0 && now < hint.until_ms && !hint.found && !covered();
    if (showing) {
        page = document();
        if (!page)
            return;
        write(*page);
        page->set_classes("hint", "shown");
        page->show();
        return;
    }
    if (hint.until_ms == 0)
        return;
    page = document();
    if (!page)
        return;
    page->set_classes("hint", "");   // (fading out)
    if (hint.hide_at_ms == 0)
        hint.hide_at_ms = now + fade_out_ms;
    if (now < hint.hide_at_ms)
        return;
    page->hide();
    hint.until_ms = 0;
    hint.hide_at_ms = 0;
}
} // namespace kf::ext
