// The keys and the mouse as pictures (verdite/ui_keycaps.h): their labels and
// widths, the RML, and the images a document draws of them.
#include <verdite/ui.h>
#include <verdite/ui_keycaps.h>

#include <doctest/doctest.h>

#include "../src/keycap_letters.h"
#include "../src/keycap_pictures.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace verdite::ui;

namespace {
// The src of the first img in a piece of RML.
std::string source_in(std::string_view rml) {
    constexpr std::string_view src = "src=\"";
    const std::size_t start = rml.find(src);
    if (start == std::string_view::npos)
        return {};
    const std::size_t from = start + src.size();
    return std::string(rml.substr(from, rml.find('"', from) - from));
}

std::uint8_t alpha_at(const TextureUpload &image, std::int32_t x, std::int32_t y) {
    return image.rgba[((static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width_px)) +
                       static_cast<std::size_t>(x)) * 4 + 3];
}

bool premultiplied(const TextureUpload &image) {
    for (std::size_t i = 0; i + 3 < image.rgba.size(); i += 4)
        for (std::size_t c = 0; c < 3; ++c)
            if (image.rgba[i + c] > image.rgba[i + 3])
                return false;
    return true;
}

class TestHost final : public ScreenHost {
public:
    double seconds() const override { return 0; }
    void set_cursor(Cursor) override {}
    void set_clipboard(std::string_view) override {}
    std::string clipboard() const override { return {}; }
    void log(std::string_view) override {}
};

std::vector<std::byte> read_file(const char *path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> chars((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    std::memcpy(bytes.data(), chars.data(), chars.size());
    return bytes;
}
} // namespace

TEST_CASE("ui keycaps: a key's label is short capitals, an arrow for an arrow key") {
    CHECK(keycap_label("F") == "F");
    CHECK(keycap_label("a") == "A");
    CHECK(keycap_label("Escape") == "ESC");
    CHECK(keycap_label("Left Shift") == "SHIFT");
    CHECK(keycap_label("Return") == "ENTER");
    CHECK(keycap_label("Up") == std::string(1, arrow_up));
    CHECK(keycap_label("Keypad 5") == "5");
    CHECK(keycap_label("ScrollLock").size() == 5);
    CHECK(keycap_label("").empty());
}

TEST_CASE("ui keycaps: keys are a US keyboard's widths, Space shortened") {
    CHECK(keycap_width_u("F") == 1.0f);
    CHECK(keycap_width_u("Tab") == 1.5f);
    CHECK(keycap_width_u("Return") == 2.25f);
    CHECK(keycap_width_u("Right Shift") == 2.75f);
    CHECK(keycap_width_u("Space") == 3.0f);
    const TextureUpload one = draw_key("F", 1), enter = draw_key("Return", 1);
    CHECK(one.height_px == 23);
    CHECK(one.width_px == 23);
    CHECK(enter.height_px == 23);
    CHECK(enter.width_px == 52);   // (2.25 units, rounded up)
}

TEST_CASE("ui keycaps: the letters have ink where they are and none beside them") {
    const LetterText bar("I", 50.0f, 50.0f, 20.0f);
    CHECK(bar.ink(50.0f, 50.0f) > 0.5f);
    CHECK(bar.ink(70.0f, 50.0f) == 0.0f);
    const LetterText up(std::string(1, arrow_up), 50.0f, 50.0f, 20.0f);
    CHECK(up.ink(50.0f, 50.0f) == 1.0f);
    CHECK(LetterText::width_for("SHIFT", 10.0f) > LetterText::width_for("F", 10.0f) * 3);
    CHECK(LetterText::width_for("", 10.0f) == 0.0f);
    CHECK(letters_drawable("PGDN"));
    CHECK_FALSE(letters_drawable("\xc3\x96"));
}

TEST_CASE("ui keycaps: a key is opaque in its middle, clear at its corner, premultiplied") {
    const TextureUpload key = draw_key("Q", 2);
    REQUIRE(key.rgba.size() == static_cast<std::size_t>(key.width_px * key.height_px * 4));
    CHECK(alpha_at(key, key.width_px / 2, key.height_px / 2) == 255);
    CHECK(alpha_at(key, 0, 0) == 0);
    CHECK(premultiplied(key));
    const TextureUpload mouse = draw_mouse(MouseButton::Left, 2);
    CHECK(mouse.width_px == 46);
    CHECK(alpha_at(mouse, mouse.width_px / 2, mouse.height_px / 2) == 255);
    CHECK(premultiplied(mouse));
}

TEST_CASE("ui keycaps: the RML names an image only keycap_image reads") {
    const std::string tab = keycap_rml("Tab");
    CHECK(tab.starts_with("<keycap><img src=\""));
    const std::optional<TextureUpload> image = keycap_image(source_in(tab));
    REQUIRE(image.has_value());
    CHECK(image.value_or(TextureUpload{}).width_px == draw_key("Tab", 3).width_px);
    CHECK(keycap_image(source_in(mouse_keycap_rml(MouseButton::Right))).has_value());
    CHECK_FALSE(keycap_image("logo.alpha").has_value());
    CHECK_FALSE(keycap_image("keycap/key-").has_value());
    CHECK_FALSE(keycap_image("keycap/key-4").has_value());
    CHECK_FALSE(keycap_image("keycap/key-zz").has_value());
    CHECK_FALSE(keycap_image("keycap/mouse-9").has_value());
    CHECK_FALSE(keycap_image("keycap/mouse-").has_value());
}

TEST_CASE("ui keycaps: a key the letters cannot print is its name in a box") {
    CHECK(keycap_rml("\xc3\x96") == "<key>\xc3\x96</key>");
    CHECK(keycap_rml("<") == "<key>&lt;</key>");
}

TEST_CASE("ui keycaps: a document shows a key as its picture") {
    TestHost host;
    const std::vector<std::byte> font = read_file(VERDITE_TEST_FONT);
    const std::string rml = "<rml><body>" + keycap_rml("F1") + "</body></rml>";
    const std::vector<Asset> assets = {
        {"fonts/test.ttf", font},
        {"key.rml", {reinterpret_cast<const std::byte *>(rml.data()), rml.size()}},
    };
    const std::vector<FontFace> fonts = {{"fonts/test.ttf", "Test"}};
    std::unique_ptr<Screen> screen = Screen::open({&host, assets, fonts, nullptr});
    REQUIRE(screen != nullptr);
    screen->resize(200, 200, 1);
    Document *page = screen->load("key.rml");
    REQUIRE(page != nullptr);
    page->show();
    const Frame &frame = screen->draw();
    bool drawn = false;
    for (const TextureUpload &upload : frame.uploads)
        drawn |= upload.width_px == 69 && upload.height_px == 69;
    CHECK(drawn);
}
