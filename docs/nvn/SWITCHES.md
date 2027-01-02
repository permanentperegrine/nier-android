# Runtime switches (environment variables)

Every switch below works on the normal build, no rebuild needed. Moved here from [DEBUG.md](DEBUG.md) (700-line
rule); the bugs each one helped find are in DEBUG.md and [DEBUG-2.md](DEBUG-2.md). Player-facing ones are also in the
README.

| Variable | What it does | Code |
|---|---|---|
| `NX_LOG=<file>` | runtime log (use `private/wonder/nx.log`) | runtime |
| `NX_DUMP_FRAMES=N` | every Nth presented window texture → `private/wonder/frames/NNNNN.ppm` | nvn_vk.cpp |
| `NX_DUMP_TEXTURES=<hex>,<hex>` | at the same frames, those `NVNtexture*` are read back too → `NNNNN_<texture>.ppm` (blitted to RGBA8) | nvn_debug.cpp |
| `NX_DUMP_RAW=1` | with the above: texels as stored → `.raw` (u32 width, height, VkFormat, then 4-byte texels) | nvn_debug.cpp |
| `NX_DUMP_ON_TARGET=<hex>` | dump `NX_DUMP_TEXTURES` right after the submit that draws into that texture (every `NX_DUMP_FRAMES`-th such draw), before later frames overwrite them | nvn_draw.cpp, nvn_vk.cpp |
| `NX_TRACE_DRAWS=<first>` | logs 80 replayed draws from draw number `<first>`: shaders, targets, textures (handle:texture, size, format, `rt` = GPU-written), fragment `c3` contents, blend/mask/logic op, viewport/scissor/cull, depth | nvn_draw.cpp |
| `NX_TRACE_TARGET=<hex>` | with `NX_TRACE_DRAWS`: only draws into that color target | nvn_draw.cpp |
| `NX_TRACE_TEXTURES=1` | every `nvnTextureInitialize`: target, format, size, levels, flags, storage size, block height, swizzle | nvn_objects.cpp |
| `NX_NVN_LISTS=1` | per ended command list (a window of 200): commands, draws, calls, the caller; per submit (5 frames): handles | nvn_cmd.cpp, nvn_queue.cpp |
| `NX_NVN_STATES=1` | decoded state objects and samplers as they are bound | nvn_state.cpp, nvn_sampler.cpp |
| `NX_DUMP_SHADER_MISSES=1` | writes shader blocks that have no SPIR-V yet (to translate offline) | nvn_shaders.cpp |
| `NX_NVN_REAL=1` | records every proc's real driver address in `nvn_trace.txt` | nvn_trace.cpp |
| `NX_TRACE_SKIN=1` | the first draws of every vertex shader with an integer vertex input (skinned models): input formats and streams, vertex uniform blocks, the first vertices' bone indices and the bone rows of c8 they select | nvn_draw_trace.cpp |
| `NX_TRACE_SKINLISTS=1` | follows command lists that bind skinned programs: recorded (handle, command buffer), called, replayed; dumps the first ones' commands (`P<vs>` binds, `*` skinned, `D` draws, `C<handle>(cmds/draws/programs)` calls, `GONE` for a handle already dropped) | nvn_cmd.cpp |
| `NX_INT_ATTRIBS=0` | turns off the integer vertex input patch (on by default since #26) | nvn_pipeline.cpp |
| `NX_ZERO_DRAWS=1` | every draw inside an occlusion query; every 300 frames lists the `vs fs` shader pairs whose draws never passed a single sample (what the scene draws but we lose) | nvn_debug.cpp |
| `NX_GPU_PROFILE=1` | GPU time per render pass (timestamps at pass starts), top 10 labels every 60 frames: `ms/frame WxH L<level> fs <hash>` | nvn_debug.cpp |
| `NX_DIRECT_LOOKUPS=0` | uniform reads at a computed address pick their component at run time, as the translator wrote them, instead of being given the one it always is; `2`: that, but each float still read from an address of its own instead of once per row (1, default); can change during play, pipelines are then made again (android-perf/THOR-2612.md) | nvn_spirv_lookup.cpp |
| `NX_LEAN_RECORDING=0` | each frame's command list grows from nothing, and every state object is decoded through the SDK driver's getters again (1, default: the lists' memory is used again, and states are known by their bytes, with samples checked against the driver); can change during play | nvn_cmd.cpp, nvn_state.cpp, nvn_state_table.h |
| `NX_HANG_DIAGNOSIS=1`, `2` | for a GPU that stops: `1` a timestamp and the draws of each pass, so that the log names the pass; `2` the G-buffer pass is also cut where its shaders change, so that it names a few draws (~0.7 ms of the GPU and ~0.5 W on a Thor). 0 (default): only what the driver says. Can change during play; the performance tests note the passes whatever this says. Up to 1.0.1 it was `NX_GPU_TRAIL` and `NX_GPU_TRAIL_SPLIT`, on by default | nvn_gpu_trail.cpp |
| `NX_LEAN_CALLS=0` | the game's `nvnCommandBuffer*` calls save every register on their way out of the game's code again (1, default: only what such a call may need); can change during play; native execution only | nce.cpp, nce.h |
| `NX_STILL_LIGHT=0` | NieR searches every part of the level for changes of the indirect light in every update again (1, default: not where everything the search reads is as when it last found nothing); can change during play | games/nier/lighting.cpp, still_light.h |
| `NX_QUICK_WAKE=1` | the game's threads sleep each in a word of its own, posted once the kernel lock is free (0, default: in condition variables, woken while it is held). No gain measured on a Thor; can change during play | kernel.cpp, parking.h |
| `NX_FAR_DETAIL=1` | things more than 25 m and three times their own radius away take the simpler ones of the game's own versions sooner, as if 0.6 of their size; none vanishes sooner for it (0, default: the game's choice); not in the public build, and only from config.txt; can change during play; native execution only | games/nier/far_detail.cpp, nvn_far_detail.h |
| `NX_CLEARS_V2=1` | clears wait for the pass that draws on their targets and become its load operations, whatever runs in between (live; launcher, off: no gain on a Thor) | nvn_clears.cpp |
| `NX_IMAGE_STORAGE=0` | colour images without storage usage, which may keep Adreno's framebuffer compression (launcher, off for NieR; from the next start) | nvn_image.cpp |
| `NX_SHOW_LESS=1` | with `NX_SKIP_HIDDEN`: when 4 to 11 hidden objects come into view at once, those left out are tested twice as often for the next 12 submits; without it (0, default; 1 in the modes "Balanced", "Smoothest" and "Full 1080p") everything is drawn for as long. From 12 on everything is drawn either way. Can change during play | nvn_skip_hidden.cpp |
| `NX_EVEN_PACING=1` | pictures are shown in line (FIFO) and the game follows the screen's clock: each stays as long as the others. Off (0, default; on in every performance mode but "Standard"): each as soon as it is ready (MAILBOX), where one is now and then skipped and another shown twice. Up to about a frame more delay. Can change during play | nvn_even_pacing.cpp, nvn_vk.cpp |
| `NX_PASS_BARRIER_NARROW=1` | after a render pass only the next one's pixels wait for it, not its vertices, which Adreno 7xx can then sort meanwhile. A draw whose vertices read a rendered picture, and a pass whose shaders wrote memory, still wait whole. Off (0, default): another game once showed a black band with it (live; launcher) | nvn_draw.cpp |
| `NX_AWAY_PAUSE=0` | the game goes on while the screen is off or another app is open, and its compressed memory comes back page by page. 1 (default): it stands still, except in films, and its memory is brought back at once (live; launcher) | nvn_queue.cpp, memory_wake.cpp |
| `NX_FRAME_GEN=1` | a made-up picture between every two of the game's, for 120 pictures a second at 60 fps on a 120 Hz screen; pictures are shown in line, as with `NX_EVEN_PACING`. About half a frame more delay, more GPU work; paused for stretches in which the game would lose its rate. Off (0, default). Needs `VK_GOOGLE_display_timing`. Can change during play | nvn_framegen.cpp, nvn_framegen_budget.h, nvn_even_pacing.cpp, nvn_vk.cpp |
| `NX_DEPTH_WRITE=pipeline`, `dynamic` | depth writes fixed in each pipeline (default) or set for each draw (default on Turnip); only with `NX_SKIP_HIDDEN` possible | nvn_skip_hidden.cpp |
| `NX_DISABLE_BLOOM=1` | no glow around bright things (0, default: the game's bloom). NieR: the picture its bloom ends in is cleared to black instead; the steps before it still run, so hardly any time is saved. Other games: draws into mip levels above 0 are left out, which is where P5R has its bloom. Can change during play | nvn_bloom.h, nvn_draw.cpp |
| `NX_LEAN_RESULTS=3` | as 1, but every compute result goes to guest memory in every submit (1: large ones that the next submit goes on with, every fourth) | nvn_written.cpp, nvn_lean_results.h |
| `NX_LEAN_RESULTS=0` | compute results go back to guest memory and on to the next submit with every copy they used to take; `2`: without those, but all bytes compared with guest memory in every submit, also of ranges that were right 600 times in a row (1, default: an eighth in turn); can change during play. `NX_LOG_WB_SIZE` needs 0 | nvn_written.cpp, nvn_lean_results.h |
| `NX_UPSCALE=1`, `2`, `3` | the finished 3D scene enlarged into the window texture with FSR 1, with FSR 1 without its sharpening, or in one pass after Snapdragon GSR 1, instead of the game's linear copy (0, default; NieR's launcher: 3 on Adreno GPUs); can change during play. `NX_UPSCALE_SHARP=<stops>`: 0 the sharpest, 0.6 by default | nvn_upscale.cpp |
| `NX_SKIP_FS=<hash>,<hash>` | drops draws with those fragment shaders (measure what they cost, or hide a broken one) | nvn_draw.cpp |
| `NX_INPUT_SCRIPT="<s>:<button>:<hold s>;..."` | presses buttons at times after the first pad read (A B X Y L R ZL ZR PLUS MINUS LEFT RIGHT UP DOWN; directions also push the stick) | input_script.cpp |
| `NX_INPUT="<frame>:<button>,..."` | older, per presented frame, 8-frame presses | hle_hid.cpp |
| `NX_TRACE_FS=1` | every file the game opens or looks for, every directory it opens, host open failures (errno); also counts reads of streamed audio (`.bwav`). Crash reports always end with the last 24 opens (DEBUG-2 #93) | hle_fs.cpp |
| `NX_HEADLESS=1` | no visible window, nothing presented; frames still render and dump (unattended runs) | platform_mac.cpp, nvn_vk.cpp |
| `NX_MEM_LIMIT_GB=<n>` | the memory guard ends the process past this footprint (default 8); `memory:` lines every 30 s | memguard_mac.cpp |
| `NX_THREAD_DUMP_AT=<s>` | once, every guest thread's call chain (frame-pointer walk) | kernel.cpp |
| `NX_TRACE_FS_HASH=<hash>` | with `NX_TRACE_DRAWS`: only draws with that fragment shader | nvn_draw.cpp |
| `NX_TRACE_COUNT=<n>` | how many draws `NX_TRACE_DRAWS` logs (default 80) | nvn_draw.cpp |
| `NX_TRACE_GLYPHS=1` | with the draw trace: the first glyph records of text draws, the atlas memory at their UVs, the sampler | nvn_draw.cpp |
| `NX_SWAP_FS=<from>:<to>` | draws with fragment shader `<from>` use `<to>` (already loaded): shows what a draw covers | nvn_draw.cpp |
| `NX_SNAP_DRAWS=<n>,<n>` | mid-frame snapshots: colour target 0 right after those draws → `frames/00000_<draw hex>.ppm` (use `seq -f %.0f`: macOS `seq` prints big numbers in scientific notation) | nvn_debug.cpp |
| `NX_SNAP_FS=<hash>,...[@<draw>]` | snapshots after draws with those fragment shaders (8 at most), from draw `<draw>` on | nvn_draw.cpp |
| `NX_SNAP_FS_BEFORE=<hash>[@<draw>]` | snapshot of colour target 0 *before* such a draw (what a feedback pass like a tonemap reads) | nvn_draw.cpp |
| `NX_TRACE_VS_BLOCKS=1` | with the draw trace: the vertex stage's uniform blocks (camera block rows, c4..c6) | nvn_draw.cpp |
| `NX_BACK_MENU=1` | Back is left to the activity, for its menu (NieR: GameMenu.java, on by default), instead of being the minus button. What the menu changes during play is in nvn_live_settings.cpp, taken between two submits; the log has a `SETTING:` line for each | platform_android_input.cpp |
| `NX_DPAD=1` | NieR, launcher "D-pad while you play": during play the d-pad's up and down switch the camera between three distances (near, the game's, far) and right keeps the pod firing, instead of the game's shortcuts (off by default) | games/nier/dpad.cpp |
| `NX_TEXEL_LAYERS=1` | `nvnTextureWriteTexels` counts z from its view's first layer (NieR's light probes; launcher "Ambient light fix"; on by default in NieR, 0: off) | nvn_objects.cpp |
| `NX_TRACE_UPLOADS=1` | uploads of big textures, with how much of their memory is non-zero | nvn_pipeline.cpp |
| `NX_ULTRAWIDE=1\|<w>x<h>\|<a>:<b>` | ultrawide: widens the 16:9 render targets, viewports, scissors, clears and the window crop to the display's aspect (`1`: the window's, else the given one; 16:9 and narrower: off), patches the cameras' aspect (heap scan) and squeezes the UI back to 16:9. Off (unset) costs nothing. docs/nvn/studies/ultrawide-1710.md | nvn_ultrawide.cpp, nvn_draw.cpp |
| `NX_UW_CAMERA=0` | with `NX_ULTRAWIDE`: no camera patch, every geometry draw squeezed (the world shrinks to the centre: for comparison) | nvn_ultrawide.cpp, nvn_draw.cpp |
| `NX_UW_UI=learn` | with `NX_ULTRAWIDE`: squeeze only the vertex shaders seen drawing into BGRA8 UI layer targets, not every draw without depth test | nvn_draw.cpp |
| `NX_UW_NOSCALE=<hash>,..` / `NX_UW_SCALE=<hash>,..` | with `NX_ULTRAWIDE`: vertex shaders never / only these are squeezed | nvn_ultrawide.cpp |
| `NX_UW_TRACE=<first>:<count>` | with `NX_ULTRAWIDE`: one `uwdraw` line per draw (shaders, count, target, depth/blend, viewport, whether squeezed) | nvn_draw.cpp |
| `NX_UW_SCAN=<present>` | once: where guest memory holds 16/9, 9/16, 1920x1080, 1280x720 (heap and main's data), with context (`uwscan` lines) | nvn_ultrawide.cpp |

Always on: every 60 presents `nvn/vk: per frame over 60: submits, replay ms (host), GPU wait ms, present wait ms,
upload MB`.

Clear colors are logged under `NX_TRACE_DRAWS` too (`clear <texture> (WxH) to r g b a`, each pair once).

Reading dumps: `.ppm` opens in Preview. `.raw` of `VK_FORMAT_B10G11R11_UFLOAT_PACK32` (122): bits 0-10 R and 11-21 G
(5-bit exponent, 6-bit mantissa), 22-31 B (5/5); exponent 31 is Inf/NaN. A 20-line numpy script decodes it.

Shaders: `spirv-cross private/wonder/spirv/<hash>.spv --version 450` shows the translated GLSL; the hash is what
`NX_TRACE_DRAWS` prints. `private/wonder/spirv/results.tsv` has each shader's resources.

## Windows (docs/nvn/WINDOWS-PLAN.md)

| Variable | What it does | Code |
|---|---|---|
| `NX_GPU=discrete\|integrated\|<index>\|<name part>` | the Vulkan device to run on; default the first discrete GPU. Every device is logged (`nvn/vk: GPU n: ...`), then the choice | nvn_gpu_pick.cpp |
| `NX_MUTE=1` | no sound device (also implied by `NX_HEADLESS`) | platform_win.cpp, platform_mac.cpp |
| `NX_FULLSCREEN=1` | start fullscreen (F11 / Alt+Enter toggle) | platform_win.cpp |
| `NX_HANDHELD=1` | handheld mode: the game renders for 1280x720 | svc_am.cpp |
| `NX_USER=<n>` | the user the game boots into and answers as the last opened one: the n-th line of `<data root>/users.txt` (1 = the first). Users are created at "Add New User"; rename one by editing its line in `users.txt` | users.cpp, svc_account.cpp |
| `NX_ASTC_DECODE=1|linear|srgb|<hex>,...` | ASTC decoded on the CPU even where the GPU has it (all, one half, or the listed NVN formats) (compare with the hardware decoder; DEBUG-2 #69) | nvn_vk.cpp, nvn_upload.cpp |
| `NX_NO_PASS_BARRIER=1` | no barrier after render passes, as before DEBUG-2 #71 (bisecting) | nvn_draw.cpp |
| `NX_STAGING_RING=1` | big texture uploads through the upload ring, as before DEBUG-2 #72 (bisecting) | nvn_upload.cpp |
| `NX_PIPELINE_CACHE=0` | no on-disk pipeline cache (DEBUG-2 #73) | nvn_pipeline_cache.cpp |
| `NX_PIPELINED=0..4` | Windows/Android: synchronous by default; 1..4 turns pipelined fences on (macOS default; DEBUG-2 #76) | nvn_frames.cpp |
| `NX_CMD_REGION_OLD=1` | command memory keyed by the `NVNmemoryPool*` plus offset again, as before DEBUG-2 #90 (lists of one pool dropped by another's: exploded geometry); logs the first 5 such drops | nvn_cmd.cpp |
| `NX_HANDLES_OLD=1` | the command-list safety net counts every list ever recorded again, as before DEBUG-2 #91 (live lists not called for ~2^18 recordings dropped: the world map lavender with black wedges after 3+ minutes in a course) | nvn_cmd.cpp |
| `NX_KEEP_HANDLES=<n>` | the safety net's limit of live command lists (default 262144) | nvn_cmd.cpp |
| `NX_CMD_POOL_DROP=0` | command lists recorded in a memory pool stay when the pool is finalized, as before DEBUG-2 #91 (live lists then grow by thousands per course entry) | nvn_cmd.cpp |
| `NX_SNAPSHOT_MEMORY=0` | a pool slot whose texture struct was re-initialized over other memory (same target and format) samples that new texture again instead of the registered copy, as before DEBUG-2 #92 (course 1-1's background without its haze for single frames) | nvn_sets.cpp |
| `NX_FRAME_SIG=1` or `=<fs prefix>,...[+]` | one `fsig <present>` line per frame: frame time, draws, a hash of their shader order, the per-shader draw count changes, uniform blocks all zero or rewritten before the present; with prefixes, the first draw of those fragment shaders: its textures (image, size, format, last render serial) and fragment blocks; `+` also how each rendered texture's pool slot resolved (DEBUG-2 #92). Slow | nvn_draw_trace.cpp, nvn_sets.cpp |
| `NX_CMD_DROPS=1` | remembers what dropped each command list (the list recorded over it, its pool, the safety net) and tells it on each `called handle ... is unknown` line; `nvn: handles: live, queued, dropped by ...` is logged every 4096 lists either way | nvn_cmd.cpp |
| `NX_CHECK_VERTS=1` | logs draws that fetch vertices or instances past their bound vertex buffer range (vs/fs, indices, bound size; DEBUG-2 #90) | nvn_written.cpp |
