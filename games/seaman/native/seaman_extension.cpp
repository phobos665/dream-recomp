// Seaman's own native code (runtime/boot/game_extension.h). Nothing here applies to any other
// title, and everything that changes the game sits behind a switch on the F5 screen.
//
// Addresses are for Seaman (USA), MK-51048 V1.001, the dump games/seaman/seaman.toml describes.
#include <algorithm>
#include <cstdint>
#include <cstring>

#include "game_extension.h"

#ifdef DREAM_WITH_RENDERER
#include "dream/render/vk/renderer.h"
#endif

namespace {

// ---- The hand ----------------------------------------------------------------------------------
//
// The tank's pointer, the hand, is one object in RAM. Found by running the same session three times
// with the stick still, held right for 60 frames and for 120, and keeping what moved with it; then
// a write watch named the code (games/seaman/README.md has the steps).
//
//   +0x12C  float  X, in screen pixels
//   +0x130  float  Y
//   +0x13C  float  X velocity, which the stick sets and the move code adds to X
//   +0x140  float  Y velocity
//   +0x188  u32    state; 6 is hidden
//   +0x18C  u16    frames until the hand hides again; every move resets it to 120
//
// The game's move code (fn_0c1005a4 right, fn_0c10052c down, and their left and up twins) adds the
// velocity, clamps X to 25..615 and Y to 50..430, and, when the state is 6, first calls
// fn_0c0c51a0(hand, 0), which only sets the state to 0 and the timer to 120. Another routine copies
// X and Y into a second pair at +0x160 for drawing, so the position written here is the one the
// game draws and tests against.
//
// The object is not reached through any global pointer, so the address is fixed rather than
// looked up. Before writing, the object is checked for the screen bounds it holds (640 and 480 as
// floats), so a screen that has no hand there is left alone instead of written over.
constexpr std::uint32_t kHand = 0x0C2B4CC4;
constexpr std::uint32_t kX = kHand + 0x12C, kY = kHand + 0x130;
constexpr std::uint32_t kState = kHand + 0x188, kTimer = kHand + 0x18C;
constexpr std::uint32_t kBoundWidth = kHand + 0x108, kBoundHeight = kHand + 0x114;
constexpr std::uint32_t kHidden = 6, kVisibleFrames = 120;
constexpr float kMinX = 25, kMaxX = 615, kMinY = 50, kMaxY = 430;

std::uint32_t bits(float f) {
    std::uint32_t u;
    std::memcpy(&u, &f, sizeof u);
    return u;
}

bool hand_is_there(dream::mem::DcMemory& m) {
    return m.read32(kBoundWidth) == bits(640.0f) && m.read32(kBoundHeight) == bits(480.0f);
}

class Seaman final : public dream::boot::GameExtension {
public:
    std::vector<dream::boot::EnhancementInfo> enhancements() const override {
        return {{"pointer", "MOUSE OR TRACKPAD MOVES THE HAND",
                 "THE HAND FOLLOWS THE POINTER. LEFT BUTTON IS A, RIGHT IS B."}};
    }

    void set_enhancement(const std::string& key, bool on) override {
        if (key == "pointer")
            pointer_ = on;
    }

    bool hides_host_cursor() const override { return pointer_; }

#ifdef DREAM_WITH_RENDERER
    // The tank floor and rocks are two translucent passes over identical vertices, a faint teal
    // layer sent first and the gravel sent second, both with the GEQUAL depth comparison. The real
    // console shows the teal on top everywhere, so for this title an exact tie between two GEQUAL
    // triangles draws the later first, leaving the earlier on top. Inferred from reference frames
    // of the real game, not from documentation, which is why it lives here and not in the shared
    // renderer (docs/runtime-render.md).
    void configure_renderer(dream::render::vk::Renderer& renderer) override {
        constexpr std::uint32_t kGequal = 6;
        const auto depth_mode = [](std::uint32_t isp) { return (isp >> 29) & 7u; };
        renderer.translucent_tie = [depth_mode](const dream::render::Polygon& earlier,
                                                const dream::render::Polygon& later) {
            return depth_mode(earlier.isp) == kGequal && depth_mode(later.isp) == kGequal;
        };
    }
#endif

    // The pointer places the hand directly, as the game's own move code would place it, minus the
    // stick's speed limit. Only when the pointer has moved: a resting mouse leaves the stick in
    // charge, so either can be used at any moment.
    void vblank(dream::mem::DcMemory& m, const dream::boot::GuestPointer& p,
                dream::maple::ControllerState& pad) override {
        if (!pointer_ || !p.over)
            return;
        if (p.left)
            pad.buttons = static_cast<std::uint16_t>(pad.buttons & ~dream::maple::kA);
        if (p.right)
            pad.buttons = static_cast<std::uint16_t>(pad.buttons & ~dream::maple::kB);
        if (!p.moved || !hand_is_there(m))
            return;
        m.write32(kX, bits(std::clamp(p.x, kMinX, kMaxX)));
        m.write32(kY, bits(std::clamp(p.y, kMinY, kMaxY)));
        if (m.read32(kState) == kHidden)
            m.write32(kState, 0);
        m.write16(kTimer, kVisibleFrames);
    }

private:
    bool pointer_ = false;
};

}  // namespace

namespace dream::boot {

std::unique_ptr<GameExtension> make_game_extension() {
    return std::make_unique<Seaman>();
}

}  // namespace dream::boot
