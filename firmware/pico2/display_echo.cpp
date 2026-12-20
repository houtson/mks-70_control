#include "display_echo.hpp"

#include <algorithm>

#include "font.hpp"

namespace echo {

unsigned SysExStream::feed(uint8_t byte) {
    if (byte >= 0xf8) return 0; // Interleaved clock, active sensing, etc.
    if (byte == 0xf0) {
        bytes_[0] = byte;
        used_ = 1;
        return 0;
    }
    if (!used_) return 0;
    if (byte < 0x80 && used_ < bytes_.size()) {
        bytes_[used_++] = byte;
        return 0;
    }

    // Any other status or an overlength payload ends this attempt. R8 may
    // pause mid-frame for notes, so never discard a partial frame on time.
    const auto length = used_;
    reset();
    if (byte != 0xf7 || length >= bytes_.size()) return 0;
    bytes_[length] = byte;
    return length + 1;
}

bool decode(const uint8_t* bytes, unsigned length, Snapshot& destination) {
    if (length != 52 || bytes[51] != 0xf7) return false;
    for (unsigned i = 1; i < 51; ++i) {
        if (bytes[i] > 127) return false;
    }
    constexpr uint8_t prefix[] = {0xf0, 0x7d, 0x4d, 0x4b, 0x53, 1};
    if (!std::equal(std::begin(prefix), std::end(prefix), bytes) ||
        bytes[6] > 15 || bytes[7] != 1) return false;

    // Three pairs of flags per byte, except the final byte with two pairs.
    for (unsigned i = 40; i <= 50; ++i) {
        if (bytes[i] > (i == 50 ? 0x0f : 0x3f)) return false;
    }
    destination.channel = bytes[6] + 1;
    for (unsigned i = 0; i < destination.glyphs.size(); ++i) {
        destination.glyphs[i] = bytes[8 + i];
        destination.attributes[i] = (bytes[40 + i / 3] >> (2 * (i % 3))) & 3;
    }
    return true;
}

bool Snapshot::flashes() const {
    for (auto flags : attributes) {
        if (flags & 1) return true;
    }
    return false;
}

Snapshot waiting(bool midiSeen) {
    Snapshot screen;
    const char* text = midiSeen ? "     MKS-70     " "WAITING FOR ECHO"
                                : "     MKS-70     " "WAITING FOR MIDI";
    std::copy_n(text, screen.glyphs.size(), screen.glyphs.begin());
    return screen;
}

namespace {
void drawBitmap(ssd1309::Frame& frame, unsigned pos, uint8_t code, unsigned shift, unsigned stroke) {
    const auto& columns = font::glyph(code);
    for (unsigned x = 0; x < columns.size(); ++x) {
        // Double each scan line for both weights.
        uint16_t bits = 0;
        for (unsigned y = 0; y < 7; ++y) {
            if (columns[x] & (1u << y)) bits |= 3u << (2 * y + shift);
        }
        for (unsigned dx = 0; dx < stroke; ++dx) {
            frame[pos + x + dx] |= bits & 0xff;
            frame[pos + x + dx + ssd1309::width] |= bits >> 8;
        }
    }
}

bool isToneEdit(const Snapshot& screen) {
    // The r8 edit header places TONE-A or TONE-B after the Patch ID.
    const auto& g = screen.glyphs;
    return std::equal(g.begin() + 5, g.begin() + 10, "TONE-") &&
           (g[10] == 'A' || g[10] == 'B') && g[11] == ' ';
}

bool isPatchSummary(const Snapshot& screen) {
    // Menus and Tone edit screens also begin with the patch identifier.
    // The summary has two right-aligned Tone numbers in cells 26–27 and 30–31.
    const auto& g = screen.glyphs;
    const auto slot = font::ascii(g[3]);
    auto digit = [](uint8_t c) {
        const auto ch = font::ascii(c);
        return ch >= '0' && ch <= '9';
    };
    auto tone = [&](unsigned i) { return (g[i] == ' ' || digit(g[i])) && digit(g[i + 1]); };
    return (g[0] == 'I' || g[0] == 'C') && g[1] == '-' && g[2] >= 'A' && g[2] <= 'H' &&
           slot >= '1' && slot <= '8' && g[4] == ' ' &&
           tone(26) && g[28] == ' ' && g[29] == ' ' && tone(30);
}

bool drawPatch(const Snapshot& screen, bool flashVisible, ssd1309::Frame& frame) {
    constexpr unsigned width = ssd1309::width;
    // Trim rack padding before applying blink, so flashing never shifts the name.
    unsigned first = 5, end = 26;
    while (first < end && screen.glyphs[first] == ' ') ++first;
    while (end > first && screen.glyphs[end - 1] == ' ') --end;
    const unsigned length = end - first;
    if (length > 18) return false; // Unrecognised layout, mirror all 32 cells.

    constexpr unsigned top = width, bottom = 5 * width;
    auto cell = [&](unsigned i, unsigned row, unsigned x) {
        const auto flags = screen.attributes[i];
        if (flashVisible || !(flags & 1))
            drawGlyph(frame, row + x, screen.glyphs[i], 2);
        if (!(flags & 2)) return;
        if (i == 27 || i == 31) {
            // 3 x 3 Tone dot at y=54, spanning two display pages.
            for (unsigned dx = 8; dx < 11; ++dx) {
                frame[row + width + x + dx] |= 0xc0;
                frame[row + 2 * width + x + dx] |= 0x01;
            }
        } else {
            // Other rack dots sit just below the glyph, clear of the next cell.
            frame[row + 2 * width + x + 4] |= 0x06;
            frame[row + 2 * width + x + 5] |= 0x06;
        }
    };

    if (length) {
        const unsigned pitch = length <= 16 ? 8 : 7;
        const unsigned ink = (length - 1) * pitch + 5;
        const unsigned start = (width - ink + 1) / 2;
        for (unsigned i = 0; i < length; ++i) cell(first + i, top, start + i * pitch);
    }

    for (unsigned i = 0; i < 4; ++i) cell(i, bottom, 4 + 8 * i);
    auto tone = [&](char label, unsigned x, unsigned index) {
        drawGlyph(frame, bottom + x, label, 2);
        cell(index, bottom, x + 13);
        cell(index + 1, bottom, x + 21);
    };
    tone('B', 49, 26);
    tone('A', 93, 30);
    return true;
}
} // namespace

void drawGlyph(ssd1309::Frame& frame, unsigned pos, uint8_t code, unsigned shift) {
    drawBitmap(frame, pos, code, shift, 1);
}

void render(const Snapshot& screen, bool flashVisible, ssd1309::Frame& frame) {
    frame.fill(0);
    if (isPatchSummary(screen) && drawPatch(screen, flashVisible, frame)) return;
    const bool toneEdit = isToneEdit(screen);
    for (unsigned i = 0; i < screen.glyphs.size(); ++i) {
        // One 8 x 16 cell, centred vertically within its 32-pixel row.
        const unsigned pos = (1 + 4 * (i / 16)) * ssd1309::width + 8 * (i % 16);
        const auto flags = screen.attributes[i];
        if (flashVisible || !(flags & 1)) {
            if (toneEdit) drawGlyph(frame, pos, screen.glyphs[i]);
            else drawBitmap(frame, pos, screen.glyphs[i], 0, 2);
        }
        // The selection dot has its own segment, even on spaces or cell 31.
        if (flags & 2) {
            frame[pos + 6 + ssd1309::width] = 0xe0;
            frame[pos + 7 + ssd1309::width] = 0xe0;
        }
    }
}

} // namespace echo
