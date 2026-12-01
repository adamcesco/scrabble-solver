#ifndef PLACEMENT_TRACE_H
#define PLACEMENT_TRACE_H

#include "solver.h"

#include <array>
#include <iosfwd>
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

struct SolveTrace {
    DirectionalCounts counts;
    ViewDecisions decisions;
};

SolveTrace trace_moves(const PreparedPosition &position, SortedRack rack);
void write_decisions_csv(std::ostream &out, const ViewDecisions &decisions);
void trace_placements(const WordTable &words, bool down, uint8_t view_row, uint8_t start_column,
                      const uint32_t *ids, size_t count, bool accepted);

#endif
