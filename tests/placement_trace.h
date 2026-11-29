#ifndef PLACEMENT_TRACE_H
#define PLACEMENT_TRACE_H

#include "sorted_rack.h"

#include <array>
#include <string>
#include <vector>

enum class Direction { across, down };

struct Decision {
    Direction direction;
    int view_row;
    int start_column;
    std::string word;
    bool accepted;

    bool operator==(const Decision &other) const
    {
        return direction == other.direction && view_row == other.view_row && start_column == other.start_column &&
               word == other.word && accepted == other.accepted;
    }
};

using Decisions = std::vector<Decision>;
using ViewDecisions = std::array<Decisions, 2>;

struct SolverBoardSnapshot {
    Board original;
    bool is_down(const Board &board) const;
    void check(const Board &board) const;
};

struct SolveTrace {
    DirectionalCounts counts;
    ViewDecisions decisions;
};

SolveTrace trace_moves(const WordTable &words, const WordPatternTable &patterns, Board &board, SortedRack rack);
void trace_placements(uint8_t view_row, uint8_t start_column, const uint32_t *words, size_t count, bool accepted);

#endif
