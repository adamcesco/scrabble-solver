#ifndef SOLVER_H
#define SOLVER_H

#include "sorted_rack.h"
#include "word_pattern_table.h"

#include <array>
#include <vector>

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

struct PlacedTile {
    uint8_t row, col;
    char letter;
};

class PreparedPosition {
public:
    // Snapshot both views in their current orientation. The dictionary and both
    // lookup tables must stay alive and unchanged while the position is used.
    PreparedPosition(Board board, const WordTable &dictionary, const WordPatternTable &patterns,
                     const PerpendicularCheckTable &checks);
    PreparedPosition(Board, const WordTable &&, const WordPatternTable &, const PerpendicularCheckTable &) = delete;
    PreparedPosition(Board, const WordTable &, const WordPatternTable &&, const PerpendicularCheckTable &) = delete;
    PreparedPosition(Board, const WordTable &, const WordPatternTable &, const PerpendicularCheckTable &&) = delete;

private:
    struct PreparedRow {
        std::vector<PreparedWindow> windows;
        uint16_t neighbor_columns = 0;
        uint16_t crossing_columns = 0;
        std::array<uint32_t, BOARD_SIZE> check_sets{};
    };

    struct View {
        Row tiles[BOARD_SIZE];
        PreparedRow rows[BOARD_SIZE];
    };
    const WordTable *dictionary;
    const WordPatternTable *patterns;
    const PerpendicularCheckTable *checks;
    std::array<View, 2> views;

    void rebuild_windows(Direction direction, uint8_t row);
    void set_gap_check(Direction direction, uint8_t row, uint8_t col, uint32_t letters);
    void refresh_checks(Direction direction, uint8_t row, uint16_t newly_occupied);
    friend struct PreparedPositionSnapshot;
    friend DirectionalCounts apply_move_and_count(PreparedPosition &, const std::vector<PlacedTile> &, SortedRack);
    friend DirectionalCounts count_moves(const PreparedPosition &, SortedRack);
};

// Count across and down relative to the position's starting orientation.
DirectionalCounts count_moves(const PreparedPosition &position, SortedRack rack);

// Apply a decoded legal move in the position's starting orientation. Each tile
// names a distinct empty square (zero-based) and its assigned A-Z letter.
DirectionalCounts apply_move_and_count(PreparedPosition &position, const std::vector<PlacedTile> &move, SortedRack rack);

#endif
