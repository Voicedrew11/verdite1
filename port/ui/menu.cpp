// The F1 menu (menu.h): KF1's option table on libverdite's option menu.
#include "menu.h"

#include "game_window_art.h"

#include "internal.hpp"
#include "menu_hint.h"
#include "menu_input.h"
#include "menu_page.h"
#include "shell.h"

#include <kf/platform/user_folder.h>

#include <verdite/menu_model.h>
#include <verdite/option_menu.h>
#include <verdite/rml_text.h>
#include <verdite/ui.h>
#include <verdite/ui_keycaps.h>

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace kf::ext {
namespace {
constexpr const char *document_path = "menu.rml";

struct MouseKeycap {
    u32 code;
    verdite::ui::MouseButton button;
};
constexpr std::array<MouseKeycap, 5> mouse_keycaps{{
    {SDL_BUTTON_LEFT, verdite::ui::MouseButton::Left},
    {SDL_BUTTON_MIDDLE, verdite::ui::MouseButton::Middle},
    {SDL_BUTTON_RIGHT, verdite::ui::MouseButton::Right},
    {SDL_BUTTON_X1, verdite::ui::MouseButton::Back},
    {SDL_BUTTON_X2, verdite::ui::MouseButton::Forward},
}};

// A key or mouse button as its picture; a pad's button as its name.
std::string control_rml(Control control) {
    if (control.device == InputDevice::keyboard)
        return verdite::ui::keycap_rml(control_label(control));
    if (control.device == InputDevice::mouse)
        for (const MouseKeycap &each : mouse_keycaps)
            if (each.code == control.code)
                return verdite::ui::mouse_keycap_rml(each.button);
    return verdite::rml_escaped(control_label(control));
}

// KF1's control bindings behind the Bindings page's rows (binding_rows.cpp).
class KfBindingSlots final : public verdite::BindingSlots {
public:
    int slot_count(std::string_view row_id) const override {
        const std::optional<BindingRow> row = binding_row(row_id);
        if (!row)
            return 0;
        const std::size_t count = controls(*row).count;
        return static_cast<int>(count < controls_per_action ? count + 1 : count);
    }
    std::string slot_rml(std::string_view row_id, int slot) const override {
        const std::optional<BindingRow> row = binding_row(row_id);
        if (!row)
            return {};
        const ActionControls held = controls(*row);
        if (slot >= 0 && static_cast<std::size_t>(slot) < held.count)
            return control_rml(held.list[static_cast<std::size_t>(slot)]);
        if (binding_capture_waiting(*row))
            return "<wait>" + std::to_string(binding_capture_seconds_left()) + " s</wait>";
        return "<add>+</add>";
    }
    std::string fixed_rml(std::string_view row_id) const override {
        const std::optional<BindingRow> row = binding_row(row_id);
        if (!row)
            return {};
        std::string out;
        for (const InputBinding &binding : fixed_bindings()) {
            const bool android_back = binding.control == Control{InputDevice::keyboard, SDLK_AC_BACK};
            if (binding.action != row->action || binding_group(binding.control) != row->group || android_back)
                continue;
            out += "<chip>" + control_rml(binding.control) + "</chip>";
        }
        return out;
    }
    void listen(std::string_view row_id, int) override {
        if (const std::optional<BindingRow> row = binding_row(row_id))
            if (controls(*row).count < controls_per_action)
                binding_capture_start(*row);
    }
    void clear(std::string_view row_id, int slot) override {
        const std::optional<BindingRow> row = binding_row(row_id);
        if (!row)
            return;
        const ActionControls held = controls(*row);
        if (slot >= 0 && static_cast<std::size_t>(slot) < held.count)
            binding_remove(*row, held.list[static_cast<std::size_t>(slot)]);
    }
    bool listening(std::string_view row_id, int slot) const override {
        const std::optional<BindingRow> row = binding_row(row_id);
        return row && binding_capture_waiting(*row) &&
               static_cast<std::size_t>(slot) == controls(*row).count;
    }

private:
    static ActionControls controls(BindingRow row) {
        return bindings_in_play(row.group)[static_cast<std::size_t>(row.action)];
    }
};

verdite::ui::Document *document() {
    verdite::ui::Screen *screen = interface_screen();
    return screen ? screen->load(document_path) : nullptr;
}

// The menu's tabs: the option table's pages in its order, then KF1's own pages (menu_page.h). A KF1
// page with an option page's title takes that page's tab and carries its rows beneath its own (Online).
class MenuTabs final : public verdite::MenuRows {
public:
    explicit MenuTabs(verdite::OptionMenu &options) : options_(options) {
        pages_.push_back(make_online_page());
        pages_.push_back(make_console_page());
        pages_.push_back(make_about_page());
        arrange();
    }

    // Reads the option table again; its pages come and go with other settings.
    void refresh() {
        options_.refresh();
        arrange();
    }

    // The KF1 page a tab shows, or null for an option page's.
    MenuPage *page(int tab) const {
        const MenuTab *shown = at(tab);
        return shown ? shown->page : nullptr;
    }
    std::string title(int tab) const {
        const MenuTab *shown = at(tab);
        if (!shown)
            return {};
        return shown->page ? shown->page->title() : options_.tab_title(shown->option_tab);
    }
    // A tab by its title, or -1.
    int tab_of(std::string_view wanted) const {
        for (int each = 0; each < tab_count(); ++each)
            if (title(each) == wanted)
                return each;
        return -1;
    }

    std::string tabs_rml(const verdite::MenuModel &model) const {
        std::string out;
        for (int each = 0; each < tab_count(); ++each) {
            out += "<tab data-action=\"tab\" data-value=\"" + std::to_string(each) + "\"";
            out += each == model.tab() ? " class=\"chosen\">" : ">";
            out += verdite::rml_escaped(title(each)) + "</tab>";
        }
        return out;
    }
    std::string rows_rml(const verdite::MenuModel &model) const {
        const MenuTab *shown = at(model.tab());
        if (!shown)
            return {};
        std::string out = shown->page ? shown->page->rows_rml(model) : std::string();
        if (shown->option_tab >= 0)
            out += options_.rows_rml(model, shown->option_tab, own_rows(*shown));
        return out;
    }
    // The focused option row's help; empty on a KF1 page's own rows.
    std::string help_rml(const verdite::MenuModel &model) const {
        const MenuTab *shown = at(model.tab());
        if (!shown || shown->option_tab < 0)
            return {};
        return options_.help_rml(model, shown->option_tab, own_rows(*shown));
    }

    int tab_count() const override { return static_cast<int>(tabs_.size()); }
    int row_count(int tab) const override {
        const MenuTab *shown = at(tab);
        if (!shown)
            return 0;
        return own_rows(*shown) + (shown->option_tab >= 0 ? options_.row_count(shown->option_tab) : 0);
    }
    verdite::MenuRowShape shape(int tab, int row) const override {
        const MenuTab *shown = at(tab);
        if (!shown)
            return {};
        if (row < own_rows(*shown))
            return shown->page->shape(row);
        return options_.shape(shown->option_tab, row - own_rows(*shown));
    }
    void choose(int tab, int row, int choice) override {
        const MenuTab *shown = at(tab);
        if (!shown)
            return;
        if (row < own_rows(*shown))
            shown->page->choose(row, choice);
        else
            options_.choose(shown->option_tab, row - own_rows(*shown), choice);
    }
    void step(int tab, int row, int delta) override {
        if (const MenuTab *shown = at(tab); shown && row >= own_rows(*shown))
            options_.step(shown->option_tab, row - own_rows(*shown), delta);
    }
    void activate(int tab, int row) override {
        const MenuTab *shown = at(tab);
        if (!shown)
            return;
        if (row >= own_rows(*shown)) {
            options_.activate(shown->option_tab, row - own_rows(*shown));
            return;
        }
        if (verdite::ui::Document *doc = document())
            shown->page->activate(row, *doc);
    }
    void listen(int tab, int row, int slot) override {
        if (const MenuTab *shown = at(tab); shown && row >= own_rows(*shown))
            options_.listen(shown->option_tab, row - own_rows(*shown), slot);
    }
    void clear(int tab, int row, int slot) override {
        if (const MenuTab *shown = at(tab); shown && row >= own_rows(*shown))
            options_.clear(shown->option_tab, row - own_rows(*shown), slot);
    }
    bool choice_enabled(int tab, int row, int choice) const override {
        const MenuTab *shown = at(tab);
        if (!shown || row < own_rows(*shown))
            return true;
        return options_.choice_enabled(shown->option_tab, row - own_rows(*shown), choice);
    }

private:
    struct MenuTab {
        int option_tab = -1;        // the option page it shows, or -1
        MenuPage *page = nullptr;   // KF1's page above it, or null
    };

    const MenuTab *at(int tab) const {
        return tab >= 0 && tab < tab_count() ? &tabs_[static_cast<std::size_t>(tab)] : nullptr;
    }
    // The KF1 page's rows, which come before the option page's.
    static int own_rows(const MenuTab &tab) { return tab.page ? tab.page->row_count() : 0; }

    MenuPage *page_titled(std::string_view wanted) const {
        for (const std::unique_ptr<MenuPage> &each : pages_)
            if (each->title() == wanted)
                return each.get();
        return nullptr;
    }
    bool placed(const MenuPage *candidate) const {
        for (const MenuTab &each : tabs_)
            if (each.page == candidate)
                return true;
        return false;
    }
    void arrange() {
        tabs_.clear();
        for (int each = 0; each < options_.tab_count(); ++each)
            tabs_.push_back({each, page_titled(options_.tab_title(each))});
        for (const std::unique_ptr<MenuPage> &each : pages_)
            if (!placed(each.get()))
                tabs_.push_back({-1, each.get()});
    }

    verdite::OptionMenu &options_;
    std::vector<std::unique_ptr<MenuPage>> pages_;
    std::vector<MenuTab> tabs_;
};

struct Menu {
    KfBindingSlots bindings;
    verdite::OptionMenu options{kf::ext::options(), platform_features(), &bindings};
    MenuTabs tabs{options};
    verdite::MenuModel model{tabs};
    bool open = false;
    MenuInputs inputs;
    int shown_row = -1;      // the focused row last scrolled into view
    int part_tab = -1;       // the tab whose part #part holds
    bool l3 = false, r3 = false;   // held, for menu_pad_chord
};
std::unique_ptr<Menu> menu;

Menu &the_menu() {
    if (!menu)
        menu = std::make_unique<Menu>();
    return *menu;
}

void press(verdite::MenuInput input) {
    Menu &m = the_menu();
    if (m.model.press(input) == verdite::MenuResult::Close)
        menu_set_open(false);
    static_cast<void>(m.model.take_cue());   // (KF1 has no menu sounds of its own to play)
}

std::string prompts_rml() {
    using verdite::ui::keycap_rml;
    const auto prompt = [](const std::string &keys, const char *what) {
        return "<prompt>" + keys + " " + what + "</prompt>";
    };
    return prompt(keycap_rml("Up") + keycap_rml("Down"), "choose") +
           prompt(keycap_rml("Left") + keycap_rml("Right"), "change") + prompt(keycap_rml("Return"), "confirm") +
           prompt(keycap_rml("Delete"), "clear") + prompt(keycap_rml("Q") + keycap_rml("E"), "page") +
           prompt(keycap_rml("Escape"), "back");
}

void write_document(verdite::ui::Document &page) {
    Menu &m = the_menu();
    MenuPage *shown = m.tabs.page(m.model.tab());
    if (m.part_tab != m.model.tab()) {   // a page's part is written once, so its fields keep their typing
        m.part_tab = m.model.tab();
        page.set_rml("part", shown ? shown->part_rml() : std::string());
    }
    if (shown)
        shown->update(page);
    page.set_text("heading", m.tabs.title(m.model.tab()));
    page.set_rml("tabs", m.tabs.tabs_rml(m.model));
    page.set_rml("rows", m.tabs.rows_rml(m.model));
    const std::string help = m.tabs.help_rml(m.model);
    page.set_rml("help", help);
    page.set_classes("help", shown && help.empty() ? "hidden" : "");   // a KF1 page's own rows have none
    page.set_rml("prompts", prompts_rml());
    page.set_text("version", std::string(product_name) + " " + KF_VERSION);
    page.set_rml("update", update_notice_badge_rml());
    const bool touch = (platform_features() & static_cast<verdite::PlatformFeatures>(
                                                  verdite::PlatformFeature::Touch)) != 0 &&
                       (platform_features() & static_cast<verdite::PlatformFeatures>(
                                                  verdite::PlatformFeature::Mouse)) == 0;
    std::string body = touch ? "touch" : "";
    if (game_window_art().available())
        body += body.empty() ? "game-art" : " game-art";
    page.set_body_classes(body);
}
} // namespace

bool menu_open() {
    return menu && menu->open;
}

void menu_set_open(bool open) {
    Menu &m = the_menu();
    if (m.open == open)
        return;
    verdite::ui::Document *page = document();
    if (open && !page)
        return;   // no interface: nothing to open
    m.open = open;
    m.inputs.reset();
    if (open) {
        menu_hint_found();
        SDL_SetWindowRelativeMouseMode(window(), false);
        m.tabs.refresh();
        m.model.open_at(m.model.tab());
        write_document(*page);
        page->show();
        return;
    }
    binding_capture_cancel();
    if (page)
        page->hide();
}

void menu_open_page(std::string_view title) {
    menu_set_open(true);
    Menu &m = the_menu();
    const int tab = m.tabs.tab_of(title);
    m.model.open_at(tab >= 0 ? tab : 0);
}

bool menu_event(const SDL_Event &event) {
    if (!menu_open())
        return false;
    const bool pad = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ||
                     event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION;
    if (!pad && event.type != SDL_EVENT_KEY_DOWN && event.type != SDL_EVENT_KEY_UP)
        return false;
    if (pad && binding_capture_busy())
        return true;
    if (const std::optional<verdite::MenuInput> input = the_menu().inputs.take(event))
        press(*input);
    return true;
}

bool menu_pad_chord(const SDL_Event &event) {
    if (event.type != SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.type != SDL_EVENT_GAMEPAD_BUTTON_UP)
        return false;
    Menu &m = the_menu();
    if (event.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_STICK)
        m.l3 = event.gbutton.down;
    else if (event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK)
        m.r3 = event.gbutton.down;
    else
        return false;
    if (!event.gbutton.down || !m.l3 || !m.r3)
        return false;
    menu_set_open(!m.open);
    return true;
}

void menu_action(const verdite::ui::Action &action) {
    if (!menu_open() || action.document != document_path)
        return;
    Menu &m = the_menu();
    bool known = false;
    if (action.kind == verdite::ui::ActionKind::Hover)
        known = verdite::menu_hover(m.model, action.name, action.value);
    else if (action.kind == verdite::ui::ActionKind::Press)
        known = verdite::menu_press(m.model, action.name, action.value);
    MenuPage *shown = m.tabs.page(m.model.tab());
    verdite::ui::Document *page = document();
    if (!known && shown && page)
        shown->action(action, *page);
    static_cast<void>(m.model.take_cue());
}

void menu_frame() {
    binding_capture_frame();
    if (!menu_open())
        return;
    verdite::ui::Document *page = document();
    if (!page)
        return;
    Menu &m = the_menu();
    if (const std::optional<verdite::MenuInput> input = m.inputs.repeat())
        press(*input);
    m.tabs.refresh();
    m.model.rows_changed();
    write_document(*page);
    if (m.model.row() != m.shown_row) {
        m.shown_row = m.model.row();
        page->scroll_into_view("row-" + std::to_string(m.shown_row));
    }
}
} // namespace kf::ext
