// The second of two pictures handed to the screen for one frame (NX_FRAME_GEN), on a thread of its own.
//
// Android (BufferQueueProducer::queueBuffer) lets a picture in only once the GPU has finished the one before it. With one picture a
// frame that is long done. The second of two comes right after the first, whose GPU work has just been queued: vkQueuePresentKHR then
// stood still for all of the frame's GPU time, 8 to 14 ms of the replay thread. With 9 ms of replay that is more than a frame, and the
// game lost its 60 fps although both the GPU and the replay had room.
#pragma once

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace nx::nvn {

class LatePresent {
public:
    // One at a time. `before`: waits until the picture before is done, without any lock; `present` then, with `queue` held.
    void hand_over(std::function<void()> before, std::function<void()> present, std::mutex& queue) {
        join();
        std::unique_lock lk(lock_);
        before_ = std::move(before), present_ = std::move(present), queue_ = &queue;
        busy_ = true;
        if (!running_) running_ = true, std::thread([this] { run(); }).detach();
        wake_.notify_all();
    }
    // Until the last one is with the screen: before anything else is done with the swapchain.
    void join() {
        std::unique_lock lk(lock_);
        wake_.wait(lk, [&] { return !busy_; });
    }

private:
    void run() {
        std::unique_lock lk(lock_);
        for (;;) {
            wake_.wait(lk, [&] { return busy_; });
            lk.unlock();
            before_();
            {
                std::lock_guard queue(*queue_);
                present_();
            }
            lk.lock();
            busy_ = false;
            wake_.notify_all();
        }
    }
    std::mutex lock_;
    std::condition_variable wake_;
    std::function<void()> before_, present_;
    std::mutex* queue_ = nullptr;
    bool busy_ = false, running_ = false;
};

}  // namespace nx::nvn
