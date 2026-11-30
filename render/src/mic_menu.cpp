#include "dream/render/mic_menu.h"

#include <algorithm>
#include <cstdint>
#include <sstream>

#include "dream/render/input_menu.h"  // the palette, shared so both screens are one family
#include "dream/render/overlay.h"

namespace dream::render {

// ---- MicChoice --------------------------------------------------------------------------------

std::string MicChoice::to_text() const {
    std::ostringstream o;
    o << "# dream-recomp microphone. Rewritten whenever it changes on the F2 screen.\n"
      << "version = 1\n";
    switch (mode) {
        case Mode::Default:
            o << "mode = default\n";
            break;
        case Mode::Device:
            o << "mode = device\n" << "device = " << device << "\n";
            break;
        case Mode::Silent:
            o << "mode = silent\n";
            break;
    }
    return o.str();
}

MicChoice MicChoice::from_text(const std::string& text) {
    std::string mode, device;
    std::istringstream in(text);
    std::string line;
    auto trim = [](std::string s) {
        const auto b = s.find_first_not_of(" \t\r");
        const auto e = s.find_last_not_of(" \t\r");
        return b == std::string::npos ? std::string() : s.substr(b, e - b + 1);
    };
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        if (key == "mode")
            mode = value;
        else if (key == "device")
            device = value;
    }
    MicChoice c;
    if (mode == "silent")
        c.mode = Mode::Silent;
    else if (mode == "device" && !device.empty()) {
        c.mode = Mode::Device;
        c.device = device;
    }
    return c;
}

// ---- MicMenu ----------------------------------------------------------------------------------

int MicMenu::row_count() const {
    return attached_ ? static_cast<int>(devices_.size()) + 3 : 1;
}

MicChoice MicMenu::choice_at(int row) const {
    MicChoice c;
    const int n = static_cast<int>(devices_.size());
    if (row >= 1 && row <= n) {
        c.mode = MicChoice::Mode::Device;
        c.device = devices_[static_cast<std::size_t>(row - 1)];
    } else if (row == n + 1) {
        c.mode = MicChoice::Mode::Silent;
    }
    return c;
}

void MicMenu::open(std::vector<std::string> devices, const MicChoice& current, bool attached) {
    devices_ = std::move(devices);
    current_ = chosen_ = current;
    attached_ = attached;
    open_ = true;
    row_ = 0;
    if (!attached_)
        return;
    // Start on what is in use. A saved device that is not plugged in now has no row; the cursor
    // then starts on the default, which is where the microphone fell back to.
    for (int r = 0; r < close_row(); ++r)
        if (choice_at(r) == current) {
            row_ = r;
            break;
        }
}

void MicMenu::move(int delta) {
    const int n = row_count();
    row_ = (row_ + delta % n + n) % n;
}

MicMenu::Action MicMenu::activate() {
    if (row_ == close_row())
        return Action::Close;
    const MicChoice c = choice_at(row_);
    if (c == current_)
        return Action::None;
    chosen_ = c;
    return Action::Choose;
}

std::string displayable(const std::string& name, std::size_t max_chars) {
    std::string out;
    for (const char ch : name) {
        const auto u = static_cast<unsigned char>(ch);
        if (u >= 0x20 && u < 0x7F)
            out.push_back(ch);
    }
    // Stripping a symbol can leave two spaces where it sat.
    std::string squeezed;
    for (const char ch : out)
        if (!(ch == ' ' && !squeezed.empty() && squeezed.back() == ' '))
            squeezed.push_back(ch);
    if (max_chars >= 3 && squeezed.size() > max_chars)
        squeezed = squeezed.substr(0, max_chars - 2) + "..";
    return squeezed;
}

void MicMenu::draw(std::uint32_t* rgba, unsigned pitch, unsigned width, unsigned height,
                   float level, const std::string& status) const {
    if (!open_ || !rgba || width == 0 || height == 0)
        return;
    const int w = static_cast<int>(width), h = static_cast<int>(height);
    // Proportional to the frame, as on the binding screen, so --scale changes nothing.
    const unsigned s = std::max(1u, width / 320u);
    const int line = static_cast<int>(text_height(s)) + static_cast<int>(s);
    const int pad = static_cast<int>(s) * 6;

    fill_rect(rgba, pitch, width, height, 0, 0, w, h, kUiShade);

    const int card_w = std::min(w - pad * 2, static_cast<int>(s) * 280);
    const int body_rows = row_count() + (attached_ ? 4 : 3);
    const int card_h = std::min(h - pad * 2, line * (body_rows + 3) + pad * 2);
    const int cx = (w - card_w) / 2, cy = (h - card_h) / 2;
    fill_rect(rgba, pitch, width, height, cx, cy, card_w, card_h, kUiWhite);

    const int banner_h = line + pad;
    fill_rect(rgba, pitch, width, height, cx, cy, card_w, banner_h, kUiOrange);
    const int mark = banner_h / 3;
    fill_rect(rgba, pitch, width, height, cx + pad, cy + (banner_h - mark) / 2, mark, mark,
              kUiWhite);
    draw_text(rgba, pitch, width, height, cx + pad + mark + pad, cy + pad / 2, "MICROPHONE",
              TextStyle{kUiWhite, 0, s});

    const int left = cx + pad;
    const int right = cx + card_w - pad;
    int y = cy + banner_h + pad;
    const unsigned cell = kCellWidth * s;
    const std::size_t max_chars =
        static_cast<std::size_t>(std::max(4, (right - left) / static_cast<int>(cell)));

    // A row, as on the binding screen: the cursor is the full-width orange bar, and the device in
    // use says so in the value column on the right, so the cursor and the current choice read as
    // two things. In words, because the font has letters and digits and no symbols.
    static constexpr const char* kInUse = "IN USE";
    const std::size_t tag_chars = std::char_traits<char>::length(kInUse) + 1;
    auto row = [&](int index, const std::string& name, bool in_use) {
        const bool sel = index == row_;
        if (sel)
            fill_rect(rgba, pitch, width, height, left - static_cast<int>(s) * 2,
                      y - static_cast<int>(s), right - left + static_cast<int>(s) * 4, line,
                      kUiOrange);
        const TextStyle t{sel ? kUiWhite : kUiInk, 0, s};
        draw_text(rgba, pitch, width, height, left, y,
                  displayable(name, max_chars > tag_chars ? max_chars - tag_chars : max_chars), t);
        if (in_use)
            draw_text(rgba, pitch, width, height, right - static_cast<int>(text_width(kInUse, s)),
                      y, kInUse, t);
        y += line;
    };

    if (!attached_) {
        const TextStyle t{kUiInk, 0, s};
        draw_text(rgba, pitch, width, height, left, y, "NO MICROPHONE IN THIS RUN.", t);
        y += line;
        draw_text(rgba, pitch, width, height, left, y, "START WITH --MIC TO PLUG ONE IN.", t);
        y += line * 2;
        row(close_row(), "CLOSE", false);
    } else {
        for (int r = 0; r < close_row(); ++r) {
            const MicChoice c = choice_at(r);
            const std::string name = c.mode == MicChoice::Mode::Default  ? "DEFAULT DEVICE"
                                     : c.mode == MicChoice::Mode::Silent ? "SILENT"
                                                                         : c.device;
            row(r, name, c == current_);
        }
        y += static_cast<int>(s) * 2;
        fill_rect(rgba, pitch, width, height, left, y, right - left, static_cast<int>(s), kUiGrey);
        y += static_cast<int>(s) * 3;

        // The meter: what the game was last sent, so a player can see the right device is live
        // before trusting it with a conversation.
        const TextStyle t{kUiInk, 0, s};
        draw_text(rgba, pitch, width, height, left, y, "LEVEL", t);
        const int bar_x = left + static_cast<int>(text_width("LEVEL ", s));
        const int bar_w = right - bar_x;
        const int bar_h = static_cast<int>(text_height(s));
        fill_rect(rgba, pitch, width, height, bar_x, y, bar_w, bar_h, kUiGrey);
        const float l = std::clamp(level, 0.0f, 1.0f);
        fill_rect(rgba, pitch, width, height, bar_x, y,
                  static_cast<int>(static_cast<float>(bar_w) * l), bar_h, kUiOrange);
        y += line;
        draw_text(rgba, pitch, width, height, left, y, displayable(status, max_chars),
                  TextStyle{kUiGrey, 0, s});
        y += line * 2;
        row(close_row(), "CLOSE", false);
    }

    const char* help =
        attached_ ? "ARROWS MOVE, RETURN CHOOSES, ESCAPE CLOSES" : "RETURN OR ESCAPE CLOSES";
    draw_text(rgba, pitch, width, height, left, cy + card_h - line, help, TextStyle{kUiGrey, 0, s});
}

}  // namespace dream::render
