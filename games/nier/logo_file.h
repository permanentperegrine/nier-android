// The logo out of the player's own copy of the game, on the device: ui/ui_loading.dat and .dtt in one of its CPKs, the
// loading screen's pictures. Nothing of them is written anywhere but to the app's own storage (Live.logo).
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "logo.h"

namespace nier::live {

using Say = std::function<void(const std::string&)>;  // sizes and formats, for the log

// From the texture's list (.wta) and the textures (.wtp). How this version of the game describes a texture is not known, so
// each is read in every way that its size allows until the logo is in it.
LogoPicture logo_in_textures(const std::vector<uint8_t>& wta, const std::vector<uint8_t>& wtp, const Say& say);

// The first level of a texture as the game's files have it, by NVN's number of the format, as 0xAABBGGRR. Empty when the bytes are
// too few or nothing here reads that format.
std::vector<uint32_t> texture_texels(const uint8_t* data, uint64_t size, uint32_t nvn_format, uint32_t width, uint32_t height);

// `romfs`: the folder with the CPKs.
LogoPicture logo_from_files(const std::string& romfs, const Say& say);

}  // namespace nier::live
