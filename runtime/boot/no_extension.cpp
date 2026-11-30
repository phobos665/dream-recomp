// The extension of a title that has no native code of its own (game_extension.h): it does nothing.
#include "game_extension.h"

namespace dream::boot {

std::unique_ptr<GameExtension> make_game_extension() {
    return std::make_unique<GameExtension>();
}

}  // namespace dream::boot
