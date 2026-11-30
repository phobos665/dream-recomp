#include "dream/render/enhancement_menu.h"

#include <algorithm>
#include <sstream>

#include "dream/render/input_menu.h"  // the palette, shared so the screens are one family
#include "dream/render/mic_menu.h"    // displayable()
#include "dream/render/overlay.h"

namespace dream::render {

std::string enhancements_to_text(const std::vector<Enhancement>& items) {
    std::ostringstream o;
    o << "# dream-recomp enhancements for one title. Rewritten whenever one changes on the F5 "
         "screen.\n"
      << "version = 1\n";
    for (const Enhancement& e : items) o << e.key << " = " << (e.on ? "on" : "off") << "\n";
    return o.str();
}

void enhancements_from_text(const std::string& text, std::vector<Enhancement>& items) {
    auto trim = [](std::string s) {
        const auto b = s.find_first_not_of(" \t\r");
        const auto e = s.find_last_not_of(" \t\r");
        return b == std::string::npos ? std::string() : s.substr(b, e - b + 1);
    };
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        if (value != "on" && value != "off")
            continue;
        for (Enhancement& e : items)
            if (e.key == key)
                e.on = value == "on";
    }
}

void EnhancementMenu::open(std::string title, std::vector<Enhancement> items) {
    title_ = std::move(title);
    items_ = std::move(items);
    open_ = true;
    row_ = 0;
    toggled_ = -1;
}

void EnhancementMenu::move(int delta) {
    const int n = row_count();
    row_ = (row_ + delta % n + n) % n;
}

EnhancementMenu::Action EnhancementMenu::activate() {
    if (row_ == close_row())
        return Action::Close;
    Enhancement& e = items_[static_cast<std::size_t>(row_)];
    e.on = !e.on;
    toggled_ = row_;
    return Action::Toggled;
}

void EnhancementMenu::draw(std::uint32_t* rgba, unsigned pitch, unsigned width,
                           unsigned height) const {
    if (!open_ || !rgba || width == 0 || height == 0)
        return;
    const int w = static_cast<int>(width), h = static_cast<int>(height);
    const unsigned s = std::max(1u, width / 320u);  // proportional, as on the other screens
    const int line = static_cast<int>(text_height(s)) + static_cast<int>(s);
    const int pad = static_cast<int>(s) * 6;

    fill_rect(rgba, pitch, width, height, 0, 0, w, h, kUiShade);

    const int card_w = std::min(w - pad * 2, static_cast<int>(s) * 280);
    const int body_rows = row_count() + 5;
    const int card_h = std::min(h - pad * 2, line * (body_rows + 2) + pad * 2);
    const int cx = (w - card_w) / 2, cy = (h - card_h) / 2;
    fill_rect(rgba, pitch, width, height, cx, cy, card_w, card_h, kUiWhite);

    const int banner_h = line + pad;
    fill_rect(rgba, pitch, width, height, cx, cy, card_w, banner_h, kUiOrange);
    const int mark = banner_h / 3;
    fill_rect(rgba, pitch, width, height, cx + pad, cy + (banner_h - mark) / 2, mark, mark,
              kUiWhite);
    const int left = cx + pad;
    const int right = cx + card_w - pad;
    const unsigned cell = kCellWidth * s;
    const std::size_t max_chars =
        static_cast<std::size_t>(std::max(4, (right - left) / static_cast<int>(cell)));
    const int title_x = cx + pad + mark + pad;
    const std::size_t title_chars =
        static_cast<std::size_t>(std::max(4, (right - title_x) / static_cast<int>(cell)));
    draw_text(rgba, pitch, width, height, title_x, cy + pad / 2,
              displayable("ENHANCEMENTS: " + title_, title_chars), TextStyle{kUiWhite, 0, s});

    int y = cy + banner_h + pad;
    // The cursor is the full-width orange bar and the state is the value column, as on the other
    // screens, so where the cursor is and what is switched on read as two things.
    auto row = [&](int index, const std::string& name, const char* value) {
        const bool sel = index == row_;
        if (sel)
            fill_rect(rgba, pitch, width, height, left - static_cast<int>(s) * 2,
                      y - static_cast<int>(s), right - left + static_cast<int>(s) * 4, line,
                      kUiOrange);
        const TextStyle t{sel ? kUiWhite : kUiInk, 0, s};
        draw_text(rgba, pitch, width, height, left, y,
                  displayable(name, max_chars > 5 ? max_chars - 5 : max_chars), t);
        if (value)
            draw_text(rgba, pitch, width, height, right - static_cast<int>(text_width(value, s)), y,
                      value, t);
        y += line;
    };

    if (items_.empty()) {
        draw_text(rgba, pitch, width, height, left, y, "THIS GAME HAS NO ENHANCEMENTS.",
                  TextStyle{kUiInk, 0, s});
        y += line * 2;
    }
    for (int r = 0; r < close_row(); ++r) {
        const Enhancement& e = items_[static_cast<std::size_t>(r)];
        row(r, e.label, e.on ? "ON" : "OFF");
    }
    if (!items_.empty()) {
        y += static_cast<int>(s) * 2;
        fill_rect(rgba, pitch, width, height, left, y, right - left, static_cast<int>(s), kUiGrey);
        y += static_cast<int>(s) * 3;
        // What the selected switch does, or how to leave when the cursor is on close.
        const std::string note = row_ < close_row()
                                     ? items_[static_cast<std::size_t>(row_)].note
                                     : std::string("CHANGES ARE SAVED AS YOU MAKE THEM.");
        draw_text(rgba, pitch, width, height, left, y, displayable(note, max_chars),
                  TextStyle{kUiGrey, 0, s});
        y += line * 2;
    }
    row(close_row(), "CLOSE", nullptr);

    draw_text(rgba, pitch, width, height, left, cy + card_h - line,
              "ARROWS MOVE, RETURN SWITCHES, ESCAPE CLOSES", TextStyle{kUiGrey, 0, s});
}

}  // namespace dream::render
