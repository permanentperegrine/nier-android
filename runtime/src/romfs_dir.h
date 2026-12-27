// Where the game's RomFS lies as files: <data folder>/extract/romfs, or the folder NX_ROMFS_DIR names (Android: the
// launcher sets it when the player keeps these files on an SD card; saves, settings and shaders stay in the data folder).
#pragma once
#include <cstdlib>
#include <string>

#include "platform.h"

namespace nx {
inline std::string romfs_dir() {
    const char* e = std::getenv("NX_ROMFS_DIR");
    return e && *e ? std::string(e) : plat::data_root() + "/extract/romfs";
}
}  // namespace nx
