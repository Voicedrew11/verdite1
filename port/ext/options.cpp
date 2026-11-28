// KF1's settings as libverdite option rows: what the overlay's Settings window
// and Android's settings panel draw. A row's id is its settings.json path where
// it has one. Each set stores, applies and marks the settings for saving.
#include "internal.hpp"
#include "mod_install.h"
#include "mod_menu.h"
#include <kf/platform/coop.h>
#include <kf/platform/language.h>
#include <kf/platform/language_runtime.h>
#include <kf/renderer/frontend.h>
#include <kf/renderer/renderer.h>
#include <type_traits>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <utility>

namespace kf::ext {
namespace {
using verdite::OptionChoice;
using verdite::OptionKind;
using verdite::OptionPage;
using verdite::OptionRow;
using verdite::OptionSection;
using verdite::OptionState;
using verdite::OptionValue;
using verdite::PlatformFeature;

using Apply = void (*)();
void store_only() {}

constexpr auto feature(PlatformFeature f) { return static_cast<verdite::PlatformFeatures>(f); }

OptionRow row(std::string id, OptionKind kind, std::string label, std::string help) {
    OptionRow made;
    made.id = std::move(id);
    made.kind = kind;
    made.label = std::move(label);
    made.help = std::move(help);
    return made;
}

void settings_changed(Apply apply) {
    apply();
    settings_mark_dirty();
}

OptionRow toggle(std::string id, std::string label, std::string help, bool &field, Apply apply) {
    OptionRow made = row(std::move(id), OptionKind::Toggle, std::move(label), std::move(help));
    made.get = [&field] { return OptionValue(field); };
    made.set = [&field, apply](const OptionValue &v) {
        field = std::get<bool>(v);
        settings_changed(apply);
    };
    return made;
}

struct Range {
    double min, max, step;
    const char *format;
};

// A float read back as the decimal it was set to (0.1, not 0.1000000015).
double as_double(float field) { return std::round(static_cast<double>(field) * 1e6) / 1e6; }
double as_double(int field) { return field; }

template <typename Number>
OptionRow number(std::string id, std::string label, std::string help, Number &field, Range range, Apply apply) {
    OptionRow made = row(std::move(id), OptionKind::Number, std::move(label), std::move(help));
    made.min = range.min;
    made.max = range.max;
    made.step = range.step;
    made.format = range.format;
    made.get = [&field] { return OptionValue(as_double(field)); };
    made.set = [&field, apply](const OptionValue &v) {
        const double d = std::get<double>(v);
        field = std::is_integral_v<Number> ? static_cast<Number>(std::lround(d)) : static_cast<Number>(d);
        settings_changed(apply);
    };
    return made;
}

// Ints and enums are held as numbers; bools and strings as themselves.
template <typename Field> constexpr bool held_as_number = std::is_enum_v<Field> || std::is_same_v<Field, int>;

template <typename Field> OptionValue as_value(const Field &field) {
    if constexpr (held_as_number<Field>)
        return static_cast<double>(field);
    else
        return field;
}

template <typename Field>
OptionRow choice(std::string id, std::string label, std::string help, Field &field,
                 std::vector<std::pair<Field, std::string>> choices, Apply apply) {
    OptionRow made = row(std::move(id), OptionKind::Choice, std::move(label), std::move(help));
    for (auto &[value, name] : choices)
        made.choices.push_back(OptionChoice{as_value(value), std::move(name)});
    made.get = [&field] { return as_value(field); };
    made.set = [&field, apply](const OptionValue &v) {
        if constexpr (held_as_number<Field>)
            field = static_cast<Field>(std::get<double>(v));
        else
            field = std::get<Field>(v);
        settings_changed(apply);
    };
    return made;
}

// Several saved settings as one choice (setting_rows.h). Choices are values a choice row holds as
// itself or as a number, as choice() above.
template <typename Choice>
OptionRow combined(std::string id, std::string label, std::string help, std::vector<std::pair<Choice, std::string>> choices,
                   Choice (*read)(const Settings &), void (*write)(Settings &, Choice), Apply apply) {
    OptionRow made = row(std::move(id), OptionKind::Choice, std::move(label), std::move(help));
    for (auto &[value, name] : choices)
        made.choices.push_back(OptionChoice{as_value(value), std::move(name)});
    made.get = [read] { return as_value(read(settings())); };
    made.set = [write, apply](const OptionValue &v) {
        if constexpr (std::is_enum_v<Choice> || std::is_same_v<Choice, int>)
            write(settings(), static_cast<Choice>(std::get<double>(v)));
        else
            write(settings(), std::get<Choice>(v));
        settings_changed(apply);
    };
    return made;
}

OptionRow combined_toggle(std::string id, std::string label, std::string help, bool (*read)(const Settings &),
                          void (*write)(Settings &, bool), Apply apply) {
    OptionRow made = row(std::move(id), OptionKind::Toggle, std::move(label), std::move(help));
    made.get = [read] { return OptionValue(read(settings())); };
    made.set = [write, apply](const OptionValue &v) {
        write(settings(), std::get<bool>(v));
        settings_changed(apply);
    };
    return made;
}

OptionRow status(std::string id, std::string label, std::function<std::string()> text) {
    OptionRow made = row(std::move(id), OptionKind::Status, std::move(label), {});
    made.get = [text = std::move(text)] { return OptionValue(text()); };
    return made;
}

OptionRow note(std::string id, std::string text) {
    return status(std::move(id), {}, [text = std::move(text)] { return text; });
}

OptionRow action(std::string id, std::string label, std::string help, std::function<void()> run) {
    OptionRow made = row(std::move(id), OptionKind::Action, std::move(label), std::move(help));
    made.run = std::move(run);
    return made;
}

OptionRow needs(OptionRow made, PlatformFeature f) {
    made.needs |= feature(f);
    return made;
}

// Adds a condition to a row's state, keeping what it had.
OptionRow shown_if(OptionRow made, std::function<bool()> shown) {
    made.state = [before = std::move(made.state), shown = std::move(shown)] {
        OptionState state = before ? before() : OptionState{};
        state.shown = state.shown && shown();
        return state;
    };
    return made;
}

OptionRow enabled_if(OptionRow made, std::function<bool()> enabled) {
    made.state = [before = std::move(made.state), enabled = std::move(enabled)] {
        OptionState state = before ? before() : OptionState{};
        state.enabled = state.enabled && enabled();
        return state;
    };
    return made;
}

bool not_classic() { return !settings().classic; }

// VSync follows the frame rate: Unlimited turns it off.
void apply_frame_rate() {
    apply_render_settings();
    apply_display_settings();
}

// Classic mode overrides the section's rows; they keep the player's values for later.
OptionSection classic_locked(OptionSection section) {
    for (OptionRow &each : section.rows)
        each = enabled_if(std::move(each), not_classic);
    return section;
}

OptionRow classic_note(const std::string &page) {
    return shown_if(note(page + ".classic_note", "Classic mode is on, so these are locked."),
                    [] { return settings().classic; });
}

void apply_classic() {
    apply_render_settings();
    apply_control_settings();
    coop_room_settings_changed();
}

// A tick rate set by a host goes to the room.
void apply_tick_rate() {
    apply_control_settings();
    coop_room_settings_changed();
}

// ---- Display ----

OptionSection display_window() {
    Settings &s = settings();
    return {"Window", {
        needs(toggle("display.fullscreen", "Fullscreen", "Alt+Enter or F11 also switches it.", s.fullscreen, apply_display_settings),
              PlatformFeature::Window),
        needs(enabled_if(toggle("display.vsync", "VSync", "Unlimited frame rate turns it off.", s.vsync,
                                apply_display_settings),
                         [] { return settings().frame_rate != frame_rate_unlimited; }),
              PlatformFeature::Window),
        enabled_if(choice("display.frame_rate", "Frame rate",
                          "Extra frames are drawn between world updates for smoother motion. The view trails your "
                          "input by one update.",
                          s.frame_rate, {{20, "One per update (original)"}, {0, "Match display refresh"}, {60, "60 fps"},
                                         {120, "120 fps"}, {144, "144 fps"}, {165, "165 fps"}, {240, "240 fps"},
                                         {frame_rate_unlimited, "Unlimited"}},
                          apply_frame_rate),
                   not_classic),
        toggle("display.show_fps", "Show FPS", "", s.show_fps, store_only),
    }};
}

OptionSection display_picture() {
    Settings &s = settings();
    OptionRow rendering = status("display.rendering", "Rendering", [] {
        const RenderTarget target = applied_render_target();
        return std::to_string(target.columns * target.scale) + "x" + std::to_string(render_height * target.scale);
    });
    return classic_locked({"Picture", {
        choice<std::string>("display.aspect", "Aspect ratio",
                            "Wider aspects show more of the world to each side. Menus stay in the centre.", s.aspect,
                            {{"4:3", "4:3 (original)"}, {"16:9", "16:9"}, {"16:10", "16:10"}, {"21:9", "21:9"},
                             {"window", "Match window"}},
                            apply_render_settings),
        enabled_if(toggle("display.hud_at_edges", "HUD at edges",
                          "In a wide picture, the gauges move to the left edge and the compass to the right.",
                          s.hud_at_edges, apply_render_settings),
                   [] { return settings().aspect != "4:3"; }),
        choice("display.resolution", "Resolution",
               "How sharply the 3D world is drawn. 1x matches the PlayStation.",
               s.resolution,
               {{0, "Native (match window)"}, {1, "1x (320x240)"}, {2, "2x"}, {3, "3x"}, {4, "4x"}, {5, "5x"},
                {6, "6x"}, {7, "7x"}, {8, "8x"}},
               apply_render_settings),
        rendering,
        choice("display.antialiasing", "Anti-aliasing",
               "Smooths jagged edges. FXAA is fast; SSAA looks cleanest but is demanding.",
               s.antialiasing, {{0, "Off"}, {1, "FXAA"}, {2, "4x SSAA"}, {3, "9x SSAA"}}, apply_render_settings),
    }});
}

OptionSection graphics_textures() {
    Settings &s = settings();
    return classic_locked({"Textures", {
        choice("display.texture_filter", "Texture filter",
               "How textures on walls, floors and models are smoothed. Sharp keeps them blocky with every pixel the "
               "same size.",
               s.texture_filter,
               {{0, "Nearest (original)"}, {1, "Bilinear"}, {2, "3-point (N64 style)"}, {3, "Sharp (even texels)"}},
               apply_render_settings),
        combined<int>("display.aniso", "Anisotropic filtering",
                      "Reduces shimmer in the distance and keeps floors and walls sharp at an angle. Has no effect "
                      "with 3-point.",
                      {{0, "Off"}, {1, "Trilinear"}, {2, "2x"}, {4, "4x"}, {8, "8x"}, {16, "16x"}}, aniso_choice,
                      set_aniso_choice, apply_render_settings),
        combined_toggle("display.wiggle", "Polygon wiggle",
                        "Polygons jitter and textures warp as you move, as on the PlayStation.",
                        wiggle, set_wiggle, apply_render_settings),
        toggle("display.true_color", "True colour",
               "Smooth colour gradients in shadows and fog. Off gives the PlayStation's coarser, dithered colour.",
               s.true_color, apply_render_settings),
    }});
}

OptionSection graphics_distance() {
    Settings &s = settings();
    return classic_locked({"Distance", {
        toggle("display.detailed_map", "Detailed map",
               "Distant walls keep their full detail, so textures don't change as you walk up to them.",
               s.detailed_map, apply_render_settings),
        choice("display.fog", "Fog",
               "How the darkness over distant walls is drawn. Per pixel is smoother on large walls and floors, and "
               "by distance stays still as you turn.",
               s.fog, {{0, "Corners (original)"}, {1, "Per pixel, by depth"}, {2, "Per pixel, by distance"}},
               apply_render_settings),
        number("display.enhanced_distance", "Enhanced distance",
               "Walls and floors farther away than this look as they did on the PlayStation. 0 enhances everything.",
               s.enhanced_distance, {0, 16, 1, "%.0f cells"}, apply_render_settings),
    }});
}

OptionRow hyllian_only(OptionRow made) {
    return shown_if(std::move(made),
                    [] { return settings().screen_shader == static_cast<int>(ScreenShader::CrtHyllian); });
}

// Not locked by Classic mode: the original game was played on a television.
OptionSection display_screen() {
    Settings &s = settings();
    return {"Screen", {
        choice("display.screen_shader", "Screen shader",
               "Scanlines and CRT look like an old TV, LCD like a handheld screen. Sharp bilinear keeps pixels even "
               "at any window size.",
               s.screen_shader,
               {{0, "Off"}, {1, "Scanlines"}, {2, "CRT (Lottes)"}, {3, "CRT, curved"}, {6, "CRT (Hyllian)"},
                {4, "Sharp bilinear"}, {5, "LCD grid"}},
               apply_render_settings),
        hyllian_only(choice("display.crt_mask", "CRT mask",
                            "The dot or stripe pattern of a CRT screen. Use the 4K patterns on a 4K display.",
                            s.crt_mask,
                            {{0, "None"}, {1, "Aperture grille"}, {2, "Aperture grille (4K)"}, {3, "Slot mask"},
                             {4, "Slot mask (4K)"}, {5, "Dot mask"}, {6, "Dot mask (4K)"}, {7, "TV shadow mask"}},
                            apply_render_settings)),
        hyllian_only(toggle("display.crt_curvature", "CRT curvature", "A curved tube with rounded corners.",
                            s.crt_curvature, apply_render_settings)),
        hyllian_only(number("display.crt_scanlines", "Scanline strength",
                            "How dark the gaps between the game's lines are.", s.crt_scanlines,
                            {0, 100, 1, "%.0f%%"}, apply_render_settings)),
        hyllian_only(number("display.crt_brightness", "CRT brightness",
                            "Makes up for the light the mask and scanlines take away.", s.crt_brightness,
                            {100, 200, 1, "%.0f%%"}, apply_render_settings)),
    }};
}

OptionSection graphics_lighting() {
    Settings &s = settings();
    return classic_locked({"Lighting", {
        toggle("display.pixel_lighting", "Per-pixel lighting",
               "Smoother shading on creatures and other models.",
               s.pixel_lighting, apply_render_settings),
        combined<DynamicLight>("display.dynamic_light", "Dynamic lights",
                               "Torches cast flickering light on nearby walls and floors, and fire and lightning "
                               "spells light up what they pass. With shadows, the nearest lights also cast shadows.",
                               {{DynamicLight::Off, "Off"}, {DynamicLight::On, "On"}, {DynamicLight::Shadows, "On, with shadows"}},
                               dynamic_light, set_dynamic_light, apply_render_settings),
        enabled_if(toggle("display.flame_glow", "Flame glow",
                          "A soft halo around torch flames and fire or lightning spells. Hidden when something is in "
                          "front of the flame.",
                          s.flame_glow, apply_render_settings),
                   [] { return settings().dynamic_lights; }),
        combined<AoChoice>("display.ao", "Ambient occlusion",
                           "Soft shadows in corners, where walls meet floors and under ledges. Higher settings look "
                           "finer but are more demanding.",
                           {{AoChoice::Off, "Off"}, {AoChoice::Low, "Low"}, {AoChoice::Medium, "Medium"}, {AoChoice::High, "High"}},
                           ao_choice, set_ao_choice, apply_render_settings),
    }});
}

OptionSection graphics_accuracy() {
    return classic_locked({"Accuracy", {
        toggle("display.depth_buffer", "Depth buffer",
               "Stops parts of objects showing through walls at some angles. Experimental: some effects may look "
               "different.",
               settings().depth_buffer, apply_render_settings),
    }});
}

OptionPage display_page() {
    return {"Display",
            {OptionSection{"", {classic_note("display")}}, display_window(), display_picture(), display_screen()}};
}

// ---- Graphics ----

OptionPage graphics_page() {
    return {"Graphics", {OptionSection{"", {classic_note("graphics")}}, graphics_textures(), graphics_distance(),
                         graphics_lighting(), graphics_accuracy()}};
}

// ---- Controls ----

OptionSection controls_camera() {
    Settings &s = settings();
    return classic_locked({"Camera", {
        number("controls.look_limit", "Look up/down limit",
               "How far you can look up or down.", s.look_limit,
               {17, 85, 1, "%.0f deg"}, apply_control_settings),
        toggle("controls.head_bob", "Head bob",
               "The camera rises and falls with each step.",
               s.head_bob, apply_control_settings),
    }});
}

OptionRow pad_layout() {
    return choice<std::string>("controls.pad_layout", "Layout",
                               "West: Square attacks, Cross examines, Circle opens the menu, Triangle uses the item "
                               "or spell. Japanese: Triangle attacks, Circle examines, Cross opens the menu, Square "
                               "uses the item or spell.",
                               settings().pad_layout,
                               {{"west", "West (US King's Field)"}, {"jp", "Japanese (this disc's)"}},
                               apply_control_settings);
}

bool analog_on() { return settings().analog.enabled; }
bool twin_stick() { return analog_on() && settings().analog.mode == StickMode::Twin; }

OptionSection gamepad_section(OptionSection section) {
    section = classic_locked(std::move(section));
    for (OptionRow &each : section.rows)
        each = needs(std::move(each), PlatformFeature::Gamepad);
    return section;
}

OptionSection controls_analog() {
    AnalogOptions &a = settings().analog;
    std::vector<std::pair<double, std::string>> sens;
    for (const double stop : stick_sens_stops) {
        char text[16];
        std::snprintf(text, sizeof text, "%.2fx", stop);
        sens.emplace_back(stop, text);
    }
    return gamepad_section({"Sticks", {
        combined<ControlStyle>("analog.style", "Controls",
                               "D-pad: the left stick acts as the D-pad. 3D: the left stick walks and turns, L1 and "
                               "R1 strafe. 2D: the left stick walks and strafes, the right stick turns and looks. "
                               "With acceleration, holding the right stick far out turns faster over time.",
                               {{ControlStyle::DPad, "D-pad"}, {ControlStyle::Tank, "3D (tank)"}, {ControlStyle::Twin, "2D (twin stick)"},
                                {ControlStyle::TwinAccelerated, "2D with acceleration"}},
                               control_style, set_control_style, apply_control_settings),
        enabled_if(combined<double>("analog.stick_sens", "Stick sensitivity", "Turn and look speed together. At 1x, "
                                                                              "a full push turns as fast as the "
                                                                              "D-pad.",
                                    std::move(sens), stick_sens, set_stick_sens, apply_control_settings),
                   analog_on),
        enabled_if(toggle("analog.invert_pitch", "Invert camera", "Push up to look down.", a.invert_pitch,
                          apply_control_settings),
                   twin_stick),
    }});
}

OptionSection controls_fine_tuning() {
    AnalogOptions &a = settings().analog;
    auto in_analog = [](OptionRow made) { return enabled_if(std::move(made), analog_on); };
    auto acceleration_on = [] { return twin_stick() && settings().analog.look_acceleration; };
    return gamepad_section({"Fine tuning", {
        in_analog(number("analog.turn_sensitivity", "Turn speed", "", a.turn_sensitivity, {0.1, 3.0, 0.05, "%.2fx"},
                         apply_control_settings)),
        in_analog(number("analog.pitch_sensitivity", "Look up/down speed", "", a.pitch_sensitivity,
                         {0.1, 3.0, 0.05, "%.2fx"}, apply_control_settings)),
        in_analog(number("analog.move_sensitivity", "Walk speed", "At 1x, a full push walks as fast as the D-pad.", a.move_sensitivity,
                         {0.1, 1.0, 0.05, "%.2fx"}, apply_control_settings)),
        enabled_if(combined<LookResponse>("analog.look_response", "Look response",
                                          "Eased: the view speeds up and slows down smoothly. Stops dead: it stops "
                                          "as soon as you let go. Direct: it follows the stick exactly.",
                                          {{LookResponse::Eased, "Eased (original)"}, {LookResponse::StopsDead, "Stops dead"},
                                           {LookResponse::Direct, "Direct"}},
                                          look_response, set_look_response, apply_control_settings),
                   twin_stick),
        in_analog(number("analog.look_deadzone", "Look deadzone", "", a.look_deadzone, {0.0, 0.5, 0.01, "%.2f"},
                         apply_control_settings)),
        in_analog(number("analog.move_deadzone", "Move deadzone", "", a.move_deadzone, {0.0, 0.5, 0.01, "%.2f"},
                         apply_control_settings)),
        in_analog(number("analog.look_curve", "Look curve",
                         "Higher values give finer control near the centre.", a.look_curve,
                         {0.5, 3.0, 0.05, "%.2f"}, apply_control_settings)),
        in_analog(number("analog.move_curve", "Move curve", "", a.move_curve, {0.5, 3.0, 0.05, "%.2f"},
                         apply_control_settings)),
        enabled_if(number("analog.acceleration_max", "Acceleration up to", "", a.acceleration_max,
                          {1.0, 4.0, 0.1, "%.1fx"}, apply_control_settings),
                   acceleration_on),
        enabled_if(number("analog.acceleration_time_s", "Acceleration time", "", a.acceleration_time_s,
                          {0.1, 2.0, 0.05, "%.2f s"}, apply_control_settings),
                   acceleration_on),
        in_analog(toggle("analog.invert_turn", "Invert turn", "", a.invert_turn, apply_control_settings)),
        in_analog(toggle("analog.invert_strafe", "Invert strafe", "", a.invert_strafe, apply_control_settings)),
        in_analog(toggle("analog.invert_forward", "Invert walk", "", a.invert_forward, apply_control_settings)),
    }});
}

// One row per action, its value the controls in force as text ("Space,MouseLeft"): a Status row, so
// Android shows it as it is, while option_change sets it from text (binding_text_change).
OptionRow binding_status(BindingRow r) {
    OptionRow made = status(binding_row_id(r), action_label(r.action), [r] {
        return controls_text(bindings_in_play(r.group)[static_cast<std::size_t>(r.action)].controls());
    });
    made.help = action_help(r);
    made.state = [r] { return OptionState{true, true, binding_row_note(r)}; };
    return made;
}

OptionSection controls_bindings(BindingGroup group) {
    const bool keys = group == BindingGroup::keys;
    OptionSection section{keys ? "Keyboard and mouse" : "Gamepad buttons", {}};
    if (keys)
        section.rows.push_back(note("controls.bindings.keys.note",
                                    "F1 opens this window, F11 and Alt+Enter switch fullscreen, and Escape pauses "
                                    "and backs out. These keys are fixed."));
    else
        section.rows.push_back(pad_layout());
    for (std::size_t a = 0; a < action_count; ++a)
        section.rows.push_back(binding_status({group, static_cast<Action>(a)}));
    section.rows.push_back(enabled_if(
        action(keys ? "controls.bindings.keys.reset" : "controls.bindings.pad.reset",
               keys ? "Reset keyboard and mouse" : "Reset gamepad buttons",
               keys ? "Restores the default keys and mouse buttons."
                    : "Restores the default buttons for the layout chosen above.",
               [group] { bindings_reset(group); }),
        [group] { return bindings_changed(group); }));
    for (OptionRow &each : section.rows)
        each = needs(std::move(each), keys ? PlatformFeature::Keyboard : PlatformFeature::Gamepad);
    return section;
}

OptionSection controls_touch() {
    return {"Touch screen", {
        needs(toggle("controls.touch_haptics", "Touch vibration",
                     "On-screen buttons give a short click when pressed. Follows your phone's touch feedback setting.",
                     settings().touch_haptics, apply_control_settings),
              PlatformFeature::Touch),
    }};
}

OptionPage controls_page() {
    return {"Controls", {OptionSection{"", {classic_note("controls")}}, controls_camera(), controls_analog(),
                         controls_fine_tuning(), controls_touch()}};
}

// ---- Bindings ----

OptionPage bindings_page() {
    return {"Bindings", {controls_bindings(BindingGroup::keys), controls_bindings(BindingGroup::pad)}};
}

// ---- Gameplay ----

OptionSection gameplay_classic() {
    OptionRow classic = toggle("gameplay.classic_mode", "Classic mode",
                               "Plays King's Field exactly as it shipped on the PlayStation, with none of this "
                               "version's additions or fixes. Fullscreen, volume, controls, language and mods stay "
                               "as you set them.",
                               settings().classic, apply_classic);
    classic.state = [] {
        OptionState state;
        if (settings().classic)
            state.note = "Your own settings are kept for when you turn it off.";
        return state;
    };
    return {"", {classic}};
}

OptionSection gameplay_world() {
    Settings &s = settings();
    OptionSection section = classic_locked({"World", {
        choice("gameplay.tick_rate", "Tick rate",
               "How fast the game runs. Walking, turning, enemies and timers all speed up or slow down with it; the "
               "music does not.",
               s.tick_rate, {{30, "30 a second (fast)"}, {20, "20 a second (the game's limit)"},
                             {15, "15 a second (default)"}, {12, "12 a second (slower)"}},
               apply_tick_rate),
        toggle("gameplay.auto_use_keys", "Auto-use keys",
               "Opens locked doors and chests automatically if you have the right key.",
               s.auto_keys, apply_control_settings),
        toggle("gameplay.reload_on_death", "Reload on death",
               "When you die, your last save loads. A Dragon Tree Fruit revives you at the fountain once it flows.",
               s.reload_on_death, store_only),
    }});
    // In a room everyone runs at the host's speed.
    section.rows.front() = enabled_if(std::move(section.rows.front()), [] { return !coop_follows_host(); });
    return section;
}

OptionSection gameplay_enemies() {
    Settings &s = settings();
    std::vector<std::pair<double, std::string>> turns;
    turns.emplace_back(enemy_turn_automatic, "Automatic");
    turns.emplace_back(1.0, "x1 (original)");
    for (int quarters = 5; quarters <= 16; ++quarters) {
        const double scale = quarters / 4.0;
        char text[16];
        std::snprintf(text, sizeof text, "x%.2f", scale);
        turns.emplace_back(scale, text);
    }
    return classic_locked({"Enemies", {
        combined<double>("gameplay.enemy_turn_speed", "Enemy turn speed",
                         "How fast enemies turn to face you in a fight. Automatic matches how fast your controls let "
                         "you turn.",
                         std::move(turns), enemy_turn_choice, set_enemy_turn_choice, apply_control_settings),
        toggle("gameplay.enemy_hit_flash", "Hit flash",
               "Enemies flash red when you hit them.",
               s.enemy_hit_flash, apply_control_settings),
        toggle("gameplay.enemy_death_fade", "Death fade",
               "Slain enemies stay a moment where they fell, then fade away.",
               s.enemy_death_fade, apply_control_settings),
    }});
}

OptionPage gameplay_page() {
    return {"Gameplay", {gameplay_classic(), gameplay_world(), gameplay_enemies()}};
}

// ---- Language ----

// A file chosen in a dialog. The dialog answers later, possibly on another
// thread, so options_poll picks the result up on the game thread.
enum class Pick : std::uint8_t { None, Patch, Disc, Mod };
std::mutex pick_lock;
Pick pick_pending = Pick::None, pick_done = Pick::None;
std::string pick_path;

const SDL_DialogFileFilter *pick_filter(Pick purpose) {
    static const SDL_DialogFileFilter patch_filter[] = {{"English patch (.rar or .ppf)", "rar;ppf;zip;7z"}};
    static const SDL_DialogFileFilter disc_filter[] = {{"Disc images", "cue;bin;iso;chd"}};
    static const SDL_DialogFileFilter mod_filter[] = {{"Mods (.zip)", "zip"}};
    if (purpose == Pick::Patch)
        return patch_filter;
    return purpose == Pick::Mod ? mod_filter : disc_filter;
}

void pick_file(Pick purpose) {
    {
        std::lock_guard guard(pick_lock);
        pick_pending = purpose;
    }
    SDL_ShowOpenFileDialog([](void *, const char *const *files, int) {
        std::lock_guard guard(pick_lock);
        pick_done = files && files[0] ? pick_pending : Pick::None;
        pick_path = files && files[0] ? files[0] : "";
        pick_pending = Pick::None;
    }, nullptr, window(), pick_filter(purpose), 1, nullptr, false);
}

void choose_language(Language language) {
    settings().language = language_code(language);
    language_preference = language;
    language_request(language);
    settings_mark_dirty();
}

LanguageTask task_now() { return language_task_state(nullptr); }
bool both_languages() { return language_available(Language::English) && language_available(Language::Japanese); }
Language other_language() { return game_language() == Language::English ? Language::Japanese : Language::English; }

OptionRow language_choice() {
    OptionRow made = row("gameplay.language", OptionKind::Choice, "Language",
                         "English is John Osborne's fan translation. Saves work in both languages.");
    made.choices = {{std::string("en"), "English"}, {std::string("ja"), "Japanese"}};
    made.get = [] { return OptionValue(std::string(language_code(language_requested()))); };
    made.set = [](const OptionValue &v) {
        Language language;
        if (language_parse(std::get<std::string>(v).c_str(), &language))
            choose_language(language);
    };
    made.state = [] {
        OptionState state;
        state.enabled = both_languages();
        if (language_requested() != game_language())
            state.note = std::string("Switches to ") + language_name(language_requested()) + " when you return to "
                                                                                             "the game.";
        else
            state.note = std::string("In use: ") + language_name(game_language()) + ". The game's Configuration menu "
                                                                                    "can switch too.";
        return state;
    };
    return made;
}

OptionRow language_files(Language language) {
    return status(std::string("language.files.") + language_code(language), language_name(language),
                  [language] { return std::string(language_available(language) ? "ready" : "not set up"); });
}

OptionSection language_setup() {
    auto idle = [] { return task_now() != LanguageTask::Working; };
    auto needs_english = [] { return !language_available(Language::English) && language_available(Language::Japanese); };
    auto needs_japanese = [] { return !language_available(Language::Japanese); };
    OptionRow message = status("language.task", "", [] {
        std::string text;
        language_task_state(&text);
        return text;
    });
    return {"Game files", {
        language_files(Language::English),
        language_files(Language::Japanese),
        shown_if(note("language.english_note", "To play in English, add the translation patch."),
                 needs_english),
        enabled_if(shown_if(action("language.download_english", "Download English patch",
                                   "Downloads the English translation, about 6 MB, and sets it up.",
                                   language_task_download_english),
                            needs_english),
                   idle),
        needs(enabled_if(shown_if(action("language.patch_file", "Choose patch file...",
                                         "Kings_Field_Jap_to_Eng_v1.0.rar, or the .ppf inside it.",
                                         [] { pick_file(Pick::Patch); }),
                                  needs_english),
                         idle),
              PlatformFeature::FileDialog),
        shown_if(note("language.japanese_note",
                      "Japanese needs your original Japanese disc image: .cue and .bin, .iso or .chd. A disc that "
                      "already has the English patch won't work."),
                 needs_japanese),
        needs(enabled_if(shown_if(action("language.add_disc", "Add Japanese disc...", "", [] { pick_file(Pick::Disc); }),
                                  needs_japanese),
                         idle),
              PlatformFeature::FileDialog),
        shown_if(message, [] { return task_now() != LanguageTask::Idle; }),
        shown_if(action("language.switch", "Switch language", "", [] {
                     choose_language(other_language());
                     language_task_clear();
                 }),
                 [] { return task_now() == LanguageTask::Done && language_available(other_language()); }),
        shown_if(action("language.task_ok", "OK", "", language_task_clear),
                 [] { return task_now() == LanguageTask::Failed; }),
    }};
}

// ---- General ----

OptionSection interface_overlay() {
    Settings &s = settings();
    OptionRow scale = number("overlay.ui_scale", "Interface scale",
                             "The size of this window. Changes when you let go of the slider.", s.ui_scale,
                             {0.75, 2.5, 0.05, "%.2f"}, store_only);
    scale.settle = true;
    return {"Interface", {
        scale,
        toggle("overlay.pause_when_open", "Pause while open", "", s.pause_when_open, store_only),
        toggle("overlay.item_descriptions", "Item descriptions",
               "Shows what an item does under its picture in the item menu.",
               s.item_descriptions, store_only),
        action("overlay.run_setup", "Run setup again",
               "Goes through the first-launch setup again. Nothing changes until you confirm at the end.",
               setup_run),
    }};
}

OptionSection interface_updates() {
    OptionRow check = toggle("overlay.update_check", "Check for updates",
                             "Looks for a new version at launch, once a day at most. Nothing is downloaded.",
                             settings().update_check, store_only);
    check.state = [] {
        OptionState state;
        state.note = update_notice_setting_note();
        return state;
    };
    return {"Updates", {check}};
}

OptionSection interface_discord() {
    Settings &s = settings();
    OptionRow presence = toggle("discord.enabled", "Discord Rich Presence",
                                "Shows what you're doing in the game on your Discord profile.",
                                s.discord, store_only);
    presence.state = [] {
        OptionState state;
        state.enabled = !discord_forced();
        if (discord_forced())
            state.note = "Set at launch for this session.";
        return state;
    };
    OptionSection section{"Discord", {
        presence,
        enabled_if(toggle("discord.level", "Level", "", s.discord_level, store_only), discord_enabled),
        enabled_if(toggle("discord.location", "Location", "Your floor and area.", s.discord_location, store_only),
                   discord_enabled),
        enabled_if(toggle("discord.vitals", "HP and MP", "", s.discord_vitals, store_only), discord_enabled),
        enabled_if(toggle("discord.exp", "EXP", "EXP needed for the next level.", s.discord_exp, store_only), discord_enabled),
    }};
    for (OptionRow &each : section.rows)
        each = needs(std::move(each), PlatformFeature::Discord);
    return section;
}

OptionPage general_page() {
    OptionSection sound{"", {number("audio.volume", "Volume", "", settings().volume, {0, 100, 1, "%.0f%%"},
                                    apply_audio_settings)}};
    return {"General", {std::move(sound), OptionSection{"Language", {language_choice()}}, language_setup(),
                        interface_overlay(), interface_updates(), interface_discord()}};
}

// ---- Multiplayer ----

#if KF_ONLINE
OptionSection multiplayer_own() {
    Settings &s = settings();
    return {"Players", {
        choice("online.name_bars", "Name bars",
               "Shows other players' names above them. In sight hides names behind walls.",
               s.name_bars, {{2, "Through walls"}, {1, "In sight"}, {0, "Off"}}, store_only),
        toggle("online.pickup_feed", "Party's finds",
               "Shows what your party finds, buys, sells and uses at the side of the screen.",
               s.pickup_feed, store_only),
        toggle("online.messages", "Messages",
               "Read messages other players left on the ground, and leave your own with the Message Stone. Uses the "
               "online service and is always on in coop.",
               s.online_messages, store_only),
    }};
}

OptionRow send_away_row(std::size_t slot) {
    OptionRow made = action("online.send_away." + std::to_string(slot), "Send away guest " + std::to_string(slot + 1),
                            "Removes this player from your room for this session. Their character stays in the world "
                            "and their gear goes back in the pack.",
                            [slot] { coop_send_away(slot); });
    made.state = [slot] {
        OptionState state;
        state.note = coop_guest_name(slot);
        state.shown = !state.note.empty();
        return state;
    };
    return made;
}

OptionSection multiplayer_host() {
    Settings &s = settings();
    OptionSection section{"Your room", {
        toggle("online.room_open", "New players",
               "Lets new players join this world. Players with a character here can always rejoin.",
               s.room_open, store_only),
        choice("online.revive_wait_s", "Revive wait",
               "The longest a fallen player waits to come back beside a teammate. They return sooner once the fight "
               "ends.",
               s.revive_wait_s, {{10, "10 seconds"}, {30, "30 seconds"}, {60, "60 seconds"}}, coop_room_settings_changed),
    }};
    for (std::size_t slot = 0; slot < coop_guest_slots; ++slot)
        section.rows.push_back(send_away_row(slot));
    for (OptionRow &each : section.rows)
        each = shown_if(std::move(each), coop_hosting);
    return section;
}

// The settings under the F1 menu's Online page (port/ui/online_page.cpp), which takes this title.
OptionPage multiplayer_page() { return {"Online", {multiplayer_own(), multiplayer_host()}}; }
#endif

// ---- Mods ----

std::string mod_install_note;   // what the last install did

std::optional<verdite::ModInfo> mod_named(const std::string &id) {
    for (verdite::ModInfo &mod : mods_list())
        if (mod.id == id)
            return std::move(mod);
    return std::nullopt;
}

// A mod switched on or off, with why it is not running under it.
OptionRow mod_row(const verdite::ModInfo &mod) {
    std::string help = mod.description;
    if (!mod.author.empty())
        help += (help.empty() ? "By " : " By ") + mod.author + ".";
    OptionRow made = row("mods.enabled." + mod.id, OptionKind::Toggle,
                         mod.version.empty() ? mod.name : mod.name + "  v" + mod.version, std::move(help));
    made.get = [id = mod.id] {
        const std::optional<verdite::ModInfo> now = mod_named(id);
        return OptionValue(now && now->enabled);
    };
    made.set = [id = mod.id](const OptionValue &v) { mods_set_enabled(id, std::get<bool>(v)); };
    made.state = [id = mod.id] {
        OptionState state;
        state.enabled = !mods_off_in_room();
        const std::optional<verdite::ModInfo> now = mod_named(id);
        if (!now)
            return state;
        if (now->state == verdite::ModState::Failed)
            state.note = "Error: " + now->error;
        else if (now->held)
            state.note = "Off in Classic mode.";
        else if (now->state == verdite::ModState::Running)
            state.note = "Running.";
        return state;
    };
    return made;
}

// Every installed mod, and the folder they live in.
OptionSection installed_mods() {
    OptionSection section{"Installed", {}};
    section.rows.push_back(shown_if(note("mods.off_in_room", "Mods are off in coop and come back when you leave the "
                                                             "room."),
                                    mods_off_in_room));
    const std::vector<verdite::ModInfo> list = mods_list();
    if (list.empty())
        section.rows.push_back(note("mods.none", "No mods yet. Create a folder in the mods folder with a mod.json "
                                                 "and main.lua."));
    for (const verdite::ModInfo &mod : list)
        section.rows.push_back(mod_row(mod));
    section.rows.push_back(enabled_if(action("mods.reload", "Reload all",
                                             "Reloads every mod. A mod also reloads by itself when you save its "
                                             "files.",
                                             mods_reload_all),
                                      [] { return !mods_off_in_room(); }));
    section.rows.push_back(needs(action("mods.folder", "Open mods folder", "", mods_open_folder), PlatformFeature::Window));
    section.rows.push_back(status("mods.folder_path", "Folder", [] { return mods_dir().string(); }));
    return section;
}

// The Mods page: installing from a .zip, every mod, then each mod's own menu.
OptionPage mods_page() {
    OptionPage page = mod_menu_options_page();
    page.sections.insert(page.sections.begin(), installed_mods());
    OptionSection install{"", {
        needs(action("mods.install", "Install mod...",
                     "Choose a mod's .zip file. New mods start off; turn them on under MODS on the title screen.",
                     [] { pick_file(Pick::Mod); }),
              PlatformFeature::FileDialog),
        shown_if(status("mods.install_note", "", [] { return mod_install_note; }),
                 [] { return !mod_install_note.empty(); }),
    }};
    page.sections.insert(page.sections.begin(), std::move(install));
    return page;
}

} // namespace

static std::vector<verdite::OptionPage> all_pages() {
    return {gameplay_page(), display_page(), graphics_page(), controls_page(), bindings_page(), general_page(),
#if KF_ONLINE
            multiplayer_page(),
#endif
            mods_page()};
}

verdite::OptionTable &options() {
    static verdite::OptionTable table(all_pages());
    return table;
}

void options_rebuild() {
    options() = verdite::OptionTable(all_pages());
}

verdite::PlatformFeatures platform_features() {
    verdite::PlatformFeatures has = feature(PlatformFeature::Gamepad) | feature(PlatformFeature::FileDialog);
#ifdef __ANDROID__
    has |= feature(PlatformFeature::Touch);
#else
    has |= feature(PlatformFeature::Window) | feature(PlatformFeature::Keyboard) | feature(PlatformFeature::Mouse) |
           feature(PlatformFeature::Discord);
#endif
    return has;
}

void options_poll() {
    // KF_TEST_INSTALL_MOD=<archive>: installed once at start as if picked, for a test with no dialog.
    static const char *test_install = std::getenv("KF_TEST_INSTALL_MOD");
    if (test_install) {
        mod_install_note = mod_install_from_archive(test_install);
        std::printf("[mods] %s\n", mod_install_note.c_str());
        test_install = nullptr;
    }
    std::lock_guard guard(pick_lock);
    if (pick_done == Pick::Patch)
        language_task_patch_file(pick_path);
    else if (pick_done == Pick::Disc)
        language_task_add_disc(pick_path);
    else if (pick_done == Pick::Mod)
        mod_install_note = mod_install_from_archive(pick_path);
    pick_done = Pick::None;
}

std::string options_json() { return verdite::options_json(options().view(platform_features())); }

std::string option_change(std::string_view id, std::string_view text) {
    if (const auto why = binding_text_change(id, text))
        return *why;
    const OptionRow *found = options().find(id);
    if (!found)
        return "no such option";
    if (found->kind == OptionKind::Action)
        return text.empty() && options().run(id) ? "" : "cannot press it now";
    const auto value = verdite::option_value_from_text(*found, text);
    if (!value)
        return "not a value it takes";
    return options().set(id, *value) ? "" : "cannot change it now";
}
}
