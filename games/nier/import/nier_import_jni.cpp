// The import on the phone (libnierimport.so, loaded by ImportActivity in its own process ":import"): the player's base
// game (XCI or NSP, or the compressed XCZ or NSZ) and update 1.0.3 (NSP or NSZ) with their keys -> the data folder the NCE build reads, then the shaders:
//   1. nxi::run_import: <data>/extract/romfs (the RomFS with the update applied) and <data>/exefs/{main,sdk}, checked
//      to be update 1.0.3 (main's build ID)
//   2. the shaders out of extract/romfs/data000.cpk (nier_shaders.cpp)
//   3. translated to SPIR-V (libspirvharness.so: NieR's shader translator built with NativeAOT) into <data>/spirv
//   Importer.run(baseFd, baseName, updateFd, updateName, keysPath, titleKeysPath, dataDir, romfsDir, workDir, jobs) -> 0, or an
//   error (Importer.error())
//   (romfsDir: where the RomFS goes instead of <data>/extract/romfs, "" for there)
//   (updateFd -1: the update is in the base game's file)
//   Importer.inspect(fd, name, keysPath, titleKeysPath) -> {base, update, update's version or -1, right update, title,
//   signs of an update that could not be read}, null on
//   an error
//   Importer.toNsp(fd, name, path) -> an NSZ written as an NSP (phase 7, MiB): 0, 1 on an error, 2 when it was written
//   but some of its NCAs differ from their names (error() lists them)
//   Importer.report(the same) -> what the file holds, as text
//   Importer.progress() -> {phase, done, total}: 1 importing (MiB), 2 extracting, 3 translating, 4 finishing, 5 done,
//   6 unpacking a compressed dump (MiB; before 1, only for a solid NSZ/XCZ)
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <jni.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "nier_shaders.h"
#include "nximport.h"

namespace {

// NieR:Automata The End of YoRHa Edition (US) and the build ID of update 1.0.3's main (games/nier/game.cpp).
constexpr uint64_t kTitle = 0x010056B015FE8000ull;
constexpr int64_t kUpdate = 131072;  // update 1.0.3's version number
constexpr const char* kBuild = "3C10EC35C5EF4C36";

std::atomic<int> g_phase{0}, g_done{0}, g_total{0};
std::atomic<bool> g_cancel{false};
std::mutex g_error_lock;
std::string g_error;

using HarnessMain = int (*)(int, const char**);
using HarnessProgress = void (*)(int*, int*);
HarnessProgress g_harness_progress = nullptr;

void set_error(const std::string& e) {
    std::lock_guard lk(g_error_lock);
    g_error = e;
}

std::string jstr(JNIEnv* env, jstring s) {
    if (!s) return {};
    const char* c = env->GetStringUTFChars(s, nullptr);
    std::string out = c ? c : "";
    if (c) env->ReleaseStringUTFChars(s, c);
    return out;
}

void remove_tree(const std::string& path) {
    if (DIR* d = opendir(path.c_str())) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n == "." || n == "..") continue;
            std::string p = path + "/" + n;
            struct stat st{};
            if (lstat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) remove_tree(p);
            else unlink(p.c_str());
        }
        closedir(d);
    }
    rmdir(path.c_str());
}

int fail(const std::string& e) {
    set_error(e);
    g_phase = 0;
    return 1;
}

// main's build ID (NSO header +0x40, the first 8 bytes in hex), empty when it cannot be read.
std::string build_id(const std::string& main) {
    unsigned char id[8];
    int fd = open(main.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return {};
    bool ok = pread(fd, id, 8, 0x40) == 8;
    close(fd);
    if (!ok) return {};
    char hex[17];
    for (int i = 0; i < 8; i++) std::snprintf(hex + 2 * i, 3, "%02X", id[i]);
    return hex;
}

// Is this update the one the port is made for? The version number is known for the US/EU/JP title only.
bool right_update(const nxi::Contents& c) {
    return c.update && (c.update_of != kTitle || c.update_version < 0 || c.update_version == kUpdate);
}

int run(int base_fd, const std::string& base_name, int update_fd, const std::string& update_name, const std::string& keys,
        const std::string& title_keys, const std::string& data_dir, const std::string& romfs_dir, const std::string& work_dir,
        int jobs) {
    g_phase = 1, g_done = 0, g_total = 0, g_cancel = false;
    set_error("");
    // 1. the game with its update, written where the NCE build reads it
    std::vector<nxi::InputFile> in;
    in.push_back({base_name, base_fd});
    if (update_fd >= 0) in.push_back({update_name, update_fd});
    int kfd = open(keys.c_str(), O_RDONLY | O_CLOEXEC);
    if (kfd < 0) return fail("cannot read prod.keys");
    in.push_back({"prod.keys", kfd});
    int tfd = title_keys.empty() ? -1 : open(title_keys.c_str(), O_RDONLY | O_CLOEXEC);
    if (tfd >= 0) in.push_back({"title.keys", tfd});
    nxi::Contents found;
    std::string why;
    if (nxi::inspect(in, found, why)) {  // else the import itself says what is wrong
        const bool other = found.base && found.update && found.title_id != found.update_of;
        char ids[128];
        std::snprintf(ids, sizeof ids, "%016llX, and this game needs %016llX", (unsigned long long)(found.update_of | 0x800),
                      (unsigned long long)(found.title_id | 0x800));
        if (other) why = std::string("the update is for another region's copy of the game: it is ") + ids;
        else if (!found.update && found.maybe_update) why = "part of the file cannot be read with these keys, so its update was not found (see What's inside)";
        else if (!found.update) why = "no update found: the port needs update 1.0.3 (v131072) with the base game";
        else if (!right_update(found))
            why = "the update is v" + std::to_string(found.update_version) + ", and the port needs 1.0.3 (v131072)";
        if (other || !found.update || !right_update(found)) {
            close(kfd);
            if (tfd >= 0) close(tfd);
            return fail(why);
        }
    }
    nxi::Options opt;
    opt.out_dir = data_dir;
    opt.romfs_dir = romfs_dir;
    opt.title_id = 0;  // accept any regional base/update pair (010056B015FE8000 US/EU/JP, 0100B8E016F76000 Asia)
    opt.keep_exefs = true;
    opt.cancel = &g_cancel;
    opt.on_progress = [](const nxi::Progress& p) {
        g_phase = p.phase == "unpack" ? 6 : 1;
        g_done = int(p.done >> 20);
        g_total = int(p.total >> 20);
    };
    std::string err;
    int rc = nxi::run_import(in, opt, err);
    close(kfd);
    if (tfd >= 0) close(tfd);
    if (rc != 0) return fail(err);
    std::string id = build_id(data_dir + "/exefs/main");
    if (id.empty()) return fail("the import wrote no exefs/main");
    // 2. the shaders out of the game
    g_phase = 2, g_done = 0, g_total = 0;
    remove_tree(work_dir);
    mkdir(work_dir.c_str(), 0700);
    const std::string extracted = work_dir + "/shaders";
    long blocks = nier::extract_shaders((romfs_dir.empty() ? data_dir + "/extract/romfs" : romfs_dir) + "/data000.cpk", extracted,
                                        [](int d, int t) { g_done = d, g_total = t; }, err);
    if (blocks < 0) return fail(err);
    // 3. translated (the harness counts its own progress)
    g_phase = 3, g_done = 0, g_total = int(blocks);
    void* lib = dlopen("libspirvharness.so", RTLD_NOW);
    if (!lib) return fail(std::string("the shader translator is missing: ") + dlerror());
    auto harness = reinterpret_cast<HarnessMain>(dlsym(lib, "spirv_harness_main"));
    g_harness_progress = reinterpret_cast<HarnessProgress>(dlsym(lib, "spirv_harness_progress"));
    if (!harness || !g_harness_progress) return fail("the shader translator is incomplete");
    const std::string out_new = data_dir + "/spirv.new";
    remove_tree(out_new);
    std::string jobs_s = std::to_string(jobs > 0 ? jobs : 4);
    const char* args[] = {"--batch", extracted.c_str(), "--out", out_new.c_str(), "--jobs", jobs_s.c_str(), "--no-val"};
    rc = harness(int(sizeof args / sizeof args[0]), args);
    if (rc != 0) return fail("the shader translation failed (code " + std::to_string(rc) + ")");
    // 4. in place of the old set; a note of what it was made from
    g_phase = 4;
    const std::string out = data_dir + "/spirv", old = data_dir + "/spirv.old";
    remove_tree(old);
    rename(out.c_str(), old.c_str());
    if (rename(out_new.c_str(), out.c_str()) != 0) return fail("cannot write " + out);
    remove_tree(old);
    remove_tree(work_dir);
    if (FILE* f = std::fopen((out + "/import.txt").c_str(), "w")) {
        std::fprintf(f, "%s\n%s\n%s\n%ld shaders\n", base_name.c_str(), update_name.c_str(), id.c_str(), blocks);
        std::fclose(f);
    }
    g_phase = 5;
    return 0;
}

}  // namespace

extern "C" {

JNIEXPORT jint JNICALL Java_io_github_nierrecomp_Importer_run(JNIEnv* env, jclass, jint base_fd, jstring base_name,
                                                              jint update_fd, jstring update_name, jstring keys,
                                                              jstring title_keys, jstring data_dir, jstring romfs_dir,
                                                              jstring work_dir, jint jobs) {
    return run(base_fd, jstr(env, base_name), update_fd, jstr(env, update_name), jstr(env, keys), jstr(env, title_keys),
               jstr(env, data_dir), jstr(env, romfs_dir), jstr(env, work_dir), jobs);
}

JNIEXPORT jint JNICALL Java_io_github_nierrecomp_Importer_toNsp(JNIEnv* env, jclass, jint fd, jstring name, jstring path) {
    g_phase = 7, g_done = 0, g_total = 0, g_cancel = false;
    nxi::Options opt;
    opt.cancel = &g_cancel;
    opt.on_progress = [](const nxi::Progress& p) { g_done = int(p.done >> 20), g_total = int(p.total >> 20); };
    std::vector<std::string> bad;
    std::string err;
    const int rc = nxi::nsz_to_nsp({jstr(env, name), fd}, jstr(env, path), opt, bad, err);
    for (auto& b : bad) err += (err.empty() ? "" : ", ") + b;
    set_error(err);
    return rc ? 1 : bad.empty() ? 0 : 2;
}

static bool look(JNIEnv* env, jint fd, jstring name, jstring keys, jstring title_keys, nxi::Contents& c) {
    std::vector<nxi::InputFile> in{{jstr(env, name), fd}};
    const int kfd = open(jstr(env, keys).c_str(), O_RDONLY | O_CLOEXEC), tfd = open(jstr(env, title_keys).c_str(), O_RDONLY | O_CLOEXEC);
    if (kfd >= 0) in.push_back({"prod.keys", kfd});
    if (tfd >= 0) in.push_back({"title.keys", tfd});
    std::string err;
    const bool ok = nxi::inspect(in, c, err);
    if (kfd >= 0) close(kfd);
    if (tfd >= 0) close(tfd);
    set_error(err);
    return ok;
}

JNIEXPORT jstring JNICALL Java_io_github_nierrecomp_Importer_report(JNIEnv* env, jclass, jint fd, jstring name, jstring keys,
                                                                    jstring title_keys) {
    nxi::Contents c;
    const bool ok = look(env, fd, name, keys, title_keys, c);
    if (!ok) {
        std::lock_guard lk(g_error_lock);
        c.report = g_error + "\n" + c.report;
    }
    for (char& ch : c.report)  // file names from the dump: only what NewStringUTF takes
        if (uint8_t(ch) >= 0x80 || (uint8_t(ch) < 0x20 && ch != '\n')) ch = '?';
    return env->NewStringUTF(c.report.c_str());
}

JNIEXPORT jlongArray JNICALL Java_io_github_nierrecomp_Importer_inspect(JNIEnv* env, jclass, jint fd, jstring name,
                                                                        jstring keys, jstring title_keys) {
    nxi::Contents c;
    if (!look(env, fd, name, keys, title_keys, c)) return nullptr;
    const jlong v[6] = {c.base, c.update, c.update_version, right_update(c) && c.title_id == c.update_of, jlong(c.title_id), c.maybe_update};
    jlongArray a = env->NewLongArray(6);
    env->SetLongArrayRegion(a, 0, 6, v);
    return a;
}

JNIEXPORT jintArray JNICALL Java_io_github_nierrecomp_Importer_progress(JNIEnv* env, jclass) {
    int v[3] = {g_phase.load(), g_done.load(), g_total.load()};
    if (v[0] == 3 && g_harness_progress) g_harness_progress(&v[1], &v[2]);
    jintArray a = env->NewIntArray(3);
    env->SetIntArrayRegion(a, 0, 3, v);
    return a;
}

JNIEXPORT jstring JNICALL Java_io_github_nierrecomp_Importer_error(JNIEnv* env, jclass) {
    std::lock_guard lk(g_error_lock);
    return env->NewStringUTF(g_error.c_str());
}

JNIEXPORT void JNICALL Java_io_github_nierrecomp_Importer_cancel(JNIEnv*, jclass) { g_cancel = true; }

}  // extern "C"
