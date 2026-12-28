// One line of the log for every frame while the general test (NX_PERF_TEST=4) is on: what a frame that came late had more
// of than those around it. Nothing here changes what is drawn.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace nx::nvn {

enum class RowSum {
    PresentNs,      // acquiring, recording and queueing the present
    InlineBytes,    // copied by the replay itself, not by the helpers
    JoinNs,         // the replay waited for the helpers' copies
    Textures, TextureBytes,
    Pipelines, PipelineNs,          // made by the replay
    PipelineWaits, PipelineWaitNs,  // made by a worker, and waited for
    Reads, ReadBytes,               // the game's files
    // The game's thread that presents: its frames without the pacing, of them waiting for the replay (its results, and a present
    // that is still queued), and the pacing.
    GameNs, GameWaitNs, GamePresentWaitNs, GamePaceNs,
    kCount
};
inline std::array<std::atomic<uint64_t>, size_t(RowSum::kCount)> g_row_sums{};
// From any thread, whether the test is on or not.
inline void row_add(RowSum what, uint64_t n) { g_row_sums[size_t(what)].fetch_add(n, std::memory_order_relaxed); }

struct RowReplay {  // of one submit
    uint64_t draws = 0, replay_ns = 0, cpu_ns = 0, interrupted = 0, upload_bytes = 0;
};
struct RowHidden {  // of one submit (nvn_skip_hidden.cpp)
    uint32_t drawn[3] = {}, left_out[3] = {};  // the depth before the scene, the scene, shadow maps
    uint32_t tests = 0, appeared = 0, came_in = 0;
    bool show_all = false, more_tests = false;
};
struct RowPasses {  // milliseconds of the GPU
    float shadow = 0, depth = 0, scene = 0, effects = 0, outside = 0;
};

void row_camera(const float eye[3], const float look[3]);  // from any thread

// On the replaying thread, under the GPU lock.
void rows_begin(uint64_t serial);  // of a submit; the one before is over
void rows_replayed(const RowReplay& r);
void rows_hidden(const RowHidden& h);
void rows_gpu(uint64_t ns);        // these two: of the submit that is being retired
void rows_passes(const RowPasses& p);
void rows_retired(uint64_t serial);
bool rows_ended();  // true once, when the last row was taken

}  // namespace nx::nvn
