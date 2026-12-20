#include "display_echo.hpp"
#include "font.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>

using echo::Receiver;
using echo::Snapshot;
using ssd1309::Frame;

namespace {

// Physical channel 3 capture d955d393a5eb from docs/display-captures.jsonl.
constexpr std::array<uint8_t, 52> patch = {
    0xf0, 0x7d, 'M', 'K', 'S', 1, 2, 1,
    'I','-','A','2',' ',' ',' ','B','A','C','K','/','F','O','R','T',
    'H',' ','C','H','A','S','E',' ',' ',' ',4,1,' ',' ',4,9,
    0,0,0,0,0,0,0,0,0,0,8,0xf7
};

void testStream() {
    Receiver receiver;
    Snapshot screen;
    for (unsigned i = 0; i < patch.size(); ++i) {
        assert(!receiver.feed(0xf8, screen));
        assert(!receiver.feed(0xfe, screen));
        assert(receiver.feed(patch[i], screen) == (i == 51));
    }
    assert(screen.channel == 3 && !screen.flashes());
    assert(std::equal(screen.glyphs.begin(), screen.glyphs.end(), patch.begin() + 8));
    assert(screen.attributes[31] == 2 && screen.attributes[27] == 0);
    auto moved = patch;
    moved[49] = 2;
    moved[50] = 0;
    for (auto b : moved) assert(receiver.feed(b, screen) == (b == 0xf7));
    assert(screen.attributes[31] == 0 && screen.attributes[27] == 2);

    auto reject = [&](uint8_t byte) {
        assert(!receiver.feed(byte, screen));
        assert(screen.channel == 3 && screen.attributes[27] == 2);
        assert(std::equal(screen.glyphs.begin(), screen.glyphs.end(), patch.begin() + 8));
    };
    for (unsigned index : {1, 2, 3, 4, 5, 6, 7, 39, 40, 49, 50}) {
        auto invalid = patch;
        invalid[index] = index == 39 ? 0x90 : 0x7f;
        for (auto b : invalid) reject(b);
    }
    for (unsigned i = 0; i < 17; ++i) reject(patch[i]);
    reject(0xf7);
    for (unsigned i = 0; i < 51; ++i) reject(patch[i]);
    for (unsigned i = 0; i < 10000; ++i) reject(0);
    reject(0xf7);
    for (unsigned i = 0; i < 51; ++i) reject(patch[i]);
    receiver.reset(); // UART receive error
    reject(0xf7);
    reject(0xf0);
    reject(0x41);
    for (auto b : patch) assert(receiver.feed(b, screen) == (b == 0xf7));
    assert(screen.attributes[31] == 2);
}

void testPatchSummary() {
    Snapshot screen;
    assert(echo::decode(patch.data(), patch.size(), screen));
    Frame frame, hidden;
    echo::render(screen, true, frame);
    auto lit = [](const Frame& f, unsigned x, unsigned y) {
        return bool(f[(y / 8) * 128 + x] & (1u << (y % 8)));
    };
    // One pixel per source column, two pixels per source row.
    auto glyph = [&](unsigned x, unsigned y, char c) {
        const auto& columns = echo::font::glyph(c);
        for (unsigned dx = 0; dx < 5; ++dx) {
            for (unsigned dy = 0; dy < 14; ++dy)
                assert(lit(frame, x + dx, y + dy) == bool(columns[dx] & (1u << (dy / 2))));
        }
    };
    glyph(2, 10, 'B');
    glyph(122, 10, 'E');
    glyph(4, 42, 'I');
    glyph(28, 42, '2');
    glyph(49, 42, 'B');
    glyph(70, 42, '1');
    glyph(93, 42, 'A');
    glyph(114, 42, '9');
    for (unsigned x = 0; x < 3; ++x)
        for (unsigned y = 54; y <= 56; ++y) {
            assert(lit(frame, 122 + x, y));
            assert(!lit(frame, 78 + x, y));
        }

    for (unsigned i : {26, 27, 30, 31}) screen.glyphs[i] += '0';
    echo::render(screen, true, hidden);
    assert(hidden == frame);

    // Blinking the first letter must not change the positions of its neighbours.
    screen.attributes[7] = 1;
    screen.attributes[31] = 3;
    echo::render(screen, false, hidden);
    assert(lit(hidden, 122, 56));
    for (unsigned x = 2; x < 7; ++x)
        frame[128 + x] = frame[256 + x] = 0;
    for (unsigned x = 114; x < 119; ++x)
        frame[5 * 128 + x] = frame[6 * 128 + x] = 0;
    assert(hidden == frame);

    // Exercise both sides of the pitch change and the empty name case.
    screen.attributes.fill(0);
    screen.attributes[27] = 3;
    screen.glyphs[0] = 'C';
    screen.glyphs[26] = screen.glyphs[30] = ' ';
    for (unsigned n = 0; n <= 18; ++n) {
        std::fill_n(screen.glyphs.begin() + 7, 18, ' ');
        std::fill_n(screen.glyphs.begin() + 7, n, 'X');
        echo::render(screen, false, frame);
        if (n) {
            const unsigned pitch = n <= 16 ? 8 : 7;
            const unsigned start = (124 - (n - 1) * pitch) / 2;
            for (unsigned i = 0; i < n; ++i) glyph(start + i * pitch, 10, 'X');
        } else {
            assert(std::all_of(frame.begin(), frame.begin() + 512, [](uint8_t b) { return !b; }));
        }
        assert(lit(frame, 78, 56) && !lit(frame, 122, 56));
        glyph(70, 42, ' ');
        glyph(114, 42, '9');
    }

    // Tone edits keep two 16-character rows in the same light weight as the Patch.
    constexpr char edit[] = "I-D4 TONE-A 78  51 HPF FREQ    2";
    std::copy_n(edit, 32, screen.glyphs.begin());
    screen.attributes.fill(0);
    for (char tone : {'A', 'B'}) {
        screen.glyphs[10] = tone;
        screen.attributes[31] = 3;
        echo::render(screen, true, frame);
        glyph(0, 8, 'I');
        glyph(80, 8, tone);
        glyph(0, 40, '5');
        glyph(120, 40, '2');
        echo::render(screen, false, frame);
        glyph(120, 40, ' ');
        assert(lit(frame, 127, 55));
    }
}

void testPixels() {
    Frame visible, hidden;
    Snapshot screen;
    screen.glyphs.fill(' ');
    screen.glyphs[0] = 'X';
    screen.glyphs[31] = '9';
    screen.attributes[0] = 1;
    screen.attributes[31] = 3;
    assert(screen.flashes());
    echo::render(screen, true, visible);
    echo::render(screen, false, hidden);
    assert(visible[128] && visible[5 * 128 + 120]);
    Frame dotOnly{};
    dotOnly[6 * 128 + 126] = dotOnly[6 * 128 + 127] = 0xe0;
    assert(hidden == dotOnly);
    screen.glyphs[31] = 9;
    echo::render(screen, true, hidden);
    assert(visible == hidden);
    screen.glyphs[31] = ' ';
    screen.attributes[31] = 2;
    echo::render(screen, false, hidden);
    assert(hidden == dotOnly);

    for (unsigned i = 0; i < 128; ++i) {
        screen.glyphs.fill(i);
        screen.attributes.fill(0);
        echo::render(screen, true, visible);
        assert((visible == Frame{}) == (i == ' '));
        if (i < 10) {
            screen.glyphs.fill('0' + i);
            echo::render(screen, false, hidden);
            assert(visible == hidden);
        }
    }
    echo::render(echo::waiting(false), true, visible);
    echo::render(echo::waiting(true), true, hidden);
    assert(visible != hidden);
}

} // namespace

int main() {
    testStream();
    testPatchSummary();
    testPixels();
    std::puts("PASS: Pico display MIDI stream, attributes and SSD1309 pixels");
}
