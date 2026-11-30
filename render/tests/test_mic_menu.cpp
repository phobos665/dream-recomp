// The microphone screen's behaviour and its saved choice, without a window.
#include <string>
#include <vector>

#include "dream/render/mic_menu.h"

#include "doctest.h"

using namespace dream::render;

namespace {
const std::vector<std::string> kDevices = {"Microphone Array (Intel\xC2\xAE Smart Sound)",
                                           "Headset Microphone (USB)"};
MicChoice device(const std::string& name) {
    MicChoice c;
    c.mode = MicChoice::Mode::Device;
    c.device = name;
    return c;
}
MicChoice silent() {
    MicChoice c;
    c.mode = MicChoice::Mode::Silent;
    return c;
}
}  // namespace

TEST_CASE("mic menu: rows are default, each device, silent, close") {
    MicMenu m;
    m.open(kDevices, MicChoice{}, true);
    CHECK(m.activate() == MicMenu::Action::None);  // the default is already in use
    m.move(1);
    REQUIRE(m.activate() == MicMenu::Action::Choose);
    CHECK(m.chosen() == device(kDevices[0]));
    m.move(1);
    REQUIRE(m.activate() == MicMenu::Action::Choose);
    CHECK(m.chosen() == device(kDevices[1]));
    m.move(1);
    REQUIRE(m.activate() == MicMenu::Action::Choose);
    CHECK(m.chosen() == silent());
    m.move(1);
    CHECK(m.activate() == MicMenu::Action::Close);
    m.move(1);  // wraps to the top
    CHECK(m.activate() == MicMenu::Action::None);
}

TEST_CASE("mic menu: the cursor starts on what is in use") {
    MicMenu m;
    m.open(kDevices, device(kDevices[1]), true);
    CHECK(m.activate() == MicMenu::Action::None);  // the headset row, already current
    m.move(-1);
    REQUIRE(m.activate() == MicMenu::Action::Choose);
    CHECK(m.chosen() == device(kDevices[0]));
}

TEST_CASE("mic menu: a saved device that is unplugged starts the cursor on the default") {
    MicMenu m;
    m.open(kDevices, device("Gone Microphone"), true);
    // Row 0 is the default, which is not what is current, so choosing it is a change.
    REQUIRE(m.activate() == MicMenu::Action::Choose);
    CHECK(m.chosen() == MicChoice{});
}

TEST_CASE("mic menu: choosing keeps the screen open; applying marks the new choice") {
    MicMenu m;
    m.open(kDevices, MicChoice{}, true);
    m.move(2);
    REQUIRE(m.activate() == MicMenu::Action::Choose);
    CHECK(m.is_open());
    m.set_current(m.chosen());
    CHECK(m.current() == device(kDevices[1]));
    CHECK(m.activate() == MicMenu::Action::None);  // choosing it again changes nothing
    m.back();
    CHECK_FALSE(m.is_open());
}

TEST_CASE("mic menu: without a microphone in the run there is only close") {
    MicMenu m;
    m.open(kDevices, MicChoice{}, false);
    CHECK(m.activate() == MicMenu::Action::Close);
    m.move(1);
    CHECK(m.activate() == MicMenu::Action::Close);
}

TEST_CASE("mic choice: every mode survives a round trip through its file") {
    for (const MicChoice& c : {MicChoice{}, device(kDevices[0]), silent()})
        CHECK(MicChoice::from_text(c.to_text()) == c);
}

TEST_CASE("mic choice: a broken file means the default device, never silence") {
    CHECK(MicChoice::from_text("") == MicChoice{});
    CHECK(MicChoice::from_text("mode = sideways\n") == MicChoice{});
    CHECK(MicChoice::from_text("mode = device\n") == MicChoice{});  // a device with no name
    CHECK(MicChoice::from_text("  mode =  silent \r\n") == silent());
}

TEST_CASE("mic menu: names are cut down to what the font can draw") {
    CHECK(displayable("Microphone Array (Intel\xC2\xAE Smart Sound)", 64) ==
          "Microphone Array (Intel Smart Sound)");
    CHECK(displayable("Headset Microphone (USB)", 12) == "Headset Mi..");
    CHECK(displayable("Short", 12) == "Short");
}

TEST_CASE("mic menu: drawing stays inside the frame and paints the card") {
    std::vector<std::uint32_t> px(320 * 240, 0);
    MicMenu m;
    m.open(kDevices, MicChoice{}, true);
    m.draw(px.data(), 320, 320, 240, 0.5f, "hearing the default recording device");
    CHECK(px[0] != 0);                    // the shade over the game
    CHECK(px[120 * 320 + 160] != px[0]);  // the card in the middle is not the shade
    m.close();
    std::vector<std::uint32_t> untouched(320 * 240, 0);
    m.draw(untouched.data(), 320, 320, 240, 0.5f, "");
    CHECK(untouched[0] == 0);  // a closed screen draws nothing
}
