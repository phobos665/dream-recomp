// The enhancements screen (F5): navigation, switching and the settings file, without a window.
#include <cstdint>
#include <string>
#include <vector>

#include "dream/render/enhancement_menu.h"

#include "doctest.h"

using dream::render::Enhancement;
using dream::render::EnhancementMenu;

namespace {

std::vector<Enhancement> two() {
    return {{"pointer", "MOUSE MOVES THE HAND", "THE HAND FOLLOWS THE POINTER.", false},
            {"other", "SOMETHING ELSE", "", true}};
}

}  // namespace

TEST_CASE("enhancement menu: return switches the selected item and says which") {
    EnhancementMenu m;
    m.open("SEAMAN", two());
    REQUIRE(m.is_open());
    CHECK(m.activate() == EnhancementMenu::Action::Toggled);
    CHECK(m.toggled() == 0);
    CHECK(m.items()[0].on);
    CHECK(m.items()[1].on);  // untouched
    m.move(1);
    CHECK(m.activate() == EnhancementMenu::Action::Toggled);
    CHECK(m.toggled() == 1);
    CHECK_FALSE(m.items()[1].on);
}

TEST_CASE("enhancement menu: the last row closes, and the cursor wraps") {
    EnhancementMenu m;
    m.open("SEAMAN", two());
    m.move(-1);  // wraps from the first item to close
    CHECK(m.activate() == EnhancementMenu::Action::Close);
    m.move(1);  // and back round to the first item
    CHECK(m.activate() == EnhancementMenu::Action::Toggled);
    CHECK(m.toggled() == 0);
}

TEST_CASE("enhancement menu: a game with none has only close") {
    EnhancementMenu m;
    m.open("CRAZY TAXI", {});
    CHECK(m.activate() == EnhancementMenu::Action::Close);
    m.move(1);
    CHECK(m.activate() == EnhancementMenu::Action::Close);
    std::vector<std::uint32_t> px(320 * 240, 0);
    m.draw(px.data(), 320, 320, 240);  // must not index an empty list
}

TEST_CASE("enhancements: the settings file round-trips, and ignores what it does not know") {
    std::vector<Enhancement> items = two();
    items[0].on = true;
    items[1].on = false;
    const std::string text = dream::render::enhancements_to_text(items);

    std::vector<Enhancement> loaded = two();  // the defaults: pointer off, other on
    dream::render::enhancements_from_text(text + "retired = on\npointer = maybe\nnonsense\n",
                                          loaded);
    CHECK(loaded[0].on);
    CHECK_FALSE(loaded[1].on);
}

TEST_CASE("enhancement menu: drawing every row selected stays inside the frame") {
    EnhancementMenu m;
    m.open("A TITLE LONG ENOUGH TO NEED CUTTING SHORT ON A SMALL FRAME", two());
    std::vector<std::uint32_t> px(320 * 240, 0);
    for (int i = 0; i < 3; ++i) {
        m.draw(px.data(), 320, 320, 240);
        m.move(1);
    }
    bool drew = false;
    for (std::uint32_t p : px) drew = drew || p != 0;
    CHECK(drew);
}
