// See mic.h.
#include <algorithm>
#include <cctype>
#include <cstdlib>

#include "dream/audio/mic.h"

#include <SDL3/SDL.h>

namespace dream::audio {
namespace {

bool init_audio(std::string& error) {
    // Counted per subsystem, so this is safe alongside the playback sink and the window.
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        error = std::string("SDL_InitSubSystem(audio): ") + SDL_GetError();
        return false;
    }
    return true;
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return s;
}

}  // namespace

Mic::~Mic() {
    close_stream();
}

std::vector<std::string> Mic::devices(std::string& error) {
    std::vector<std::string> out;
    if (!init_audio(error))
        return out;
    int count = 0;
    SDL_AudioDeviceID* ids = SDL_GetAudioRecordingDevices(&count);
    if (!ids) {
        error = std::string("SDL_GetAudioRecordingDevices: ") + SDL_GetError();
        return out;
    }
    for (int i = 0; i < count; ++i) {
        const char* name = SDL_GetAudioDeviceName(ids[i]);
        out.emplace_back(name ? name : "(unnamed)");
    }
    SDL_free(ids);
    return out;
}

bool Mic::choose(const std::string& name) {
    if (!init_audio(error_))
        return false;
    if (name.empty()) {
        device_ = SDL_AUDIO_DEVICE_DEFAULT_RECORDING;
        device_name_ = "the default recording device";
        if (sampling_)
            open_stream();
        return true;
    }
    int count = 0;
    SDL_AudioDeviceID* ids = SDL_GetAudioRecordingDevices(&count);
    if (!ids) {
        error_ = std::string("SDL_GetAudioRecordingDevices: ") + SDL_GetError();
        return false;
    }
    const std::string want = lower(name);
    bool found = false;
    for (int i = 0; i < count && !found; ++i) {
        const char* n = SDL_GetAudioDeviceName(ids[i]);
        if (n && lower(n).find(want) != std::string::npos) {
            device_ = ids[i];
            device_name_ = n;
            found = true;
        }
    }
    SDL_free(ids);
    if (!found) {
        error_ = "no recording device matches \"" + name + "\" (--list-mics shows them)";
        return false;
    }
    if (sampling_)
        open_stream();
    return true;
}

void Mic::choose_silence() {
    close_stream();
    device_ = 0;
    device_name_ = "silence";
}

void Mic::start(bool eight_khz) {
    sampling_ = true;
    eight_khz_ = eight_khz;
    open_stream();
}

void Mic::stop() {
    sampling_ = false;
    close_stream();
}

void Mic::open_stream() {
    close_stream();
    if (device_ == 0)
        return;  // nothing chosen: silence
    error_.clear();
    SDL_AudioSpec spec{};
    spec.format = SDL_AUDIO_S16;
    spec.channels = 1;
    spec.freq = eight_khz_ ? 8000 : 11025;
    // The spec is the format this side reads; SDL converts from the device's own.
    stream_ = SDL_OpenAudioDeviceStream(device_, &spec, nullptr, nullptr);
    if (!stream_) {
        error_ = std::string("SDL_OpenAudioDeviceStream: ") + SDL_GetError();
        return;
    }
    if (!SDL_ResumeAudioStreamDevice(stream_)) {
        error_ = std::string("SDL_ResumeAudioStreamDevice: ") + SDL_GetError();
        close_stream();
        return;
    }
    ++opens;
}

void Mic::close_stream() {
    if (stream_) {
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
    }
    level_ = 0.0f;
}

unsigned Mic::read(std::int16_t* out, unsigned max) {
    if (!stream_ || max == 0)
        return 0;
    int available = SDL_GetAudioStreamAvailable(stream_);
    if (available <= 0)
        return 0;
    unsigned samples = static_cast<unsigned>(available) / 2u;
    // Behind: throw the oldest away so what the game hears is what was said just now.
    if (samples > high_water) {
        const unsigned excess = samples - high_water;
        scratch_.resize(excess);
        const int got = SDL_GetAudioStreamData(stream_, scratch_.data(),
                                               static_cast<int>(excess * sizeof(std::int16_t)));
        if (got > 0) {
            trimmed += static_cast<unsigned>(got) / 2u;
            samples -= static_cast<unsigned>(got) / 2u;
        }
    }
    const unsigned want = std::min(samples, max);
    const int got =
        SDL_GetAudioStreamData(stream_, out, static_cast<int>(want * sizeof(std::int16_t)));
    if (got <= 0)
        return 0;
    const unsigned n = static_cast<unsigned>(got) / 2u;
    captured += n;
    int peak = 0;
    for (unsigned i = 0; i < n; ++i) peak = std::max(peak, std::abs(static_cast<int>(out[i])));
    // The game polls about 46 times a second, so 0.9 a poll falls away in about a second.
    level_ = std::max(static_cast<float>(peak) / 32768.0f, level_ * 0.9f);
    return n;
}

}  // namespace dream::audio
