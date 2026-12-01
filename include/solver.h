#ifndef SOLVER_H
#define SOLVER_H

#include "sorted_rack.h"
#include "word_pattern_table.h"

#include <array>

enum class Direction { across, down };

struct DirectionalCounts {
    size_t across;
    size_t down;
};

struct PreparedWindow {
    const WordPattern *pattern;  // Null when no dictionary word matches this window.
    uint16_t span;
    uint8_t start;
    uint8_t empty_count;
};

class PreparedPosition {
public:
    // Snapshot both views in their current orientation. The dictionary and pattern
    // table must stay alive and unchanged while the position is used.
    PreparedPosition(Board board, const WordTable &dictionary, const WordPatternTable &patterns,
                     const PerpendicularCheckTable &checks);
    PreparedPosition(Board, const WordTable &&, const WordPatternTable &, const PerpendicularCheckTable &) = delete;
    PreparedPosition(Board, const WordTable &, const WordPatternTable &&, const PerpendicularCheckTable &) = delete;

private:
    struct PreparedRow {
        std::vector<PreparedWindow> windows;
        uint16_t crossing_columns = 0;
        std::array<uint32_t, BOARD_SIZE> check_sets{};
    };

    const WordTable &dictionary;
    const WordPatternTable &patterns;
    std::array<std::array<PreparedRow, BOARD_SIZE>, 2> views;

    friend DirectionalCounts count_moves(const PreparedPosition &, SortedRack);
};

// Count across and down relative to the position's starting orientation.
DirectionalCounts count_moves(const PreparedPosition &position, SortedRack rack);

#endif
