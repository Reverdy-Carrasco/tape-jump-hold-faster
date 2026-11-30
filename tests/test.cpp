// Host tests: c++ -DOP1F_HOST with stand-ins for the unit (see build.py test).
#include <cstdio>
#include <cstdlib>
#include <vector>
typedef unsigned int u32;
static std::vector<u32> sent;
static bool tape = true, busy = false, shifted = true;
static void (*at_send)() = 0;
static int wakes = 0;
#define static_assert(...)                     // the header's layouts are the unit's, with addresses of four bytes
#include "../src/tape_jump_hold.cpp"
#undef static_assert
static u32 clock_ = 1000, last[4];
u32 hal_lock() { if (at_send) at_send(); return 0; }
void hal_unlock(u32) {}
bool hal_shift() { return shifted; }
bool hal_tape() { return tape; }
bool hal_busy() { return busy; }
void hal_post(const u32* record) { for (int i = 0; i < 4; ++i) last[i] = record[i]; sent.push_back(record[0]); }
void hal_stamp(u32* at) { at[0] = ++clock_; at[1] = 7; }
void hal_wake() { ++wakes; }
extern "C" void op1f_log(int, const char*, int, const char*, ...) {}
static u32 ms;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)
static int key(u32 what, u32 k, u32 mode = 2) {
    u32 record[4] = { k, 127, ++clock_, 7 };
    Op1fInput e = {}; e.what = what; e.key = k; e.mode = mode; e.record = what == OP1F_UP ? 0 : record; return tjh_input(&e);
}
static void echo() { Op1fInput e = {}; e.what = OP1F_DOWN_SHIFT; e.key = last[0]; e.mode = 2; e.record = last; CHECK(last[1] == 127 && tjh_input(&e) == OP1F_SEEN); }
static Op1fFrame now() { Op1fFrame f = {}; f.ms = ms; f.mode = 2; f.shift = shifted; return f; }
static void run(u32 t, bool echoes = true) {
    for (u32 end = ms + t; ms < end; ) {
        ms += 10; Op1fFrame f = now(); size_t n = sent.size(); tjh_frame(&f);
        if (echoes && sent.size() > n) echo();
    }
}
static void reset() { key(OP1F_UP, 36); key(OP1F_UP, 37); shifted = tape = true; busy = false; at_send = 0; size_t n = sent.size(); run(20); CHECK(sent.size() == n); sent.clear(); wakes = 0; }
int main() {
    // at the start, with everything zero, shift held in the tape sends nothing
    run(1000); CHECK(sent.empty());
    // a tap passes through and sends nothing
    reset(); CHECK(key(OP1F_DOWN_SHIFT, 36) == OP1F_SEEN); run(300); key(OP1F_UP, 36); run(2000); CHECK(sent.empty());
    // a hold: first repeat after 400 ms, then every 150, each posted once and woken once
    reset(); key(OP1F_DOWN_SHIFT, 37); run(400); CHECK(sent.empty()); run(20); CHECK(sent.size() == 1 && sent[0] == 37);
    run(600); CHECK(sent.size() == 5 && wakes == 5); key(OP1F_UP, 37); run(1000); CHECK(sent.size() == 5);
    // the echo of our own press never restarts the first delay (covered above) and a full release-press does
    reset(); key(OP1F_DOWN_SHIFT, 36); run(600); size_t n = sent.size(); key(OP1F_UP, 36); key(OP1F_DOWN_SHIFT, 36); run(390); CHECK(sent.size() == n);
    // letting go of shift ends it, and shift again does not bring it back
    reset(); key(OP1F_DOWN_SHIFT, 36); run(600); n = sent.size(); shifted = false; run(50); shifted = true; run(2000); CHECK(sent.size() == n);
    // the other arrow takes over; its release does not bring the first back
    reset(); key(OP1F_DOWN_SHIFT, 36); run(600); key(OP1F_DOWN_SHIFT, 37); n = sent.size(); run(450); CHECK(sent.size() == n + 1 && sent.back() == 37);
    key(OP1F_UP, 36); run(200); CHECK(sent.back() == 37 && sent.size() > n + 1); key(OP1F_UP, 37); n = sent.size(); run(2000); CHECK(sent.size() == n);
    // a busy queue only waits: nothing sent, no burst after
    reset(); key(OP1F_DOWN_SHIFT, 36); busy = true; run(2000); CHECK(sent.empty()); busy = false; run(10); CHECK(sent.size() == 1); run(140); CHECK(sent.size() == 1);
    // state changes between the frame's look and the masked one are caught
    reset(); key(OP1F_DOWN_SHIFT, 36); at_send = []{ shifted = false; }; run(1000); CHECK(sent.empty());
    reset(); key(OP1F_DOWN_SHIFT, 36); at_send = []{ key(OP1F_UP, 36); }; run(1000); CHECK(sent.empty());
    // the tape's own controller must be the current one
    reset(); key(OP1F_DOWN_SHIFT, 36); tape = false; run(1000); CHECK(sent.empty()); tape = true; run(1000); CHECK(sent.empty());
    // other mode at the press, no shift, other keys: not ours
    reset(); CHECK(key(OP1F_DOWN_SHIFT, 36, 0) == 0); CHECK(key(OP1F_DOWN, 36) == 0); CHECK(key(OP1F_DOWN_SHIFT, 35) == 0); CHECK(key(OP1F_DOWN_SHIFT, 1) == 0); run(1000); CHECK(sent.empty());
    // mode, page, popup and disk each end it for good
    for (int c = 0; c < 4; ++c) {
        reset(); key(OP1F_DOWN_SHIFT, 36); Op1fFrame f = now();
        if (c == 0) f.mode = 3; if (c == 1) f.page = (const Op1fCard*)8; if (c == 2) f.popup = 1; if (c == 3) f.disk = 1;
        tjh_frame(&f); run(1000); CHECK(sent.empty());
    }
    // a repeat that never comes back (the base's top page or another pack took it) ends the hold, even though the
    // arrow's release is never told; and a press after that is a new press
    reset(); key(OP1F_DOWN_SHIFT, 36); run(600); n = sent.size(); run(1000, false); CHECK(sent.size() == n + 1); run(2000); CHECK(sent.size() == n + 1);
    key(OP1F_DOWN_SHIFT, 36); run(390); CHECK(sent.size() == n + 1); run(30); CHECK(sent.size() == n + 2);
    // a repeat still in the queue is waited for, not taken for lost
    reset(); key(OP1F_DOWN_SHIFT, 36); run(410, false); CHECK(sent.size() == 1); busy = true; run(500, false); echo(); busy = false; run(20); CHECK(sent.size() == 2);
    // the base's own page ends it before anything is sent
    reset(); key(OP1F_DOWN_SHIFT, 36); { Op1fFrame f = now(); f.screen = 77; tjh_frame(&f); } run(1000); CHECK(sent.empty());
    // a press without a record is a real press
    reset(); { Op1fInput e = {}; e.what = OP1F_DOWN_SHIFT; e.key = 36; e.mode = 2; CHECK(tjh_input(&e) == OP1F_SEEN); } run(420); CHECK(sent.size() == 1);
    // the clock wrapping
    reset(); ms = 0xffffff00u; run(10); key(OP1F_DOWN_SHIFT, 36); ms = 0xffffff10u; { Op1fFrame f = now(); tjh_frame(&f); }
    for (int i = 0; i < 39; ++i) { ms += 10; Op1fFrame f = now(); tjh_frame(&f); } CHECK(sent.empty());
    for (int i = 0; i < 2; ++i) { ms += 10; Op1fFrame f = now(); tjh_frame(&f); } CHECK(sent.size() == 1);
    puts("all host tests pass");
}
