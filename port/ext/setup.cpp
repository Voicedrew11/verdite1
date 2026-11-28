// KF1's first-run setup (verdite/setup.h): its pages and tiers over the option table, and which
// screen shows them: setup_screen.cpp's RmlUi page.
#include "internal.hpp"
#include "setup_screen.h"
#include "shell.h"
#include <verdite/setup.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kf::ext {
namespace {
using verdite::SetupChoice;
using verdite::SetupGroup;
using verdite::SetupOptionItem;
using verdite::SetupPage;
using verdite::SetupPageTiers;
using verdite::SetupPreset;
using verdite::SetupSpec;
using verdite::SetupValue;

// Raise to ask every player again.
constexpr int setup_version = 2;

SetupChoice choice(std::string label, std::string help, std::vector<std::string> tiers, std::vector<SetupValue> values) {
    return {std::move(label), std::move(help), std::move(tiers), std::move(values), false};
}

SetupChoice costly(SetupChoice made) {
    made.higher_gpu_cost = true;
    return made;
}

SetupOptionItem option(std::string id) { return {std::move(id), std::nullopt, verdite::SetupOptionLook::Stepper}; }

const SDL_DisplayMode *monitor_mode() {
    const SDL_DisplayID display = window() ? SDL_GetDisplayForWindow(window()) : 0;
    const SDL_DisplayMode *mode = display ? SDL_GetDesktopDisplayMode(display) : nullptr;
    return mode && mode->w > 0 && mode->h > 0 ? mode : nullptr;
}

// The aspect of the monitor the window is on, as the nearest choice. A phone has no window to fit:
// the picture takes the screen's shape.
std::string suggested_aspect() {
    const SDL_DisplayMode *mode = monitor_mode();
    if (std::string_view(default_aspect) == "window")
        return default_aspect;
    if (!mode)
        return "16:9";
    const double ratio = static_cast<double>(mode->w) / mode->h;
    constexpr std::array<std::pair<const char *, double>, 4> aspects = {
        {{"4:3", 4.0 / 3.0}, {"16:10", 1.6}, {"16:9", 16.0 / 9.0}, {"21:9", 64.0 / 27.0}}};
    const auto nearest = std::ranges::min_element(aspects, {}, [ratio](const auto &each) { return std::abs(each.second - ratio); });
    return nearest->first;
}

std::string monitor_line() {
    const SDL_DisplayMode *mode = monitor_mode();
    if (!mode)
        return "";
    std::string line = "Your display: " + std::to_string(mode->w) + " x " + std::to_string(mode->h);
    if (mode->refresh_rate > 0)
        line += " at " + std::to_string(static_cast<int>(std::lround(mode->refresh_rate))) + " Hz";
    return line + ".";
}

std::vector<SetupValue> preset_values(std::string aspect, double resolution, double frame_rate) {
    return {{"gameplay.classic_mode", false},
            {"display.aspect", std::move(aspect)},
            {"display.resolution", resolution},
            {"display.frame_rate", frame_rate}};
}

std::string aspect_name(const std::string &aspect) { return aspect == "window" ? "Full screen" : aspect; }

std::vector<SetupPreset> presets() {
    const std::string aspect = suggested_aspect();
    const std::string wide_summary = aspect_name(aspect) + " / Native resolution / Display refresh";
    return {
        {"original", "Original", "The game as it was on the PlayStation, with the left stick working as the D-pad.", "original",
         preset_values("4:3", 1, 20), "4:3 / 320x240 / One frame per update"},
        {"balanced", "Balanced",
         "The PlayStation's look and feel with steady polygons and textures, and twin-stick controls.",
         "balanced", preset_values(aspect, 0, 0), wide_summary},
        {"modern", "Modern",
         "Every enhancement: smoother motion, sharper textures, soft shadows, smooth edges and twin-stick controls.",
         "modern", preset_values(aspect, 0, 0), wide_summary},
        {"custom", "Custom", "Start from your current settings.", "", {{"gameplay.classic_mode", false}}, ""},
    };
}

SetupPage display_page() {
    const SetupGroup window{"window", "Window", "", {
        choice("Windowed", "", {}, {{"display.fullscreen", false}}),
        choice("Fullscreen", "Alt+Enter or F11 also switches it.", {}, {{"display.fullscreen", true}}),
    }};
    std::string text = "Window, resolution and frame rate.";
    if (const std::string line = monitor_line(); !line.empty())
        text += " " + line;
    return {"display", "Display", std::move(text),
            {window, option("display.resolution"), option("display.aspect"),
             SetupOptionItem{"display.frame_rate", std::nullopt, verdite::SetupOptionLook::Slider}},
            SetupPageTiers::Hidden};
}

constexpr const char *tiers_intro =
    "Choose an option for each row, or set them all at once. Original is the PlayStation game, Balanced "
    "keeps its look with a steadier picture, and Modern adds every enhancement.";

SetupPage controls_page() {
    const SetupGroup looking{"looking", "Looking up and down", "", {
        choice("17 degrees", "A small tilt, as on the PlayStation.", {"original"}, {{"controls.look_limit", 17.0}}),
        choice("Up to 70 degrees", "Look at the ceiling and at the floor at your feet.", {"balanced", "modern"},
               {{"controls.look_limit", 70.0}}),
    }};
    const SetupGroup vibration{"vibration", "Vibration", "", {
        choice("None", "On-screen buttons give no feedback.", {"original"}, {{"controls.touch_haptics", false}}),
        choice("On button press", "On-screen buttons give a short click when pressed.", {"balanced", "modern"},
               {{"controls.touch_haptics", true}}),
    }};
    return {"controls", "Controls", tiers_intro, {looking, vibration}, SetupPageTiers::Offered};
}

SetupPage presentation_page() {
    const SetupGroup image{"image", "Image", "", {
        choice("Wobbling, warping, dithered",
               "As on the PlayStation: textures warp, polygons wobble and colours are dithered.",
               {"original"},
               {{"display.wiggle", true}, {"display.true_color", false}, {"display.texture_filter", 0.0},
                {"display.aniso", 0.0}, {"display.detailed_map", false}}),
        choice("Steady, sharp pixels",
               "Steady polygons and textures in full colour. Textures stay blocky and crisp, even in the distance.",
               {"balanced", "modern"},
               {{"display.wiggle", false}, {"display.true_color", true}, {"display.texture_filter", 3.0},
                {"display.aniso", 16.0}, {"display.detailed_map", true}}),
        choice("Smooth and filtered",
               "Steady polygons and full colour, with smoothed textures.", {},
               {{"display.wiggle", false}, {"display.true_color", true}, {"display.texture_filter", 1.0},
                {"display.aniso", 16.0}, {"display.detailed_map", true}}),
    }};
    const SetupGroup lighting{"lighting", "Lighting and fog", "", {
        choice("Corner lighting",
               "Lighting and fog as on the PlayStation.",
               {"original"},
               {{"display.pixel_lighting", false}, {"display.ao", 0.0}, {"display.fog", 0.0}}),
        choice("Smooth lighting and fog",
               "Smoother shading on models and smoother fog.",
               {"balanced"},
               {{"display.pixel_lighting", true}, {"display.ao", 0.0}, {"display.fog", 2.0}}),
        costly(choice("Smooth, with soft shadows",
                      "Smooth lighting and fog, plus soft shadows in corners and under ledges.",
                      {"modern"}, {{"display.pixel_lighting", true}, {"display.ao", 2.0}, {"display.fog", 2.0}})),
    }};
    const SetupGroup edges{"edges", "Edges", "", {
        choice("Jagged", "Edges stay jagged.", {"original", "balanced"}, {{"display.antialiasing", 0.0}}),
        choice("Smoothed (FXAA)", "Softens jagged edges with almost no cost.", {"modern"},
               {{"display.antialiasing", 1.0}}),
        costly(choice("Supersampled (4x)", "The cleanest edges, but demanding.", {},
                      {{"display.antialiasing", 2.0}})),
    }};
    const SetupGroup view{"view", "View", "", {
        choice("HUD in the middle", "The gauges and compass stay near the middle of a wide picture.",
               {"original", "balanced"}, {{"display.hud_at_edges", false}}),
        choice("HUD at the edges", "In a wide picture, the gauges move out to the left edge and the compass to the "
                                   "right.",
               {"modern"}, {{"display.hud_at_edges", true}}),
    }};
    const SetupGroup enemies{"enemy_feedback", "Enemies", "", {
        choice("As the original",
               "Slain enemies vanish once they fall, and hits show no flash.",
               {"original", "balanced"},
               {{"gameplay.enemy_hit_flash", false}, {"gameplay.enemy_death_fade", false}}),
        choice("Hit flash and death fade",
               "Enemies flash red when hit, and slain ones fade away.",
               {"modern"}, {{"gameplay.enemy_hit_flash", true}, {"gameplay.enemy_death_fade", true}}),
    }};
    return {"presentation", "Presentation", tiers_intro, {image, lighting, edges, view, enemies},
            SetupPageTiers::Offered};
}

SetupPage turning_page() {
    const SetupGroup sticks{"sticks", "Controls", "", {
        choice("Tank controls (3D)", "The left stick walks and turns, and L1 and R1 strafe.",
               {"original"}, {{"analog.style", 1.0}}),
        choice("Twin stick (2D)",
               "The left stick walks and strafes, and the right stick turns and looks.",
               {"balanced", "modern"}, {{"analog.style", 2.0}}),
        choice("Twin stick (2D) with acceleration",
               "Twin stick, with faster turning the longer you hold the right stick out.", {},
               {{"analog.style", 3.0}}),
    }};
    const SetupGroup enemies{"enemy_turn", "Enemy turn speed", "", {
        choice("Automatic",
               "Enemies turn as fast as your controls let you turn.",
               {"balanced", "modern"}, {{"gameplay.enemy_turn_speed", 0.0}}),
        choice("x1 (original)", "Enemies turn as on the PlayStation.", {"original"},
               {{"gameplay.enemy_turn_speed", 1.0}}),
        choice("x1.5", "Enemies turn one and a half times as fast.", {}, {{"gameplay.enemy_turn_speed", 1.5}}),
        choice("x2", "Enemies turn twice as fast.", {}, {{"gameplay.enemy_turn_speed", 2.0}}),
        choice("x3", "Enemies turn three times as fast.", {}, {{"gameplay.enemy_turn_speed", 3.0}}),
    }};
    return {"turning", "Turning and difficulty",
            "King's Field's fights are balanced around how fast you turn. With a mouse, a touch drag or stick "
            "acceleration you can turn very fast, and slow enemies can be circled forever.\n\nEnemy turn speed lets "
            "enemies keep up with you in a fight.",
            {sticks, enemies},
            SetupPageTiers::Hidden};
}

verdite::SetupWelcome welcome_words() {
    constexpr const char *prompt =
        "Choose a starting point. Every choice it makes is shown on the pages that follow, where you can change any "
        "of them.";
    if (settings().setup_seen >= setup_version)
        return {"Run Setup Again",
                "Choose again how the game should look and control. Your current settings are where Custom starts.", prompt,
                "Cancel"};
    return {"Welcome",
            "Before you play, choose how the game should look and control. Everything here can be changed later in "
            "the settings.",
            prompt, "Skip setup"};
}

SetupSpec kf1_spec() {
    SetupSpec spec;
    spec.version = setup_version;
    spec.welcome = welcome_words();
    spec.tiers = {{"original", "Original", "As the PlayStation ran it."},
                  {"balanced", "Balanced", "That look and feel, with steady polygons and smooth colour."},
                  {"modern", "Modern", "Every enhancement the port adds."}};
    spec.presets = presets();
    spec.pages = {display_page(), controls_page(), presentation_page(), turning_page()};
    return spec;
}

// ---- The screens ----

// Headless: nothing is drawn; the agent channel drives it.
class UndrawnScreen final : public verdite::SetupScreen {
public:
    void show(const verdite::SetupPageView &) override {}
    void close() override {}
};

struct SetupState {
    SetupSpec spec;
    std::optional<verdite::Setup> setup;
    SetupMenuScreen menu_screen;
    UndrawnScreen undrawn_screen;
    bool drawn = false;   // this run has a screen
};
SetupState state;

void mark_seen(int version) {
    settings().setup_seen = version;
    settings_mark_dirty();
}

// Every value the spec would write must be one its row takes, or Finish drops it.
void check_spec(const SetupSpec &spec) {
    int values = 0, problems = 0;
    const auto check = [&](const SetupValue &value) {
        ++values;
        if (options().check(value.option, value.value))
            return;
        ++problems;
        std::printf("[setup] %s: not a value it takes\n", value.option.c_str());
    };
    for (const SetupPreset &preset : spec.presets)
        std::ranges::for_each(preset.values, check);
    for (const SetupPage &page : spec.pages)
        for (const verdite::SetupItem &item : page.items) {
            if (const auto *group = std::get_if<SetupGroup>(&item))
                for (const SetupChoice &each : group->choices)
                    std::ranges::for_each(each.values, check);
            else if (const auto &plain = std::get<SetupOptionItem>(item); plain.shown_while)
                check(*plain.shown_while);
        }
    std::printf("[setup] check: %d value(s), %d problem(s)\n", values, problems);
}

verdite::SetupScreen &screen() {
    if (!state.drawn)
        return state.undrawn_screen;
    return state.menu_screen;
}

} // namespace

void setup_begin(Overlay overlay) {
    // Without the interface nothing could answer it, and it would hold the game paused.
    state.drawn = overlay == Overlay::Drawn && interface_screen();
    check_spec(kf1_spec());
    settings_page_check();
    if (state.drawn && verdite::setup_due(kf1_spec(), settings().setup_seen))
        setup_run();
}

void setup_run() {
    // Rebuilt each time, for the monitor the window is on now.
    state.menu_screen.attach(nullptr);
    state.setup.reset();
    state.spec = kf1_spec();
    state.setup.emplace(state.spec, options(), platform_features(), mark_seen);
    state.menu_screen.attach(&*state.setup);
    state.setup->start(screen());
}

bool setup_open() { return state.setup && state.setup->running(); }

bool setup_shows_game() { return setup_open(); }


bool setup_event(const SDL_Event &event) {
    return setup_open() && state.menu_screen.event(event);
}

void setup_action(const verdite::ui::Action &action) {
    state.menu_screen.action(action);
}

void setup_frame() {
    state.menu_screen.frame();
}

std::string setup_command(std::string_view line) {
    if (line == "start") {
        setup_run();
        return "";
    }
    if (line.empty())
        return "";
    if (!state.setup || !state.setup->running())
        return "setup is not open";
    if (!state.setup->command(line))
        return "not a control that fits";
    return "";
}

std::string setup_json() {
    if (!state.setup || !state.setup->running())
        return "null";
    return verdite::setup_json(state.setup->view());
}
} // namespace kf::ext
