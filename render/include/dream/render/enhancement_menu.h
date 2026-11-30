// The enhancements screen (F5): switches for changes a game's own native code makes on top of the
// original, such as Seaman's hand following the mouse. Each is off until the player turns it on.
//
// The screen itself knows nothing about any game. A title that has enhancements lists them through
// its extension (runtime/boot/game_extension.h); one that has none shows an empty screen saying so.
// Built like the microphone screen (mic_menu.h): device-independent, so navigation is unit-tested
// without a window, and drawn on the same card in the same palette.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dream::render {

// One switch. `key` is what the settings file stores, so it must not change once shipped; `label`
// and `note` are what the player reads, in what the overlay font can draw.
struct Enhancement {
    std::string key;
    std::string label;
    std::string note;  // one line under the list for the selected switch: what it does
    bool on = false;
};

// Saved as "key = on" or "key = off" lines, one file per title, beside the bindings.
std::string enhancements_to_text(const std::vector<Enhancement>& items);
// Sets `on` for every item whose key appears. Unknown keys and malformed lines are ignored: a file
// written by a later build, or edited by hand, must not stop a title starting.
void enhancements_from_text(const std::string& text, std::vector<Enhancement>& items);

class EnhancementMenu {
public:
    enum class Action { None, Close, Toggled };

    // `title` heads the card: the game's name.
    void open(std::string title, std::vector<Enhancement> items);
    void close() { open_ = false; }
    bool is_open() const noexcept { return open_; }

    void move(int delta);
    // Return/A. Toggled means the selected switch flipped: items() and toggled() say which, and the
    // caller applies and saves it. The screen stays open.
    Action activate();

    const std::vector<Enhancement>& items() const noexcept { return items_; }
    int toggled() const noexcept { return toggled_; }

    void draw(std::uint32_t* rgba, unsigned pitch, unsigned width, unsigned height) const;

private:
    int row_count() const { return static_cast<int>(items_.size()) + 1; }  // the items, then close
    int close_row() const { return row_count() - 1; }

    std::string title_;
    std::vector<Enhancement> items_;
    bool open_ = false;
    int row_ = 0, toggled_ = -1;
};

}  // namespace dream::render
