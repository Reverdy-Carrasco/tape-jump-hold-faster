// Made for OS 1.7.3.
// tape-jump-hold: in tape mode, hold shift and an arrow to repeat the jump the same keys make when tapped.
//
// The input function only watches: the owner's press always goes on to the firmware. While the keys stay down the
// frame function puts further presses of the same key into the firmware's key queue, so the firmware's key thread
// handles each as it handles a tap. It changes no place of the firmware.
//
// Threads. `armed` has one writer, the input function. The frame function (display thread) reads it and keeps the
// rest. A press is queued with interrupts masked, after a second look, and only into an empty queue that nobody is
// adding to: the firmware stops the unit when two threads add at once. The key thread takes a press off the queue
// after it has handled it, so with an empty queue what we see of shift and the arrow is all that has happened, and a
// release comes behind our press.
//
// A press of ours comes by the input function like any other, known by its time stamp. One that does not come by was
// taken on the way (the base's own page, another pack), and the arrow's release may then go there too, untold: the
// hold is over.
#include "build_r1_card.h"

typedef unsigned int u32;
typedef unsigned char u8;

enum { KEY_LEFT = 36, KEY_RIGHT = 37, MODE_TAPE = 2, SCREEN_BASE = 77 };   // 77: the screen the base shows pages on
enum { PRESSED = 127 };                                 // the value of a button's press in a key record
enum { FIRST_MS = 400, NEXT_MS = 150 };                 // the wait before the first repeat, and between repeats
enum { LOG_LINES = 32 };                                // the most lines written in one start

#ifdef OP1F_HOST
u32 hal_lock();
void hal_unlock(u32 mask);
bool hal_shift();
bool hal_tape();
bool hal_busy();
void hal_stamp(u32* at);
void hal_post(const u32* record);
void hal_wake();
#else
typedef void (*PostFn)(const u32* record);              // queues a key record: key, value, and a time of two words
typedef void (*WakeFn)();                               // wakes the key thread
typedef int (*ShiftFn)();                               // not 0 while shift is held
#define STOCK_POST ((PostFn)0x8c0b2794u)
#define STOCK_WAKE ((WakeFn)0x8c0b2530u)
#define STOCK_SHIFT ((ShiftFn)0x8fc24ca4u)
static const u32 QUEUE_FIRST = 0x8497d7f4u;             // the queue's read and write positions: equal when it is empty
static const u32 QUEUE_NEXT = 0x8497d7f8u;
static const u32 QUEUE_ADDING = 0x8497d805u;            // a byte, not 0 while a thread adds to the queue
static const u32 CONTROLLER = 0x08018bd4u;              // the object that is handed the keys now; its first word is its table
static const u32 TAPE_TABLE = 0x8401023cu;              // the tape's own
#define RD32(a) (*(volatile u32*)(a))
#define RD8(a) (*(volatile u8*)(a))

static inline u32 hal_lock() {
    u32 mask;
    asm volatile("cli %0;" : "=d"(mask) : : "memory");
    return mask;
}
static inline void hal_unlock(u32 mask) { asm volatile("sti %0;" : : "d"(mask) : "memory"); }
static inline bool hal_shift() { return STOCK_SHIFT() != 0; }
static inline bool hal_tape() {
    u32 object = RD32(CONTROLLER);
    return object != 0 && RD32(object) == TAPE_TABLE;
}
static inline bool hal_busy() { return RD8(QUEUE_ADDING) != 0 || RD32(QUEUE_FIRST) != RD32(QUEUE_NEXT); }
static inline void hal_stamp(u32* at) {
    u32 low, high;
    asm volatile("%0 = CYCLES; %1 = CYCLES2;" : "=d"(low), "=d"(high) : : "memory");
    at[0] = low;
    at[1] = high;
}
static inline void hal_post(const u32* record) { STOCK_POST(record); }
static inline void hal_wake() { STOCK_WAKE(); }
#endif

extern "C" int tjh_input(const Op1fInput* e) OP1F_NAMED("tjh_input");
extern "C" void tjh_frame(const Op1fFrame* now) OP1F_NAMED("tjh_frame");

static volatile u32 armed;                              // 0, or the number of the press << 8 | its key
static volatile u32 posted, back;                       // presses of ours queued (the frame function's), and come by (the input function's)
static volatile u32 stamp[2];                           // the time in the last one queued; written while none is under way
static u32 presses;                                     // the input function's: presses counted
static struct {
    u32 press;                                          // the press last looked at
    u32 over;                                           // not 0: that press repeats no more
    u32 since, wait;                                    // the clock at the press or the last repeat, and the wait from there
    u32 sent, waited;                                   // repeats sent, and frames the queue was busy
    u32 lines;
} hold;

static bool ours(const u32* record) {
    return record != 0 && back != posted && record[2] == stamp[0] && record[3] == stamp[1];
}

int tjh_input(const Op1fInput* e) {
    u32 key = e->key;
    if (key != KEY_LEFT && key != KEY_RIGHT) return 0;
    bool mine = (armed & 0xffu) == key;
    if (e->what == (u32)OP1F_DOWN_SHIFT) {
        if (ours(e->record)) {
            back = posted;
            return OP1F_SEEN;
        }
        if (e->mode != (u32)MODE_TAPE) return 0;
        presses = (presses + 1u) & 0xffffffu;
        if (presses == 0) presses = 1;
        armed = presses << 8 | key;
        return OP1F_SEEN;                               // the firmware gets it, and its release is told to us
    }
    if (mine) armed = 0;                                // released, or pressed without shift
    return 0;
}

static void say() {
    if (hold.sent == 0 || hold.lines >= (u32)LOG_LINES) return;
    ++hold.lines;
    op1f_log(3, "op1f/tape-jump-hold.cpp", 1, "tape-jump-hold: key %u repeated %u time(s), the queue was busy in %u frame(s)",
             hold.press & 0xffu, hold.sent, hold.waited);
}

static void end() {
    if (hold.press != 0 && !hold.over) say();
    hold.over = 1;
}

void tjh_frame(const Op1fFrame* now) {
    u32 press = armed;
    if (press != hold.press) {
        end();
        hold.press = press;
        hold.over = press == 0;
        hold.since = now->ms;
        hold.wait = FIRST_MS;
        hold.sent = hold.waited = 0;
    }
    if (press == 0 || hold.over) return;                // nothing held (as at the start, all zeros), or held but over
    if (now->mode != (u32)MODE_TAPE || now->shift == 0 || now->popup != 0 || now->page != 0 || now->disk != 0 ||
        now->screen == (u32)SCREEN_BASE) {
        end();
        return;
    }
    if (now->ms - hold.since < hold.wait) return;

    enum { SENT, BUSY, GONE } did;
    u32 mask = hal_lock();
    if (armed != press || !hal_shift() || !hal_tape()) did = GONE;
    else if (hal_busy()) did = BUSY;
    else if (hold.sent != 0 && back != posted) did = GONE;   // the queue is empty and our last press never came by
    else {
        u32 record[4];
        record[0] = press & 0xffu;
        record[1] = PRESSED;
        hal_stamp(record + 2);
        stamp[0] = record[2];
        stamp[1] = record[3];
        posted = posted + 1u;
        hal_post(record);
        did = SENT;
    }
    hal_unlock(mask);

    if (did == SENT) {
        hal_wake();
        ++hold.sent;
        hold.since = now->ms;
        hold.wait = NEXT_MS;
    } else if (did == BUSY) {
        ++hold.waited;                                  // the next frame tries again
    } else {
        end();
    }
}
