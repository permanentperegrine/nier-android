// NX_EVEN_PACING=1: each picture stays on the screen as long as the others. The game paces itself on a clock of its own and a
// frame is finished 1 to 2 ms early or late, so with MAILBOX a refresh of the screen now and then finds two new pictures, shows
// one, and the next refresh finds none: a picture skipped and another shown twice, with the frame rate at 60 throughout. With
// this the pictures wait in line (FIFO), and the game is held back when the line is full, not let ahead. A picture then waits
// longer for its turn, by at most a frame or so.
#pragma once

#include <cstdint>

namespace nx::nvn {

// When to ask for a picture on a screen with several refreshes for each (120 Hz): in line alone, the next would come one refresh
// after it if it was there. Times in ns of the monotonic clock.
class ScreenSlots {
public:
    void refresh(uint64_t ns) { refresh_ = ns; }
    void shown(uint64_t at) { shown_ = at; }  // a picture came on the screen: a time of a refresh
    // The time before which a picture queued now is not to be shown, half a refresh before its own; 0: as soon as it can be.
    // period: of the game's frames. lead: what the GPU may still need for it.
    uint64_t next(uint64_t now, uint64_t period, uint64_t lead);

private:
    uint64_t refresh_ = 0, shown_ = 0, last_ = 0;
};

void even_pacing_period(uint64_t ns);   // the game's thread: the time between presents
uint64_t even_pacing_period();
void even_pacing_blocked(uint64_t ns);  // the presenting thread waited so long for an image of the screen's
uint64_t even_pacing_take_blocked();    // the game's thread: how much later its next frame is to be

// What the screen did with the pictures, as the system tells it: a line for every 600 of them.
void screen_told(uint32_t id, uint64_t queued, uint64_t at, uint64_t refresh);

}  // namespace nx::nvn
