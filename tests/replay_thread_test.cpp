// The replay thread beside a game that waits for compute results: nvn_worker.cpp, nvn_frames.cpp, nvn_written.cpp,
// nvn_dedup.cpp and the copy threads as they are, over a fake Vulkan whose GPU is a thread that runs the recorded
// commands. Each frame a compute shader adds 1 to every word of a buffer that is carried from frame to frame, a draw
// checks its vertices, and the game, two frames ahead, waits on a sync before it reads the results and writes the
// vertices of the next frame. Meant for -fsanitize=thread, with NX_REPLAY_THREAD=0 and 1:
//   g++ -std=c++20 -O1 -g -w -fsanitize=thread -pthread -Iruntime/include -Iruntime/src -Iruntime/src/nvn
//       -I<Vulkan headers> tests/replay_thread_test.cpp runtime/src/nvn/nvn_{worker,frames,written,dedup,janitor,copy_threads,index_ahead}.cpp
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include "nvn_copy_threads.h"
#include "nvn_draw_state.h"
#include "nvn_lean_results.h"
#include "platform.h"

// ---- a Vulkan of host memory ----------------------------------------------------------------------------------------
namespace {
struct FakeBuffer {
    uint64_t size = 0;
    uint8_t* bytes = nullptr;
};
struct FakeFence {
    std::atomic<bool> signaled{false};
};
using Commands = std::vector<std::function<void()>>;
struct Queued {
    Commands commands;
    FakeFence* fence;
};
std::mutex g_gpu_queue_lock;
std::condition_variable g_gpu_cv, g_fence_cv;
std::deque<Queued>& g_gpu_queue = *new std::deque<Queued>;
std::atomic<int> g_errors{0};
int g_gpu_us = 0;

template <class T, class H>
T* of(H h) { return reinterpret_cast<T*>(h); }

void gpu() {
    for (;;) {
        Queued q;
        {
            std::unique_lock lk(g_gpu_queue_lock);
            g_gpu_cv.wait(lk, [] { return !g_gpu_queue.empty(); });
            q = std::move(g_gpu_queue.front());
            g_gpu_queue.pop_front();
        }
        for (auto& c : q.commands) c();
        // A frame has eight commands: the dispatch, six draws and the copy of the results for the next frame.
        std::this_thread::sleep_for(std::chrono::microseconds(g_gpu_us * int(q.commands.size()) / 8));
        {
            std::lock_guard lk(g_gpu_queue_lock);
            q.fence->signaled = true;
        }
        g_fence_cv.notify_all();
    }
}
void error(const char* what, unsigned long long a, unsigned long long b) {
    if (g_errors++ < 10) std::printf("ERROR: %s (%llu, %llu)\n", what, a, b);
}
}  // namespace

namespace nx {
void log(const char* fmt, ...) {
    static const bool on = std::getenv("TEST_LOG") != nullptr;
    if (!on) return;
    va_list a;
    va_start(a, fmt);
    std::vprintf(fmt, a);
    std::printf("\n");
    va_end(a);
}
namespace plat {
void yield() { std::this_thread::yield(); }
void set_thread_name(const char*) {}
void place_fast_cores() {}
void place_middle_cores() {}
void put_thread_first(int) {}
void perf_hint_thread() {}
void write_watch_remove(uint64_t) {}
void thread_counters(uint64_t& ns, long*, long*) { ns = 0; }
uint64_t window_generation() { return 1; }
bool window_minimized() { return false; }
uint64_t monotonic_ns() {
    return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
}
}  // namespace plat

namespace vk {
#define FAKE(name, ...) PFN_##name p_##name = [] __VA_ARGS__
FAKE(vkCreateBuffer, (VkDevice, const VkBufferCreateInfo* i, const VkAllocationCallbacks*, VkBuffer* b) -> VkResult {
    *b = VkBuffer(new FakeBuffer{i->size, new uint8_t[i->size]()});
    return VK_SUCCESS;
});
FAKE(vkAllocateMemory, (VkDevice, const VkMemoryAllocateInfo*, const VkAllocationCallbacks*, VkDeviceMemory* m) -> VkResult {
    *m = VkDeviceMemory(new FakeBuffer*(nullptr));
    return VK_SUCCESS;
});
FAKE(vkBindBufferMemory, (VkDevice, VkBuffer b, VkDeviceMemory m, VkDeviceSize) -> VkResult {
    *of<FakeBuffer*>(m) = of<FakeBuffer>(b);
    return VK_SUCCESS;
});
FAKE(vkMapMemory, (VkDevice, VkDeviceMemory m, VkDeviceSize, VkDeviceSize, VkMemoryMapFlags, void** p) -> VkResult {
    *p = (*of<FakeBuffer*>(m))->bytes;
    return VK_SUCCESS;
});
FAKE(vkFreeMemory, (VkDevice, VkDeviceMemory, const VkAllocationCallbacks*){});
FAKE(vkDestroyBuffer, (VkDevice, VkBuffer, const VkAllocationCallbacks*){});
FAKE(vkDestroyImage, (VkDevice, VkImage, const VkAllocationCallbacks*){});
FAKE(vkDestroyImageView, (VkDevice, VkImageView, const VkAllocationCallbacks*){});
FAKE(vkGetBufferMemoryRequirements, (VkDevice, VkBuffer b, VkMemoryRequirements* r) { *r = {of<FakeBuffer>(b)->size, 256, 1}; });
FAKE(vkGetPhysicalDeviceProperties, (VkPhysicalDevice, VkPhysicalDeviceProperties* p) {
    p->limits.minStorageBufferOffsetAlignment = p->limits.minUniformBufferOffsetAlignment = 64;
});
FAKE(vkGetPhysicalDeviceMemoryProperties, (VkPhysicalDevice, VkPhysicalDeviceMemoryProperties* p) {
    p->memoryTypeCount = 1, p->memoryTypes[0] = {~0u, 0};
});
FAKE(vkCreateFence, (VkDevice, const VkFenceCreateInfo*, const VkAllocationCallbacks*, VkFence* f) -> VkResult {
    *f = VkFence(new FakeFence);
    return VK_SUCCESS;
});
FAKE(vkResetFences, (VkDevice, uint32_t, const VkFence* f) -> VkResult {
    of<FakeFence>(*f)->signaled = false;
    return VK_SUCCESS;
});
FAKE(vkWaitForFences, (VkDevice, uint32_t n, const VkFence* f, VkBool32, uint64_t) -> VkResult {
    std::unique_lock lk(g_gpu_queue_lock);
    const bool ok = g_fence_cv.wait_for(lk, std::chrono::seconds(8), [&] {
        for (uint32_t k = 0; k < n; k++)
            if (!of<FakeFence>(f[k])->signaled) return false;
        return true;
    });
    return ok ? VK_SUCCESS : VK_TIMEOUT;
});
FAKE(vkQueueSubmit, (VkQueue, uint32_t, const VkSubmitInfo* s, VkFence f) -> VkResult {
    {
        std::lock_guard lk(g_gpu_queue_lock);
        g_gpu_queue.push_back({*of<Commands>(s->pCommandBuffers[0]), of<FakeFence>(f)});
    }
    g_gpu_cv.notify_one();
    return VK_SUCCESS;
});
FAKE(vkCreateSemaphore, (VkDevice, const VkSemaphoreCreateInfo*, const VkAllocationCallbacks*, VkSemaphore*) -> VkResult { return VK_SUCCESS; });
FAKE(vkCreateCommandPool, (VkDevice, const VkCommandPoolCreateInfo*, const VkAllocationCallbacks*, VkCommandPool* p) -> VkResult {
    *p = VkCommandPool(new std::vector<Commands*>);
    return VK_SUCCESS;
});
FAKE(vkAllocateCommandBuffers, (VkDevice, const VkCommandBufferAllocateInfo* i, VkCommandBuffer* c) -> VkResult {
    for (uint32_t k = 0; k < i->commandBufferCount; k++) {
        auto* made = new Commands;
        of<std::vector<Commands*>>(i->commandPool)->push_back(made);
        c[k] = VkCommandBuffer(made);
    }
    return VK_SUCCESS;
});
FAKE(vkResetCommandPool, (VkDevice, VkCommandPool p, VkCommandPoolResetFlags) -> VkResult {
    for (Commands* c : *of<std::vector<Commands*>>(p)) c->clear();
    return VK_SUCCESS;
});
FAKE(vkResetCommandBuffer, (VkCommandBuffer, VkCommandBufferResetFlags) -> VkResult { return VK_SUCCESS; });
FAKE(vkBeginCommandBuffer, (VkCommandBuffer, const VkCommandBufferBeginInfo*) -> VkResult { return VK_SUCCESS; });
FAKE(vkEndCommandBuffer, (VkCommandBuffer) -> VkResult { return VK_SUCCESS; });
FAKE(vkResetDescriptorPool, (VkDevice, VkDescriptorPool, VkDescriptorPoolResetFlags) -> VkResult { return VK_SUCCESS; });
FAKE(vkAllocateDescriptorSets, (VkDevice, const VkDescriptorSetAllocateInfo*, VkDescriptorSet*) -> VkResult { return VK_SUCCESS; });
FAKE(vkCmdPipelineBarrier, (VkCommandBuffer, VkPipelineStageFlags, VkPipelineStageFlags, VkDependencyFlags, uint32_t,
                           const VkMemoryBarrier*, uint32_t, const VkBufferMemoryBarrier*, uint32_t, const VkImageMemoryBarrier*){});
FAKE(vkCmdDispatchIndirect, (VkCommandBuffer, VkBuffer, VkDeviceSize){});
FAKE(vkCmdFillBuffer, (VkCommandBuffer, VkBuffer, VkDeviceSize, VkDeviceSize, uint32_t){});
FAKE(vkCmdCopyBuffer, (VkCommandBuffer c, VkBuffer from, VkBuffer to, uint32_t, const VkBufferCopy* r) {
    of<Commands>(c)->push_back([=, r = *r] {
        std::memcpy(of<FakeBuffer>(to)->bytes + r.dstOffset, of<FakeBuffer>(from)->bytes + r.srcOffset, r.size);
    });
});
}  // namespace vk

namespace nvn {
static std::recursive_mutex g_gpu;
bool g_draw_untrimmed = false;
std::recursive_mutex& gpu_lock() { return g_gpu; }
VkDevice vk_device() { return VK_NULL_HANDLE; }
VkQueue vk_queue() { return VK_NULL_HANDLE; }
std::mutex& queue_lock() { static std::mutex m; return m; }
VkPhysicalDevice vk_physical() { return VK_NULL_HANDLE; }
uint32_t memory_type(uint32_t, VkMemoryPropertyFlags) { return 0; }
bool gpu_is_integrated() { return true; }
bool exp_no_write_backs() { return false; }
uint32_t index_size(uint32_t) { return 2; }
MemoryPool* pool_at_gpu(uint64_t, uint64_t*) { return nullptr; }
std::shared_ptr<CmdList> command_list(uint64_t) { return nullptr; }
VkIndexType vk_index_type(uint32_t) { return VK_INDEX_TYPE_UINT16; }
VkFormat vk_vertex_format(uint32_t) { return VK_FORMAT_UNDEFINED; }
uint32_t vk_block_bytes(VkFormat) { return 4; }
uint64_t hash_memory(const uint8_t*, uint64_t) { return 0; }
void forget_image_views(const GpuImage&) {}
int perf_early_parts() { static const int n = std::getenv("NX_EARLY_SUBMIT") ? std::atoi(std::getenv("NX_EARLY_SUBMIT")) : 0; return n; }
void gpu_busy_log(uint64_t) {}
uint32_t upload_memory_type(uint32_t) { return 0; }
int perf_skip_hidden() { return 0; }
bool perf_keep_trusted() { return false; }
std::atomic<int> g_lean{0};  // NX_LEAN_RESULTS; 9: another every 37 frames
int perf_lean_results() { return g_lean; }
bool perf_keep_uploads() { return std::getenv("NX_KEEP_UPLOADS") != nullptr; }
void gpu_busy_retired(uint32_t, uint32_t, bool, uint64_t) {}
void gpu_busy_part_begin(uint32_t, uint32_t, VkCommandBuffer) {}
void gpu_busy_part_end(uint32_t, uint32_t, VkCommandBuffer) {}
void gpu_trail_retired(uint32_t) {}
void rows_retired(uint64_t) {}
void gpu_trail_begin(uint32_t, VkCommandBuffer) {}
void gpu_trail_mark(VkCommandBuffer, const std::string&) {}
void pass_end_only(VkCommandBuffer, int) {}
void draw_end_rendering(VkCommandBuffer, int) {}
void pass_end_for_buffers(VkCommandBuffer, int) {}
bool descriptor_layout_counts(VkDescriptorSetLayout, uint32_t (&)[16]) { return true; }
VkDescriptorPool make_descriptor_pool() { return VK_NULL_HANDLE; }
std::shared_ptr<CmdList> submit_command_list(uint64_t) { return nullptr; }
void gpu_hung(const char* why) { std::printf("the GPU hung: %s\n", why), std::fflush(stdout), std::_Exit(3); }
Upload upload_alloc(uint64_t size, uint64_t align) { return frame_upload_alloc(size, align); }
Upload upload(const void* p, uint64_t size, uint64_t align) {
    Upload u = upload_alloc(size, align);
    std::memcpy(u.ptr, p, size);
    return u;
}
namespace replay {
State g_state;
const uint8_t* guest_bytes(uint64_t a) { return reinterpret_cast<const uint8_t*>(a); }
bool cache_upload(const uint8_t*, uint64_t, uint64_t, uint64_t, Upload&) { return false; }
void trace_nan_write_back(const uint8_t*, const uint8_t*, uint64_t) {}
}  // namespace replay
}  // namespace nvn
}  // namespace nx

using namespace nx::nvn;
using namespace nx::nvn::replay;

namespace {

constexpr uint32_t kWords = 80000, kVertexBytes = 600000, kMaxBuffered = 3;
uint32_t g_buffered = 3;  // frames in flight: the game waits for the one that many before (NieR: 2)
int g_replay_us = 0, g_game_us = 0;
std::vector<uint32_t>& g_results = *new std::vector<uint32_t>(kWords);  // guest memory the compute shader works on
std::vector<uint32_t>& g_vertices = *new std::vector<uint32_t>(kMaxBuffered * kVertexBytes / 4);

// A second range: the compute shader adds 1 to its first words, and the CPU writes another one now and then.
constexpr uint32_t kSmallWords = 40000, kCounted = 1000, kOften = 700;
std::vector<uint32_t>& g_mixed = *new std::vector<uint32_t>(kSmallWords);

const uint8_t* bytes(const void* p) { return static_cast<const uint8_t*>(p); }

void replay_frame(uint32_t frame) {
    std::lock_guard lk(gpu_lock());
    free_retired_images(frame_completed());
    VkCommandBuffer cb = frame_begin(true);
    dedup_reset(), written_reset();
    static const int lean = std::getenv("NX_LEAN_RESULTS") ? std::atoi(std::getenv("NX_LEAN_RESULTS")) : 1;
    g_lean = lean == 9 ? int(frame / 37 % 3) : lean;
    auto* commands = of<Commands>(cb);
    // Its draws count as 100 each; the parts of NX_EARLY_SUBMIT are queued between them.
    frame_early_begin(frame * 600ull);
    uint64_t draws = frame * 600ull;
    // The dispatch: every word plus one, in place.
    const Upload r = written_bind(cb, bytes(g_results.data()), kWords * 4, kWords * 4);
    auto* words = reinterpret_cast<uint32_t*>(of<FakeBuffer>(r.buffer)->bytes + r.offset);
    commands->push_back([words, frame] {
        for (uint32_t k = 0; k < kWords; k++) {
            if (words[k] != frame) return error("the dispatch's input is not the last frame's result", words[k], frame);
            words[k]++;
        }
    });
    const uint32_t at = kCounted + frame / kOften * 7919 % (kSmallWords - kCounted);
    if (frame % kOften == 0) g_mixed[at] = frame + 1;
    const Upload m = written_bind(cb, bytes(g_mixed.data()), kSmallWords * 4, kSmallWords * 4);
    auto* mixed = reinterpret_cast<uint32_t*>(of<FakeBuffer>(m.buffer)->bytes + m.offset);
    const uint32_t delay = g_lean == 1 ? 8 : 0;  // a trusted range is checked in eight parts
    commands->push_back([mixed, frame, at, delay] {
        for (uint32_t k = 0; k < kCounted; k++)
            if (mixed[k]++ != frame) return error("the second range is not the last frame's result", mixed[k] - 1, frame);
        if (frame % kOften >= delay && mixed[at] != frame / kOften * kOften + 1) error("a CPU write is missing", mixed[at], frame);
    });
    // Draws over parts of this frame's vertices.
    const uint8_t* pool = bytes(g_vertices.data()) + frame % g_buffered * uint64_t(kVertexBytes);
    g_upload_kind = kUploadVertex;
    for (uint64_t from = 0; from < kVertexBytes; from += 100000) {
        std::this_thread::sleep_for(std::chrono::microseconds(g_replay_us / 6));
        cb = frame_early(cb, draws), commands = of<Commands>(cb), draws += 100;
        const Upload u = dedup_upload(pool + from, 100000, 100000, 16);
        const auto* v = reinterpret_cast<const uint32_t*>(of<FakeBuffer>(u.buffer)->bytes + u.offset);
        commands->push_back([v, frame] {
            for (uint32_t k = 0; k < 25000; k++)
                if (v[k] != frame) return error("a draw's vertices are of another frame", v[k], frame);
        });
    }
    g_upload_kind = kUploadOther;
    copy_join();
    written_carry(cb);
    frame_submit(VK_NULL_HANDLE, VK_NULL_HANDLE, written_take(), false);
}

void present() {
    std::lock_guard lk(gpu_lock());
    frame_acquire_semaphore();
    frame_begin(false);
    frame_submit(VK_NULL_HANDLE, VK_NULL_HANDLE, {}, false);
}

struct Sync {
    std::atomic<uint64_t> serial{0}, job{0};
};

}  // namespace

int main(int argc, char** argv) {
    const uint32_t frames = argc > 1 ? uint32_t(std::atoi(argv[1])) : 300;
    g_replay_us = argc > 2 ? std::atoi(argv[2]) : 0;
    g_game_us = argc > 3 ? std::atoi(argv[3]) : 0;
    g_gpu_us = argc > 4 ? std::atoi(argv[4]) : 0;
    if (argc > 5) g_buffered = std::clamp(std::atoi(argv[5]), 2, int(kMaxBuffered));
    std::thread(gpu).detach();
    static uint8_t* ring = new uint8_t[8 << 20];
    static FakeBuffer buffer{8 << 20, ring};
    frame_init(VK_NULL_HANDLE, 0, VkBuffer(&buffer), ring, 8 << 20);
    static Sync syncs[kMaxBuffered];
    static uint64_t queued[2] = {};
    uint64_t t0 = nx::plat::monotonic_ns(), late = 0;
    for (uint32_t frame = 0; frame < frames; frame++) {
        // The frame that used these vertices last (and with it every one before) is done.
        Sync& s = syncs[frame % g_buffered];
        worker_wait(s.job);
        static const bool late_results = std::getenv("NX_LATE_RESULTS") != nullptr;  // as SyncWait (nvn_queue.cpp)
        static uint64_t before = 0;
        if (uint64_t serial = s.serial) gpu_wait(late_results ? before : serial), before = serial;
        if (frame >= g_buffered + late_results) {
            // NX_LEAN_RESULTS=1 leaves large results on the GPU up to so many submits in a row (nvn_lean_results.h).
            static const char* lean = std::getenv("NX_LEAN_RESULTS");
            static const uint32_t left = !lean || std::atoi(lean) == 1 || std::atoi(lean) == 9 ? ResultsRest::kInARow : 0;
            const uint32_t newest = frame - g_buffered + 1 - late_results, least = newest - std::min(newest, left);
            if (g_results[0] < least || g_results[kWords - 1] < least) error("results missing after a wait", g_results[0], least);
        }
        std::this_thread::sleep_for(std::chrono::microseconds(g_game_us));
        for (uint32_t k = 0; k < kVertexBytes / 4; k++) g_vertices[frame % g_buffered * (kVertexBytes / 4) + k] = frame;
        worker_run([frame] { replay_frame(frame); });
        worker_wait(queued[frame % 2]);
        queued[frame % 2] = worker_run([] { present(); });
        s.job = worker_run([&s] { s.serial = gpu_serial(); });
    }
    worker_finish();
    gpu_wait(gpu_serial());
    const double ms = double(nx::plat::monotonic_ns() - t0) / 1e6 / frames;
    for (uint32_t k = 0; k < kWords; k++)
        if (g_results[k] != frames) { error("the last results", g_results[k], frames); break; }
    for (uint32_t k = 0; k < kCounted; k++)
        if (g_mixed[k] != frames) { error("the second range's last results", g_mixed[k], frames); break; }
    for (uint32_t f = 0; f < frames; f += kOften)
        if (const uint32_t k = kCounted + f / kOften * 7919 % (kSmallWords - kCounted); g_mixed[k] != f + 1) error("a CPU write was lost", g_mixed[k], f + 1);
    if (std::getenv("TEST_LOG")) written_log();
    std::printf("%s: %u frames with the replay %s, %.2f ms per frame\n", g_errors ? "FAILED" : "ok", frames,
                worker_on() ? "on its own thread" : "in the game's thread", ms);
    std::fflush(stdout);
    std::_Exit(g_errors ? 1 : 0);  // the threads never end
}
