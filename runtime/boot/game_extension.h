// A title's own native code: the one place game-specific C++ lives.
//
// Everything else in the repository is shared by every title. What belongs to one game alone -- a
// renderer rule only that game's console output justifies, an enhancement that reaches into that
// game's memory -- goes in games/<id>/native/*.cpp instead, which dream_add_game compiles into that
// title's launcher and no other. A title without a native/ directory gets the empty extension
// (no_extension.cpp), so this costs the others nothing.
//
// The interface is deliberately small and grows only when a title needs a new hook. Each hook is
// called from runtime/boot/boot_main.cpp at a fixed point, documented here.
//
// Enhancements -- changes on top of the original game -- are always optional: off until the player
// switches them on in the F5 screen, which saves the choice per title. A hook that changes what the
// game does must do nothing while its switch is off.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "dream/runtime/maple/maple.h"
#include "dream/runtime/mem/dc_memory.h"

namespace dream::render::vk {
class Renderer;
}

namespace dream::boot {

// The host's mouse or trackpad over the game's picture, in guest pixels (0 to 640 across, 0 to 480
// down). `over` is false when there is no window, when the pointer is off the picture, or while one
// of the launcher's screens is up.
struct GuestPointer {
    bool over = false;
    float x = 0, y = 0;
    bool moved = false;  // since the previous vertical blank
    bool left = false, right = false, middle = false;
};

// One switch on the F5 screen. `key` is what the settings file stores and must not change once
// shipped. `label` and `note` are drawn in the overlay font: letters, digits and . , : - ( ) only.
struct EnhancementInfo {
    std::string key;
    std::string label;
    std::string note;
};

class GameExtension {
public:
    virtual ~GameExtension() = default;

    // The title's enhancements, in the order the screen lists them. All start off.
    virtual std::vector<EnhancementInfo> enhancements() const { return {}; }
    // Called when the player switches one, and at start for each one saved as on.
    virtual void set_enhancement(const std::string& key, bool on) {
        (void)key;
        (void)on;
    }

    // Once, when the window opens and before the first frame is drawn. For rules about how this
    // title's display lists are drawn that are not yet shown to hold for every title.
    virtual void configure_renderer(dream::render::vk::Renderer& renderer) { (void)renderer; }

    // Whether the host's arrow should be hidden over the picture: the game draws its own pointer.
    virtual bool hides_host_cursor() const { return false; }

    // Every vertical blank while the window is open, after the controller has been read and
    // before the game next polls it. `pad` may be changed: it is what the game will see.
    virtual void vblank(dream::mem::DcMemory& memory, const GuestPointer& pointer,
                        dream::maple::ControllerState& pad) {
        (void)memory;
        (void)pointer;
        (void)pad;
    }
};

// Defined once per launcher: by the title's games/<id>/native/ code, or by no_extension.cpp.
std::unique_ptr<GameExtension> make_game_extension();

}  // namespace dream::boot
