// On-device importer: the player's own keys + NSPs / XCIs (gamecard images) -> the data folder the runtime loads
//   <out>/analysis/<module>.bin   flat text|ro|data images of the ExeFS NSOs (tools/nso2bin.py's format)
//   <out>/analysis/main.npdm
//   <out>/extract/romfs/...       the RomFS, with the update's patch (BKTR) applied over the base (sparse or not)
//   <out>/.import/                progress journal (resume), the CRC index of every output file
// Everything streams (no temporary copy of a section), every RomFS block is checked against the NCA's IVFC SHA-256
// tree and every NSO segment against its hash, so a wrong key or a damaged dump stops with an error instead of
// writing garbage. Key values never reach a log line or an error message (only key names).
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace nxi {

struct InputFile {
    std::string name;  // file name (no folder): *.nsp, *.xci, *.nsz, *.xcz (or split parts .xc0 .xc1 / .xci.00 .xci.01), prod.keys, title.keys
    int fd = -1;       // readable with pread (a regular file or a SAF document descriptor); the importer does not close it
};

struct Progress {
    std::string phase;  // "scan", "unpack" (a solid NSZ), "exefs", "romfs", "verify", "done"
    uint64_t done = 0, total = 0;
    std::string item;   // file being written
};

struct Options {
    std::string out_dir;
    std::string romfs_dir;  // where the RomFS goes instead of <out>/extract/romfs (an SD card); also what is unpacked for it
    uint64_t title_id = 0;  // the application (base) title; 0: the only one found
    bool verify_only = false;  // re-read the outputs and compare with the CRC index
    bool keep_exefs = false;   // also write the raw NSOs to <out>/exefs/ (the input of python -m recomp)
    std::atomic<bool>* cancel = nullptr;
    std::function<void(const Progress&)> on_progress;  // throttled by the caller if needed
    std::function<void(const std::string&)> on_log;
};

// 0 on success; else the error message is in `error` (no key material in it).
int run_import(const std::vector<InputFile>& inputs, const Options& opt, std::string& error);

// What one or more dumps hold, from their headers and metadata alone (a few KB read: a compressed dump is not unpacked).
struct Contents {
    uint64_t title_id = 0, update_of = 0;  // the base game's title, and the one the update is for (each region has its own)
    bool base = false, update = false;  // the program of each
    int64_t update_version = -1;        // the newest update's version number (v131072 = 1.0.3 for NieR); -1: not known
    // Signs of an update that could not be read (`update` false): its ticket or metadata is there, or some content did
    // not decrypt with these keys. "No update" is certain only without them.
    bool maybe_update = false;
    std::string report;  // for the player: every title found, what could not be read, and the files with their sizes
};
bool inspect(const std::vector<InputFile>& inputs, Contents& out, std::string& error);

// An NSZ as the NSP it was made from, written to `path` (needs no keys: an NCZ carries its own). Each NCA is checked
// against its name, which is the start of its SHA-256; those that differ are listed in `mismatched` and still written.
// opt: cancel and on_progress (phase "convert") only. 0 on success, else `error`, and nothing is left at `path`.
int nsz_to_nsp(const InputFile& nsz, const std::string& path, const Options& opt, std::vector<std::string>& mismatched,
               std::string& error);

}  // namespace nxi
