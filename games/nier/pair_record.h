// Records what is needed to change the character that is played: once the game's code for it, and in play the character that
// follows the player, what the game notes of both, and who hands the control over. It only reads. Into Download/nier-pair-code.txt
// and nier-pair.txt, which the exported logs hold; as they have the game's code, there is none of it in the build for others.
#pragma once

namespace nier::pair {

#if !defined(NX_PUBLIC)
void install();             // once, before the game starts
bool wants_save_data();     // whether live.cpp should add the player's data to the recording now; then save_data_done()
void save_data_done();
const char* file_name();    // of the recording, in Download
#endif

}  // namespace nier::pair
