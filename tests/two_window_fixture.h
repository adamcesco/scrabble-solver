#pragma once

#include "perpendicular_fixtures.h"
#include "selective_anagram_fixture.h"
#include "sorted_rack.h"
#include "utils.h"

#include <array>
#include <utility>

inline constexpr char two_window_rack[] = "AABCI";

inline Board two_window_board()
{
    // X above the final gap rules out the first A.. window.
    return board_at(0, 0, {"..X", "A..", "...", "A.."});
}

inline std::array<WordPatternTable, 2> two_window_tables(const WordTable &words)
{
    auto built = WordPatternTable::from_words(words);
    // Supply a repeated dictionary ID, including in the v3 payload.
    const auto *pattern = built.get({put_byte_128('A', 0, BOARD_SIZE), 1, 3});
    assert(pattern);
    const auto *bc = built.get_anagram(*pattern, SortedRack("BC").tiles);
    assert(bc && bc->word_indices.count == 2);
    built.word_indices[bc->word_indices.start + 1] = built.word_indices[bc->word_indices.start];

    char path[] = "/tmp/scrabble_selective_anagrams_XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0 && close(fd) == 0);
    assert(built.save(words, path));
    auto loaded = WordPatternTable::load(words, path);
    unlink(path);
    assert(!loaded.is_empty());
    return {std::move(built), std::move(loaded)};
}
