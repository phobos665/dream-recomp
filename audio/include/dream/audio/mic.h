// Microphone capture through SDL3, for the Dreamcast microphone (dream::maple::Microphone).
//
// The guest's microphone hands its game mono 16-bit samples at 11.025 kHz, or 8 kHz when the game
// asks for that, and the game decides when sampling runs. SDL converts whatever the host device
// produces into that format, so this class only opens a recording device when sampling starts,
// closes it when it stops, and hands out what has arrived since the last poll.
//
// Capture runs on the host's real clock and the game drains it on the guest's virtual one. As with
// playback (sink.h) this is a queue, not a resampler: the launcher paces the guest to the wall
// clock in windowed mode, so the two agree to within a frame's jitter. A queue that still grows is
// trimmed to its newest samples, so the game hears what was said just now rather than falling
// further and further behind; the trimmed count is reported.
//
// Deliberately independent of dream::runtime: the launcher adapts it to maple::MicSource.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct SDL_AudioStream;

namespace dream::audio {

class Mic {
public:
    Mic() = default;
    ~Mic();
    Mic(const Mic&) = delete;
    Mic& operator=(const Mic&) = delete;

    // The names of the host's recording devices, in SDL's order. Empty with `error` set when the
    // audio subsystem is unavailable.
    static std::vector<std::string> devices(std::string& error);

    // Chooses the device sampling will open: the first whose name contains `name`, ignoring case,
    // or the system default when `name` is empty. False with error() set when nothing matches,
    // and the previous choice stands. Choosing is separate from opening, so a bad name is reported
    // before the game starts; while the game is sampling, the new device is opened at once.
    bool choose(const std::string& name);
    // Hear nothing, while the guest still sees a working microphone.
    void choose_silence();
    bool silent() const noexcept { return device_ == 0; }
    const std::string& device_name() const noexcept { return device_name_; }

    // Called when the game switches sampling on and off. start() opens the device; a failure is
    // remembered in error() and the microphone then hears silence rather than stopping the run.
    void start(bool eight_khz);
    void stop();
    bool capturing() const noexcept { return stream_ != nullptr; }

    // Up to `max` samples captured since the last call.
    unsigned read(std::int16_t* out, unsigned max);

    // The recent peak of what read() handed out, 0 to 1, falling away over about a second. For a
    // meter: it answers "is the game hearing me" rather than measuring anything.
    float level() const noexcept { return level_; }

    // The most the queue may hold before its oldest samples are trimmed: a quarter of a second at
    // 11.025 kHz.
    unsigned high_water = 2756;

    std::uint64_t captured = 0, trimmed = 0, opens = 0;
    const std::string& error() const noexcept { return error_; }

private:
    void open_stream();
    void close_stream();

    SDL_AudioStream* stream_ = nullptr;
    bool sampling_ = false, eight_khz_ = false;  // what the game last asked for
    float level_ = 0.0f;
    std::uint32_t device_ = 0;  // SDL_AudioDeviceID; 0 until choose() succeeds
    std::string device_name_;
    std::string error_;
    std::vector<std::int16_t> scratch_;
};

}  // namespace dream::audio
