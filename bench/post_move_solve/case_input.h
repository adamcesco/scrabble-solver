#ifndef POST_MOVE_CASE_INPUT_H
#define POST_MOVE_CASE_INPUT_H

#include "solver.h"

#include <filesystem>
#include <istream>
#include <stdexcept>
#include <string>
#include <string_view>

inline WordPatternTable load_patterns(const WordTable &words, const char *cache)
{
    auto patterns = std::string_view(cache) == "-" ? WordPatternTable::from_words(words)
                                                   : WordPatternTable::load(words, cache);
    if (patterns.is_empty()) throw std::runtime_error("could not prepare the word pattern table");
    return patterns;
}

struct PostMoveCase {
    std::string name;
    Board before, after;
    SortedRack rack;
    DirectionalCounts expected;
    std::vector<PlacedTile> move;
};

// Relative board paths are resolved against the directory produced by materialize().
inline PostMoveCase read_post_move_case(std::istream &in)
{
    std::string name, before, after, letters;
    DirectionalCounts expected{};
    size_t tile_count;
    if (!(in >> name >> before >> after >> letters >> expected.across >> expected.down >> tile_count)
        || tile_count > MAX_RACK_TILES) {
        throw std::runtime_error(name + ": invalid case record");
    }
    if (!std::filesystem::is_regular_file(before) || !std::filesystem::is_regular_file(after)) {
        throw std::runtime_error(name + ": missing board file");
    }
    PostMoveCase input{name, board_from_csv(before.c_str()), board_from_csv(after.c_str()),
                       SortedRack(letters == "-" ? "" : letters), expected, {}};
    std::array<uint16_t, BOARD_SIZE> placed{};
    for (size_t i = 0; i < tile_count; ++i) {
        unsigned row, col;
        char letter;
        if (!(in >> row >> col >> letter) || row >= BOARD_SIZE || col >= BOARD_SIZE
            || letter < 'A' || letter > 'Z'
            || ((placed[row] | input.before.rows[row].occupiedMask) & (1u << col))) {
            throw std::runtime_error(name + ": invalid placed tile");
        }
        input.move.push_back({static_cast<uint8_t>(row), static_cast<uint8_t>(col), letter});
        placed[row] |= 1u << col;
    }
    return input;
}

inline void check_counts(const char *mode, DirectionalCounts actual, DirectionalCounts expected)
{
    auto check = [&](const char *direction, size_t observed, size_t archived) {
        if (observed != archived) {
            throw std::runtime_error(std::string(mode) + " " + direction + ": expected "
                                     + std::to_string(archived) + ", observed " + std::to_string(observed));
        }
    };
    check("across", actual.across, expected.across);
    check("down", actual.down, expected.down);
}

#endif
