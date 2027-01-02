// NieR:Automata's shaders out of the imported RomFS, on the phone: what games/p5r/tools/cpk.py (--extract --grep
// shader), games/nier/tools/dat.py and games/nier/tools/nier_shaders.py (with tools/maxwell/containers.py's Stage) do
// on the PC, in the same layout, for the translator (spirv_harness --batch):
//   <out>/nier/manifest.tsv, code_<sha1>.bin, ctrl_<sha1>.bin
// one group, every stage (.vso/.pso/.gso/.cso) of the DAT archives of data000.cpk whose path names a shader.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace nier {

// Distinct code blocks written, or -1 with `error` set. progress(done, total) counts the DAT archives.
long extract_shaders(const std::string& data000_cpk, const std::string& out_dir,
                     const std::function<void(int, int)>& progress, std::string& error);

// The paths of the files in a CPK, empty with `error` set when it cannot be read.
std::vector<std::string> list_cpk(const std::string& cpk, std::string& error);

// One of them, unpacked; the case of `name` does not matter. Empty when it is not there, or with `error` set.
std::vector<uint8_t> read_cpk(const std::string& cpk, const std::string& name, std::string& error);

// Those whose path, in lower case, is `wanted`, unpacked, by that path. What was read until an error is returned with it.
std::vector<std::pair<std::string, std::vector<uint8_t>>> read_cpk_files(const std::string& cpk, const std::function<bool(const std::string&)>& wanted,
                                                                         std::string& error);

// The files in a DAT or DTT archive, with their names; none when it is not one.
std::vector<std::pair<std::string, std::vector<uint8_t>>> read_dat(const std::vector<uint8_t>& data);

}  // namespace nier
