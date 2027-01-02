// One of the game's single pictures (miscTex: the achievements', the items') out of the player's own files, on the device. None
// of them is in this repository or in the app: they go from the game's files to the app's own storage and nowhere else.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace nier::live {

struct MiscPicture {
    int width = 0, height = 0;
    std::vector<uint32_t> argb;
};

// From the texture's list (.wta), the texture (.wtp) and where the picture is in it (.uvd, may be empty). As the game reads them
// (main+9c37e4, main+9ccbcc, main+8eb1c0). Empty when that does not work out, and `why` says what is there instead.
MiscPicture misc_picture(const std::vector<uint8_t>& wta, const std::vector<uint8_t>& wtp, const std::vector<uint8_t>& uvd, std::string& why);

// The achievements' pictures by the number in their name, one more than the achievement's: 99 stands for one that is not to be
// told. `romfs`: the folder with the CPKs.
std::map<int, MiscPicture> trophy_pictures(const std::string& romfs, std::string& why);

}  // namespace nier::live
