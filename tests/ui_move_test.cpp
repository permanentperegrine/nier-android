// UiMove (runtime/src/nvn/nvn_ui_quads.h), with live.cpp's numbers, on the draws of a recording (nier-probe.txt from
// Export logs): which of its 2D draws would be moved, by the height that the game has them at.
//   ui_move_test <nier-probe.txt> -> per height: "y 608 -> 818: 24 text, 12 marks"; then how many others there are
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "nvn_ui_quads.h"

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    nx::nvn::UiMove move;
    move.vs[0] = "ab24a4dfd53a980a", move.vs[1] = "379716faf61494b4";
    move.depth = 2.56607f, move.top = 400, move.bottom = 623, move.down = 818 - 608;
    std::ifstream in(argv[1]);
    std::map<int, std::pair<int, int>> moved;
    int others = 0, kind = -1;
    for (std::string line; std::getline(in, line);) {
        if (line.rfind("td:", 0) == 0) {
            kind = line.find(" vs " + move.vs[0]) != line.npos ? 0 : line.find(" vs " + move.vs[1]) != line.npos ? 1 : -1;
        } else if (kind >= 0 && line.rfind("tu: vs vp_c4", 0) == 0) {
            std::istringstream words(line.substr(line.find("bytes:") + 6));
            float matrix[12] = {};
            for (float& f : matrix) {
                std::string w;
                words >> w;
                const uint32_t bits = uint32_t(std::stoul(w, nullptr, 16));
                std::memcpy(&f, &bits, 4);
            }
            if (move.by(matrix) != 0) (kind ? moved[int(matrix[7] + 0.5f)].first : moved[int(matrix[7] + 0.5f)].second)++;
            else others++;
            kind = -1;
        }
    }
    for (const auto& [y, n] : moved) std::printf("y %d -> %d: %d text, %d marks\n", y, y + int(move.down), n.first, n.second);
    std::printf("%d others stay\n", others);
    return 0;
}
