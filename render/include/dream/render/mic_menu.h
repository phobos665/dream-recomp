// The microphone screen (F2): which host recording device the guest's microphone hears.
//
// Built like the binding screen (input_menu.h): device-independent, so the navigation is
// unit-tested without a window, drawn on the same card in the same palette with the same font. The
// caller lists the devices, applies a choice, and saves it.
//
// One difference from the binding screen: the game keeps running while this screen is up. The
// level meter shows what the game is being sent, and the game only asks for sound while it runs.
// The caller holds the controller at rest instead, so moving the cursor does not also move the
// game.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dream::render {

// What the microphone listens to. Saved as text next to the bindings, so it follows the player
// across titles the way a controller layout does.
struct MicChoice {
    enum class Mode { Default, Device, Silent };
    Mode mode = Mode::Default;
    std::string device;  // the device's full name, for Mode::Device

    bool operator==(const MicChoice&) const = default;

    std::string to_text() const;
    // Unknown or malformed text gives the default device: a broken file must not leave a player
    // with a microphone that silently hears nothing.
    static MicChoice from_text(const std::string& text);
};

class MicMenu {
public:
    enum class Action { None, Close, Choose };

    // `devices` are the host's recording devices now; `current` is what the microphone hears;
    // `attached` says whether this run has a microphone at all (--mic). The cursor starts on the
    // current choice.
    void open(std::vector<std::string> devices, const MicChoice& current, bool attached);
    void close() { open_ = false; }
    bool is_open() const noexcept { return open_; }

    void move(int delta);
    // Return/A. Choose means chosen() holds a new selection for the caller to apply; the screen
    // stays open, so the player can see the meter answer before leaving.
    Action activate();
    void back() { open_ = false; }

    const MicChoice& chosen() const noexcept { return chosen_; }
    // What is in use now, which the screen marks. Set by the caller once a choice is applied, or
    // to the old choice again when it could not be.
    void set_current(const MicChoice& c) { current_ = c; }
    const MicChoice& current() const noexcept { return current_; }

    // `level` is the recent peak of what the game was sent, 0 to 1. `status` is one line under the
    // meter: the open device, or why it could not be opened.
    void draw(std::uint32_t* rgba, unsigned pitch, unsigned width, unsigned height, float level,
              const std::string& status) const;

private:
    // Rows: the default device, one per device, silence, then close. With no microphone in the
    // run, only close.
    int row_count() const;
    int close_row() const { return row_count() - 1; }
    MicChoice choice_at(int row) const;

    std::vector<std::string> devices_;
    MicChoice current_, chosen_;
    bool open_ = false, attached_ = false;
    int row_ = 0;
};

// A device name in what the overlay font can draw: printable ASCII only, so a trademark sign does
// not leave a hole, cut to `max_chars` with a trailing ".." when it is longer.
std::string displayable(const std::string& name, std::size_t max_chars);

}  // namespace dream::render
