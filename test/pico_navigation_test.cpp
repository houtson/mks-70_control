#include "navigation.hpp"
#include "breadboard.hpp"
#include "extra_display.hpp"
#include "name_store.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>

using namespace bench;
using namespace mks70;
using Page = Navigation::Page;

namespace {
constexpr uint16_t raw(int value) { return value * 32 + 16; }
struct Rig {
    VcfPanel panel{bindings::breadboard};
    Navigation nav{panel};
    VcfPanel::Readings pots{raw(30),raw(40),raw(50)};
    ssd1309::Frame oled{};
    uint32_t now = 0;
    NavigationFrame command{};
    unsigned commands = 0;

    Rig() { tick(); }
    void tick(int steps = 0, bool push = false, int buttons = 0, unsigned ms = 40) {
        now += ms;
        const auto f = nav.scan(pots, buttons, push, steps, now);
        if (f.length) { command = f; ++commands; }
        nav.paint(now, oled);
    }
    void turn(int steps) { tick(steps); }
    void tap(int button = 0) {
        for (int i = 0; i < 2; ++i) tick(0, !button, button);
        tick(); tick();
    }
    void back() { tap(2); }
    void page(Page p) { assert(nav.page() == p); }
    void enter(int item) { tap(); page(Page::Menu); turn(item); tap(); }
    void extra(int i) {
        enter(0); page(Page::Extras);
        turn(-100); turn(i); tap(); page(Page::Edit);
    }
    void quiet() { assert(!panel.prepare(now).count); assert(!commands); }
    void snapshot(Byte tone, Byte cutoff = 30, Byte hpf = 0, Byte addr = 0x26, Byte value = 0) {
        Byte data[67]{0xf0,0x41,0x35,2,0x24,0x20,tone};
        data[7+addr] = value;
        data[7+0x22] = cutoff;
        data[7+0x21] = hpf;
        data[66] = 0xf7;
        for (auto b : data) nav.receive(b, now);
    }
    void pgr(Byte tone, Byte slot) {
        const Byte data[]{0xf0,0x41,0x34,2,0x24,Byte(tone ? 0x20 : 0x30),Byte(tone ? tone : 1),slot,0,0xf7};
        for (auto b : data) nav.receive(b, now);
    }
    void identify(Byte part, Byte number, const char* name) {
        pgr(part, number);
        Byte data[67]{0xf0,0x41,0x35,2,0x24,Byte(part ? 0x20 : 0x30),Byte(part ? part : 1)};
        const int length = part ? 67 : 61;
        assert(std::strlen(name) <= (part ? 10 : 18));
        std::memcpy(data+7, name, std::strlen(name));
        data[length-1] = 0xf7;
        for (int i=0; i<length; ++i) nav.receive(data[i], now);
    }
    void display(int choice) {
        enter(7); page(Page::Setup); tap(); page(Page::Display);
        assert(nav.cursor() == int(nav.names.display));
        turn(choice - nav.cursor()); tap(); page(Page::Panel);
        assert(int(nav.names.display) == choice);
    }
    void move(int position) {
        pots[0] = raw(position);
        for (int i = 0; i < 70; ++i) tick(0,false,0,1);
    }
    void third(int position) {
        pots[2] = raw(position);
        for (int i = 0; i < 80; ++i) tick(0,false,0,1);
    }
    void edit(Byte addr, Byte a, int b = -1) {
        const auto& batch = panel.prepare(now);
        assert(batch.count == (b >= 0 ? 2 : 1));
        for (int i = 0; i < batch.count; ++i) {
            const auto expected = vecoven::edit(3, panel.target() == Target::B ? 2 : 1+i, addr, i ? b : a);
            assert(!std::memcmp(batch.messages[i],expected.bytes,10));
        }
        panel.sent(batch.count);
    }
};

void input() {
    Quadrature q;
    int count = 0;
    for (int i = 0; i < 50; ++i)
        for (int state : {2,3,2,0,2,0,1,3,1,3}) count += q.edge(state);
    assert(count == 50);
    for (int state : {1,0,2,3}) count += q.edge(state);
    assert(count == 49);
    for (int state : {2,0,2,3,0,3,1,3}) assert(!q.edge(state));
    Click button;
    assert(!button.update(true,0));
    assert(!button.update(false,20));
    assert(!button.update(false,40));
    assert(!button.update(true,41));
    assert(!button.update(false,43));
    assert(!button.update(true,45));
    assert(!button.update(true,60));
    assert(!button.update(true,1000));
    assert(!button.update(false,1010));
    assert(button.update(false,1025));
    assert(!button.update(false,1100));
    Rig r;
    r.enter(5); r.page(Page::Counter);
    r.turn(50); r.turn(-11); assert(r.nav.cursor() == 39);
    r.tap(); assert(r.nav.cursor() == 0);
    r.back(); r.back(); r.page(Page::Panel); r.quiet();
}

void envelopeSelection() {
    Rig r;
    // Start with GP28 on envelope depth, then choose each ADSR stage silently.
    r.snapshot(1);
    r.move(31);
    r.edit(0x22, 31);
    for (Byte address : {0x2f,0x30,0x31,0x32,0x34,0x35,0x36,0x37}) {
        r.turn(1);
        r.page(Page::Panel);
        r.quiet();
        assert(r.panel.view().position == 50);
        assert(r.panel.view(address).position == 50);
        assert(r.panel.view(address).pickup == Pickup::Align);
        assert(r.panel.view(0x22).pickup == Pickup::Live);
        assert(r.oled[0] == 0xff && (r.oled[128] & 7) == 7);
    }
    r.third(0);
    r.quiet();
    r.third(1);
    r.edit(0x37, 1);
    r.third(2);
    assert(r.panel.pending());
    r.turn(-4);
    r.quiet();
    assert(r.panel.view(0x37).pickup == Pickup::Align);
    assert(r.panel.view(0x32).position == 2);
    r.third(0);
    r.quiet();
    r.third(1);
    r.edit(0x32, 1);
    r.turn(-9);
    r.quiet();
    r.third(0);
    r.quiet();
    r.third(1);
    r.edit(0x25, 1);
    r.tap();
    r.page(Page::Menu);
    r.turn(2);
    r.back();
    r.page(Page::Panel);
    assert(r.panel.view(0x25).pickup == Pickup::Live);
    r.quiet();
}

void lfoSelection() {
    Rig r;
    r.turn(11);
    r.third(127);
    r.quiet(); // No waveform edits before a snapshot.
    r.snapshot(1);
    r.turn(-2);
    for (Byte address : {0x2e, 0x2d}) {
        r.quiet();
        assert(r.panel.view(address).pickup == Pickup::Align);
        r.third(0);
        r.quiet();
        assert(r.panel.view(address).pickup == Pickup::Live);
        r.third(1);
        r.edit(address, 1);
        r.third(2);
        assert(r.panel.pending());
        r.turn(1);
        r.quiet(); // Reassignment discards the previous GP28 gesture.
    }
    r.turn(10); // Clamped to Wave.
    assert(r.panel.view().pickup == Pickup::Stepped);
    r.third(44);
    r.quiet();
    r.third(46);
    r.edit(0x2c, 32);
    r.third(42);
    r.third(86);
    r.quiet();
    r.third(88);
    r.edit(0x2c, 64);
    r.third(84);
    r.quiet();
    r.third(81);
    r.edit(0x2c, 32);
    r.third(39);
    r.edit(0x2c, 0);
    r.tap();
    r.page(Page::Menu);
    r.third(127);
    r.back();
    r.third(120);
    r.quiet(); // No delayed waveform change after menu tracking.
    r.tap(1);
    r.third(50);
    r.quiet(); // Missing B.
    r.snapshot(2);
    r.third(100);
    r.edit(0x2c, 64);
    r.tap(1);
    r.third(55);
    r.edit(0x2c, 32, 32);
    r.third(5);
    assert(r.panel.pending());
    r.turn(-1);
    r.quiet();
    assert(r.panel.view(0x2d).position == 5);
    r.third(6);
    r.edit(0x2d, 2, 1);
}

void edits() {
    Rig r;
    r.extra(0); r.turn(3); r.tap(); r.page(Page::Extras); r.quiet(); // unknown
    r.snapshot(1); r.snapshot(2);
    r.tap(); r.turn(1); r.back(); r.page(Page::Extras); r.quiet();
    r.tap(); r.turn(1); r.snapshot(1); r.page(Page::Extras); r.quiet();
    r.tap(); r.turn(1); r.nav.receiveError(); r.page(Page::Extras); r.quiet();
    r.back(); r.back(); r.page(Page::Panel);
    // First item on every menu entry, even after using another function.
    r.enter(1); r.page(Page::Browse); r.back(); r.back(); r.extra(0); r.quiet();

    constexpr Byte addresses[]{0x1a,0x1b,0x1f,0x20,0x27,0x28,0x2a,0x33,0x38};
    static_assert(extra::count == 10);
    for (int i = 0; i < 9; ++i) {
        const auto addr = addresses[i];
        for (int target = 1; target <= 3; ++target) {
            Rig t;
            for (int j = 1; j < target; ++j) t.tap(1);
            t.snapshot(1,30,0,addr,32);
            t.snapshot(2,70,0,addr,96);
            t.extra(i);
            const auto before = t.oled;
            const int step = target == 2 ? -1 : 1;
            t.turn(step); t.quiet();
            assert(t.oled != before);
            t.turn(-step); assert(t.oled == before); t.quiet();
            t.turn(step); t.tap(); t.page(Page::Panel);
            t.edit(addr, 64, target == 3 ? 64 : -1);
        }
    }
}

void continuous() {
    for (int target = 1; target <= 3; ++target) {
        Rig t;
        for (int j = 1; j < target; ++j) t.tap(1);
        t.snapshot(1,30,0,0x26,64);
        t.snapshot(2,70,0,0x26,100);
        t.extra(9);
        const auto before = t.oled;
        t.turn(1); t.quiet();
        assert(before != t.oled); // 64 and 65 both read 50. Apply still lights.
        if (target == 1) {
            assert(!std::memcmp(before.data(), t.oled.data(), 6 * 128));
            const auto staged = t.oled;
            t.move(50); t.tick();
            assert(t.oled == staged && t.panel.view(0x22).position == 50);
        }
        t.tap(); t.edit(0x26, target == 2 ? 101 : 65, target == 3 ? 101 : -1);
        assert(t.panel.editedTones() == target);
        t.tick();
        if (target != 3)
            for (int x = 0; x < 128; ++x) assert(!t.oled[7*128+x]); // no phantom pickup
        t.quiet();
    }
    Rig t;
    t.tap(1); t.tap(1);
    t.snapshot(1,30,0,0x26,44);
    t.extra(9); t.turn(12); t.tap(); t.page(Page::Extras); t.quiet(); // missing B
    t.snapshot(2,70,0,0x26,120);
    t.tap(); t.turn(14); t.quiet(); t.tap(); t.edit(0x26,58,127);

    // Keep the encoder/pot handover contract for any future bench override.
    Rig p;
    p.snapshot(1);
    p.panel.applyEncoder(bindings::Cutoff,10,p.now);
    p.edit(0x22,40);
    assert(p.panel.view(0x22).pickup == Pickup::Align);
    p.move(35); p.quiet(); p.move(40); p.quiet();
    p.move(41); p.edit(0x22,41);
}

struct MemoryFlash {
    Byte bytes[NameStore::sectors][NameStore::sectorSize];
    int writes = 0, erases = 0;
    MemoryFlash() { std::memset(bytes, 0xff, sizeof bytes); }
    const Byte* read(int slot) { return bytes[slot]; }
    void erase(int slot) {
        ++erases;
        std::memset(bytes[slot], 0xff, sizeof bytes[slot]);
    }
    void program(int slot, int offset, const Byte* data) {
        ++writes;
        for (unsigned i = 0; i < NameStore::pageSize; ++i) {
            assert(bytes[slot][offset+i] == 0xff);
            bytes[slot][offset+i] = data[i];
        }
    }
};

void names() {
    Rig r;
    auto& dir = r.nav.names;
    assert(!std::strcmp(dir.list.name(true,82), "PIANO 4"));
    auto tone = [&](Byte part,const char* value) {
        Byte msg[67]{0xf0,0x41,0x35,2,0x24,0x20,part};
        std::memcpy(msg+7,value,std::strlen(value));
        msg[66]=0xf7;
        for (auto b : msg) r.nav.receive(b,r.now);
    };
    Byte patch[61]{0xf0,0x41,0x35,2,0x24,0x30,1};
    std::memcpy(patch+7,"ABCDEFGHIJKLMNOPQR",18);
    patch[60]=0xf7;
    r.pgr(0,64);
    for (auto b : patch) r.nav.receive(b,r.now);
    assert(!std::strcmp(dir.list.name(false,64),"ABCDEFGHIJKLMNOPQR"));
    tone(1,"ORPHAN");
    r.pgr(1,7); tone(2,"WRONG PART"); tone(1,"LATE");
    r.pgr(1,8); r.tick(0,false,0,600); tone(1,"TIMEOUT");
    r.pgr(1,9); r.nav.receiveError(); tone(1,"ERROR");
    r.pgr(1,100); tone(1,"BAD SLOT");
    assert(dir.revision==1);
    r.pgr(2,38); tone(2,"HARMO1");
    r.pgr(1,38); tone(1,"HARMO1");
    assert(dir.revision==2 && !std::strcmp(dir.list.name(true,38),"HARMO1"));
    r.pgr(1,82); tone(1,"");
    assert(!*dir.list.name(true,82)); // Known blank overrides the factory name.
    Byte dump[69]{0xf0,0x41,0x37,2,0x24,0x20,1,0,49};
    std::memcpy(dump+9,"ABCDEFGHIJ",10);
    dump[68]=0xf7;
    for (auto b : dump) r.nav.receive(b,r.now);
    assert(!std::strcmp(dir.list.name(true,49),"ABCDEFGHIJ"));
    dump[6]=2; dump[9]='Z';
    for (auto b : dump) r.nav.receive(b,r.now);
    assert(dir.revision==4 && dir.list.toneSource[49]==NameList::Dump);
    assert(dir.list.internalCount(false)==0 && dir.list.internalCount(true)==2);
    NameList bank;
    for (unsigned i=0; i<128; ++i) bank.learn(false,i,"",NameList::Dump);
    for (unsigned i=0; i<100; ++i) bank.learn(true,i,"",NameList::Recall);
    assert(bank.internalCount(false)==64 && bank.internalCount(true)==50);
    r.enter(6); r.page(Page::Names); r.tap(); r.quiet();
    assert(dir.revision==4);
    r.tap(); r.turn(1); r.tap(); r.quiet();
    assert(dir.revision==5 && !*dir.list.name(true,49));
    assert(!std::strcmp(dir.list.name(true,82),"PIANO 4"));
}

void storage() {
    Directory dir;
    NameStore store;
    MemoryFlash flash;
    flash.bytes[0][0] = 0xa5; // unrelated sector
    store.restore(dir,flash);
    uint32_t now = 0;
    auto run = [&](bool busy=false) { store.service(dir,flash,now++,busy); };
    auto learn = [&](const char* value) {
        dir.revision += dir.list.learn(false,0,value,NameList::Recall);
        run();
    };
    auto restore = [&](const char* expected) {
        Directory loaded;
        NameStore reader;
        reader.restore(loaded,flash);
        assert(!std::strcmp(loaded.list.name(false,0),expected));
        assert(!loaded.saving && !loaded.revision);
    };
    learn("FIRST");
    now+=3000; run(true); now+=1500; run();
    assert(!flash.writes && dir.saving);
    now+=501;
    for (int i=0;i<16;++i) { restore(""); run(); }
    restore("FIRST");
    assert(!dir.saving && flash.writes==16);
    learn("FIRST"); now+=3000; run();
    assert(!dir.saving && flash.writes==16);
    learn("SECOND"); now+=3000;
    for (int i=0;i<16;++i) { restore("FIRST"); run(); }
    restore("SECOND");
    flash.bytes[2][111]^=1; restore("FIRST");
    flash.bytes[2][111]^=1;
    learn("THIRD"); now+=3000; run();
    learn("FOURTH"); now+=3000;
    for (int i=0;i<15;++i) run();
    restore("THIRD");
    assert(dir.saving);
    for (int i=0;i<16;++i) run();
    restore("FOURTH");
    for (int i=0;i<12;++i) {
        learn(i%2?"ODD":"EVEN"); now+=3000;
        for (int j=0;j<17;++j) run();
        restore(i%2?"ODD":"EVEN");
    }
    assert(flash.erases>0 && flash.bytes[0][0]==0xa5);
    dir.clear(); run(); now+=3000;
    for (int i=0;i<17;++i) run();
    restore("");
    std::memset(flash.bytes,0x5e,sizeof flash.bytes);
    learn("FULL"); now+=3000; run();
    assert(dir.error && !dir.saving);
}

void checkTitle(const ssd1309::Frame& screen, const char* name, bool slotFirst) {
    const int length = std::strlen(name);
    const int pitch = length > 16 ? 7 : 8;
    const int left = (129 - ((length-1)*pitch + 5)) / 2;
    const int top = slotFirst ? 49 : 16;
    for (int y=0; y<14; ++y) for (int x=0; x<128; ++x) {
        const int i = (x-left)/pitch, col = (x-left)%pitch;
        const bool ink = x>=left && i<length && col<5 &&
            (echo::font::glyph(name[i])[col] & (1u << (y/2)));
        assert(ink == bool(screen[(top+y)/8*128+x] & (1u << ((top+y)%8))));
    }
}

void mainDisplay() {
    Rig r;
    const auto boot = r.oled;
    assert(r.nav.names.display == MainDisplay::Name);
    r.enter(7); r.tap(); r.turn(30); assert(r.nav.cursor()==2);
    r.back(); r.page(Page::Setup); r.back(); r.back(); r.page(Page::Panel);
    assert(!r.nav.names.revision && r.oled == boot);
    r.identify(0,127,"MIDNIGHT STRINGS 1");
    r.identify(1,0,"SOFT BRASS"); r.identify(2,99,"WARM PAD 2"); r.tick();
    const auto name = r.oled;
    checkTitle(name,"MIDNIGHT STRINGS 1",false);
    r.display(1); const auto number = r.oled;
    checkTitle(number,"MIDNIGHT STRINGS 1",true);
    const auto revision = r.nav.names.revision;
    r.display(1); assert(r.nav.names.revision == revision);
    std::array<Byte,52> msg{0xf0,0x7d,'M','K','S',1,2,1};
    std::memcpy(msg.data()+8,"I-A1 ELECTRIC PIANO 1     39  83",32);
    msg[50]=8; msg.back()=0xf7;
    const auto value = r.panel.view(0x22);
    for (auto b : msg) r.nav.receive(b,r.now);
    assert(!r.nav.paint(r.now+1,r.oled) && r.oled==number);
    r.display(2);
    echo::Snapshot mirror{};
    assert(echo::decode(msg.data(),msg.size(),mirror));
    ssd1309::Frame expected{};
    echo::render(mirror,true,expected);
    assert(r.oled == expected);
    r.display(0); assert(r.oled==name);
    assert(r.panel.target()==Target::A && r.panel.view(0x22).pickup==value.pickup);
    assert(r.nav.loaded(0)==127 && r.nav.loaded(1)==0 && r.nav.loaded(2)==99);
    r.nav.names.clear(); // Cached names and active names are independent.
    r.display(0); assert(r.oled==name);
    r.pgr(2,99); r.tick(0,false,0,550);
    const auto partial = r.oled;
    assert(partial!=name && partial!=boot);
    r.snapshot(2); r.tick(); assert(r.oled==partial); // Too late to identify B.
    r.identify(2,99,"WARM PAD 2"); r.tick(); assert(r.oled==name);
    r.identify(1,40,"SHORT SAW1"); r.tick();
    assert(r.oled!=name && std::equal(name.begin()+6*128,name.end(),r.oled.begin()+6*128));
    r.tap(1);
    assert(r.panel.target()==Target::B);
    const auto overlay = r.oled;
    r.identify(0,1,"BACK/FORTH CHASE");
    r.identify(1,48,"BACK SAW"); r.identify(2,40,"SHORT SAW1");
    for (auto b : msg) r.nav.receive(b,r.now);
    r.tick(); // Patch recall clears the previous target overlay immediately.
    assert(r.oled!=overlay && r.panel.target()==Target::A);
    checkTitle(r.oled,"BACK/FORTH CHASE",false);
    r.quiet();
    for (int mode : {0,1}) {
        r.display(mode);
        for (int len=1;len<=18;++len) {
            char title[19]{};
            std::memset(title,'W',len);
            r.identify(0,0,title); r.tick(0,false,0,101);
            checkTitle(r.oled,title,mode==1);
        }
    }
    r.nav.receiveError(); r.tick();
    assert(r.nav.loaded(0)==-1 && r.nav.loaded(1)==-1 && r.nav.loaded(2)==-1);
    r.quiet();
}

void editedBadges() {
    for (int mode : {0,1}) {
        Rig r;
        r.display(mode);
        auto recall = [&] {
            r.identify(0,0,"ELECTRIC PIANO 1");
            r.identify(1,82,"PIANO 4");
            r.identify(2,38,"HARMO1");
            r.tick();
        };
        recall();
        const auto steady = r.oled;
        const auto check = [&](int mask) {
            auto expected = steady;
            // Only the 9 x 11 badge changes polarity, including its letter.
            for (int i=0; i<2; ++i) if (mask & (1<<i)) {
                const int x=mode ? 76 : 0, y=mode ? 12+18*i : 36+16*i;
                for (int row=y; row<y+11; ++row)
                    for (int col=x; col<x+9; ++col)
                        expected[row/8*128+col] ^= 1u << (row%8);
            }
            assert(r.oled==expected);
        };
        auto rackEdit = [&](Byte tone, Byte value) {
            const auto msg = vecoven::edit(3,tone,0x22,value);
            for (int i=0; i<msg.length; ++i) r.nav.receive(msg.bytes[i],r.now);
        };
        r.snapshot(1,40);
        r.move(35); r.move(40); r.quiet(); // Silent pickup.
        assert(!r.panel.editedTones());
        r.move(41);
        assert(r.panel.pending() && !r.panel.editedTones());
        r.edit(0x22,41);
        assert(r.panel.editedTones()==1);
        r.tick(0,false,0,1801); check(0);
        assert(!r.nav.paint(r.now+499,r.oled));
        r.tick(0,false,0,500); check(1);
        rackEdit(1,40); // Returning to the old value still counts as edited.
        rackEdit(2,67);
        r.tick(); check(3);
        r.identify(1,82,"PIANO 4"); r.tick(); check(2);
        assert(r.panel.editedTones()==2);
        r.tick(0,false,0,420); check(0);
        r.tick(0,false,0,500); check(2);
        recall(); check(0);
        assert(!r.panel.editedTones() && !r.nav.paint(r.now+500,r.oled));
        r.quiet();
    }
    // Both at a limit may actually transmit to just one destination.
    Rig r;
    r.tap(1); r.tap(1);
    r.snapshot(1,127); r.snapshot(2,40);
    r.panel.applyEncoder(bindings::Cutoff,1,r.now);
    const auto& batch = r.panel.prepare(r.now);
    assert(batch.count==1 && batch.messages[0][6]==2);
    r.panel.sent(1);
    assert(r.panel.editedTones()==2);
}

void displayStorage() {
    MemoryFlash flash;
    NameStore store;
    Directory dir;
    uint32_t now=0;
    auto save = [&] {
        store.service(dir,flash,now++,false);
        now+=NameStore::quietMs;
        for (int i=0; i<16; ++i) store.service(dir,flash,now++,false);
    };
    dir.revision += dir.list.learn(false,0,"KEPT",NameList::Recall);
    for (auto mode : {MainDisplay::Name,MainDisplay::Slot,MainDisplay::Echo}) {
        dir.setDisplay(mode); save();
        Rig fresh;
        NameStore reader;
        reader.restore(fresh.nav.names,flash);
        assert(fresh.nav.names.display==mode && fresh.nav.loaded(0)==-1);
        assert(!std::strcmp(fresh.nav.names.list.name(false,0),"KEPT"));
        fresh.quiet();
    }
    dir.clear(); save();
    Directory fresh;
    NameStore reader;
    reader.restore(fresh,flash);
    assert(fresh.display==MainDisplay::Echo && !*fresh.list.name(false,0));
}

void patch() {
    for (int mode : {0,1,2}) {
        Rig t;
        t.display(mode);
        t.identify(0,0,"SAME SLOT");
        t.tap(1); t.tap(1);
        t.enter(1); t.back();
        assert(t.panel.target()==Target::Both);
        t.tap(); t.tap(); t.page(Page::Panel);
        assert(t.commands==1 && t.command.length==2 && t.command.bytes[1]==0);
        assert(t.panel.target()==Target::A); // Even without a reply.
        t.tap(1);
        t.pgr(2,38); t.snapshot(2,90);
        assert(t.panel.target()==Target::B);
        t.pgr(0,0); // Rack recall of the same Patch.
        assert(t.panel.target()==Target::A && !t.panel.pending());
        t.snapshot(1,30); t.snapshot(2,90);
        t.tick();
        t.panel.applyEncoder(bindings::Cutoff,1,t.now);
        t.edit(0x22,31); // Exactly one edit, addressed to A.
    }

    Rig r;
    r.snapshot(1); r.snapshot(2);
    r.enter(1); r.turn(64); r.page(Page::Browse);
    r.move(50); r.quiet(); assert(r.panel.view(0x22).position == 50);
    r.back(); r.page(Page::Menu); r.quiet();
    r.tap(); r.turn(64);
    r.tick(0,true); r.tick(-1,true); r.tick(); r.tick();
    r.page(Page::Browse); r.quiet(); // Turning during a press cannot load.
    r.tick(0,true); r.tick(0,true);
    r.nav.receiveError(); r.tick(); r.tick(); r.page(Page::Browse); r.quiet();
    r.snapshot(1); r.snapshot(2); r.tick();
    r.tap(); r.page(Page::Panel);
    assert(r.commands == 1 && r.command.length == 2 && r.command.bytes[0] == 0xc2 && r.command.bytes[1] == 64);
    assert(r.nav.loaded(0) < 0);
    for (auto tone : r.panel.view(0x22).tones) assert(tone.source == Source::Unknown);
    r.pgr(0,64); assert(r.nav.loaded(0) == 64);
    Byte patch[61]{0xf0,0x41,0x35,2,0x24,0x30,1};
    std::memcpy(patch+7,"ABCDEFGHIJKLMNOPQR",18);
    patch[7+0x1d]=82; patch[7+0x26]=38; patch[60]=0xf7;
    for (auto b : patch) r.nav.receive(b,r.now);
    r.pgr(1,82); r.snapshot(1,77); r.pgr(2,38); r.snapshot(2,90);
    r.tick();
    assert(r.panel.view(0x22).tones[1].value == 90);
    // The native replies produce a main Patch screen without a display echo.
    checkTitle(r.oled,"ABCDEFGHIJKLMNOPQR",false);
    r.page(Page::Panel);
    assert(!r.panel.prepare(r.now).count && r.commands == 1);

    for (int slot=0;slot<128;++slot) {
        Rig t;
        const auto waiting = t.oled;
        t.enter(1); t.turn(slot); t.quiet();
        t.tap(); t.page(Page::Panel);
        t.tick(0,false,0,500);
        assert(t.commands==1 && t.command.length==2 && t.command.bytes[0]==0xc2 &&
               t.command.bytes[1]==slot);
        assert(t.nav.loaded(0)==-1);
        assert(t.oled==waiting); // No reply, no invented Patch.
    }

    Rig q;
    q.enter(1); q.turn(2); q.tick(0,true); q.tick(0,true);
    q.snapshot(1); q.tick(); q.tick(); q.page(Page::Browse); q.quiet();
    q.tick(0,true); q.tick(0,true); q.tick();
    q.nav.receiveError(); // Dirty until repainted. Release cannot load a stale row.
    q.tick(0,false,0,16); q.page(Page::Browse); q.quiet();
}

void toneAndWrite() {
    for (int dest : {1,2}) {
        Rig r;
        r.snapshot(1); r.snapshot(2);
        r.tap(1);
        r.enter(1+dest); r.turn(50); r.tap(); r.page(Page::Review);
        r.tap(); r.page(Page::Browse); r.quiet();
        r.tap(); r.turn(1); r.back(); r.page(Page::Browse); r.quiet();
        r.tap(); r.turn(1); r.tick(0,false,0,10000); r.page(Page::Browse); r.quiet();
        r.tap(); r.turn(1); r.snapshot(2); r.page(Page::Browse); r.quiet();
        r.tap(); r.turn(1); r.tap(); r.page(Page::Result);
        const Byte bytes[]{0xf0,0x41,0x36,2,0x24,0x30,1,Byte(dest == 1 ? 0x1d : 0x26),50,0xf7};
        assert(r.command.length == 10 && !std::memcmp(bytes,r.command.bytes,10));
        assert(r.panel.target() == Target::B);
        auto v = r.panel.view(0x22);
        assert(v.tones[dest-1].source == Source::Unknown && v.tones[2-dest].source == Source::Rack);
        r.pgr(dest,50); assert(r.nav.loaded(dest) == 50);
        assert(r.panel.target() == Target::B);
    }
    // Knowing parameter values without a matched number cannot authorize WRITE.
    Rig r;
    r.snapshot(1); r.enter(4); r.tap(); r.page(Page::WriteKind); r.quiet();
    r.back(); r.back(); r.page(Page::Panel);
}

using WS = ToneWrite::State;
struct Writer : Rig {
    Byte part, other, source, dest;
    ToneData saved{}, untouched{};
    Writer(Byte part = 1, Byte source = 82, Byte dest = 0)
        : part(part), other(3-part), source(source), dest(dest) {
        identify(0, 0, "PATCH");
        identify(part, source, "ORIGINAL");
        identify(other, 6, "OTHER");
        feed(vecoven::edit(3,other,34,93));
        feed(vecoven::edit(3,part,34,70));
        feed(vecoven::edit(3,part,0x39,101)); // Unmapped byte, retained verbatim.
        saved = *panel.fullTone(part);
        untouched = *panel.fullTone(other);
        assert(saved.bytes[34] == 70 && saved.bytes[57] == 101);
    }
    void feed(const MidiFrame& msg) {
        for (unsigned i=0; i<msg.length; ++i) nav.receive(msg.bytes[i], now);
    }
    void apr(const ToneData& data) {
        for (Byte b : {0xf0,0x41,0x35,2,0x24,0x20}) nav.receive(b,now);
        nav.receive(part,now);
        for (auto b : data.bytes) { nav.receive(0xf8,now); nav.receive(b,now); }
        nav.receive(0xf7,now);
    }
    void review() {
        enter(4); turn(part-1); tap(); page(Page::Browse);
        turn(-200); assert(nav.cursor()==0);
        turn(200); assert(nav.cursor()==49);
        turn(dest-49); tap(); page(Page::Review); quiet();
    }
    void begin() {
        review(); turn(1); tap(); page(Page::Writing);
        const Byte prefix[]{0xf0,0x41,0x37,2,0x24,0x20,1,0,dest};
        assert(nav.writeState()==WS::Settling && commands==1 && command.length==69);
        assert(!std::memcmp(prefix,command.bytes,9) && command.bytes[68]==0xf7);
        assert(!std::memcmp(command.bytes+9,saved.bytes,59));
        tick(0,false,0,249); assert(commands==1);
        tick(0,false,0,1); assert(commands==2 && nav.writeState()==WS::VerifyNumber);
        checkRecall(dest);
    }
    void checkRecall(Byte slot) {
        auto expected=vecoven::loadTone(3,part,slot+1);
        assert(command.length==10 && !std::memcmp(command.bytes,expected.bytes,10));
    }
    void checkOther() {
        assert(!std::memcmp(panel.fullTone(other),&untouched,59));
        assert(nav.loaded(other)==6 && (panel.editedTones()&other));
    }
    void checkReplay() {
        tick(0,false,0,250);
        assert(nav.writeState()==WS::Replayed && command.length==67);
        const Byte header[]{0xf0,0x41,0x35,2,0x24,0x20,part};
        assert(!std::memcmp(command.bytes,header,7) && command.bytes[66]==0xf7);
        assert(!std::memcmp(command.bytes+7,saved.bytes,59));
        assert(nav.loaded(part)==source && panel.editedTones()==3);
        assert(panel.view(34).tones[part-1].source==Source::Sent);
        checkOther();
        tap(); page(Page::Panel);
    }
};

bool lit(const Rig& r, int x, int y) {
    return r.oled[y/8*128 + x] & (1u << (y%8));
}

void menuGraphics() {
    Rig r;
    r.tap();
    for (int x=0; x<128; ++x) assert(lit(r,x,16));
    // Four of eight items. A 21-pixel thumb follows the window, not the cursor.
    assert(lit(r,0,18) && !lit(r,0,28) && !lit(r,0,29));
    assert(lit(r,121,19) && !lit(r,122,19) && lit(r,127,19));
    assert(lit(r,124,20) && lit(r,124,40) && !lit(r,124,41));
    r.turn(1);
    assert(!lit(r,0,18) && lit(r,0,29) && lit(r,124,20));
    r.turn(6);
    assert(lit(r,0,52) && !lit(r,124,40) && lit(r,124,41) && lit(r,124,61));
    r.tap(); r.tap(); r.page(Page::Display);
    // Tick stays on the applied setting and inverts only under focus.
    assert(!lit(r,117,24) && lit(r,118,24));
    r.turn(1);
    assert(lit(r,117,24) && !lit(r,118,24) && !lit(r,127,24));
    r.quiet();

    Rig p;
    const char* full = "MIDNIGHT STRINGS 2";
    p.nav.names.list.learn(false,0,full,NameList::Dump);
    p.enter(1);
    ssd1309::Frame expected{};
    graph::text(expected,3,19,full);
    graph::box(expected,0,28,119,11);
    graph::text(expected,4,30,"I-A1 MIDNIGHT.. 2",true);
    for (int y=18; y<40; ++y) for (int x=0; x<119; ++x)
        assert(lit(p,x,y) == bool(expected[y/8*128+x] & (1u << (y%8))));
    p.turn(127);
    assert(lit(p,124,61) && !lit(p,124,56));
    p.quiet();

    Writer w;
    w.review();
    assert(lit(w,1,52) && !lit(w,53,52) && lit(w,57,52) && !lit(w,58,52));
    w.turn(1);
    assert(!lit(w,1,52) && lit(w,58,52));
    w.back(); w.quiet();
    Writer u;
    u.begin(); u.tick(0,false,0,3000);
    assert(u.nav.writeState()==WS::Unverified);
    const auto neutral = u.oled;
    assert(!lit(u,1,52) && !lit(u,67,52));
    u.turn(-1); assert(lit(u,1,52) && !lit(u,67,52));
    u.turn(1); assert(!lit(u,1,52) && lit(u,67,52));
    u.back(); assert(u.oled==neutral);
}

void writeTransactions() {
    for (Byte part : {1,2}) {
        for (int dest=0; dest<50; ++dest) {
            Writer r(part,99,dest);
            r.begin();
            r.pgr(part,dest); assert(r.panel.editedTones()==3);
            r.apr(r.saved);
            assert(r.nav.writeState()==WS::Verified && r.nav.loaded(part)==dest);
            assert(r.panel.editedTones()==r.other);
            assert(!std::strcmp(r.nav.names.list.name(true,dest),"ORIGINAL"));
            r.checkOther();
            r.tick(0,false,0,1600); r.page(Page::Panel);
            assert(r.commands==2);
        }
        for (Byte src : {12,82}) {
            Writer r(part,src,12);
            r.begin(); r.pgr(part,12);
            auto bad=r.saved; bad.bytes[57]^=1;
            r.apr(bad); assert(r.nav.writeState()==WS::Mismatch);
            if (src!=12) {
                r.tick(0,false,0,250); r.checkRecall(src);
                r.pgr(part,src); r.apr(bad);
                assert(r.nav.writeState()==WS::ReplayReady);
            }
            r.checkReplay();
            assert(r.commands==(src==12 ? 3u : 4u));
        }
    }
    {
        Writer interrupted(2);
        interrupted.tap(1);
        interrupted.begin();
        interrupted.pgr(0,1);
        assert(interrupted.nav.writeState()==WS::Unverified);
        assert(interrupted.panel.target()==Target::A);
    }
    for (int fault=0; fault<9; ++fault) {
        Writer r;
        r.begin();
        switch (fault) {
        case 0: r.tick(0,false,0,3000); break;
        case 1: r.pgr(1,1); break;
        case 2: r.pgr(2,0); break;
        case 3: r.apr(r.saved); break;
        case 4: r.pgr(1,0); r.nav.receiveError(); break;
        case 5: r.pgr(1,0); r.nav.receive(0xf0,r.now); r.nav.receive(0xf7,r.now); break;
        case 6: r.pgr(1,0); r.now+=3000; r.apr(r.saved); break;
        case 7: r.pgr(1,0); r.pgr(1,0); break;
        case 8: r.pgr(1,0); r.nav.receive(0xf0,r.now); r.tick(0,false,0,3000); break;
        }
        assert(r.nav.writeState()==WS::Unverified);
        r.tick(0,false,0,4000); r.tap(); r.turn(1); r.back(); r.tap();
        assert(r.commands==2 && r.nav.writeState()==WS::Unverified);
        r.turn(1); r.tap(); r.checkRecall(82);
        r.pgr(1,82); r.apr(r.saved); r.tick(0,false,0,250);
        assert(r.commands==4 && r.command.length==67 && !std::memcmp(r.command.bytes+7,r.saved.bytes,59));
    }
    Writer r;
    r.review(); r.tap(); r.page(Page::Browse); r.quiet();
    r.tap(); r.turn(1); r.back(); r.page(Page::Browse); r.quiet();
    r.tap(); r.turn(1); r.tick(0,false,0,10000); r.page(Page::Browse); r.quiet();
    r.tap(); r.turn(1); r.feed(vecoven::edit(3,1,34,20)); r.page(Page::Browse); r.quiet();
    r.tap(); r.turn(1); r.tick(0,true); r.tick(1,true); r.tick(); r.tick(); r.quiet();
    Writer q;
    q.begin(); q.tick(0,false,0,3000); q.turn(-1); q.tap(); q.page(Page::Panel);
    assert(q.commands==2 && !q.panel.fullTone(1));
    q.checkOther();
    Writer local;
    local.move(65); local.move(70); local.move(71); local.edit(34,71);
    local.saved.bytes[34]=71;
    local.begin();

    Writer blocked;
    blocked.review(); blocked.turn(1);
    blocked.nav.receive(0xf0, blocked.now);
    blocked.tap(); blocked.quiet(); blocked.page(Page::WriteKind);

    Writer conflict;
    conflict.begin(); conflict.pgr(1,0); conflict.snapshot(1);
    conflict.tick(0,false,0,250); conflict.checkRecall(82);
    conflict.pgr(1,5); conflict.tick(0,false,0,4000);
    assert(conflict.nav.writeState()==WS::Unverified && conflict.commands==3);

    Writer held;
    held.review(); held.turn(1); held.tick(0,true); held.tick(0,true);
    held.nav.receiveError(); held.tick(); held.tick(); held.quiet();

    ToneWrite invalid;
    ToneData good{};
    assert(!invalid.begin(3,3,0,0,&good,0).length);
    assert(!invalid.begin(3,1,100,0,&good,0).length);
    assert(!invalid.begin(3,2,99,50,&good,0).length);
    assert(!invalid.begin(3,1,0,0,nullptr,0).length);
    good.bytes[58]=128;
    assert(!invalid.begin(3,1,0,0,&good,0).length);
    good.bytes[58]=0;
    assert(invalid.begin(3,1,0,0,&good,0xffffff80u).length==69);
    assert(!invalid.begin(3,1,0,0,&good,0).length);
    assert(invalid.poll(122,false).length==10);
}
}
int main() {
    input(); envelopeSelection(); lfoSelection(); edits(); continuous(); names(); storage(); patch(); toneAndWrite(); writeTransactions();
    mainDisplay(); editedBadges(); displayStorage(); menuGraphics();
    std::puts("PASS: encoder, 10 extras, pickup, direct Patch recall, Tone confirmation, name learning, flash recovery, Tone WRITE verification and recovery and main displays");
    return 0;
}
