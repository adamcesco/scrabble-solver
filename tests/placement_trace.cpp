#include "placement_trace.h"

#include <algorithm>
#include <ostream>
#include <stdexcept>

namespace {
thread_local ViewDecisions *active;
}

void trace_placements(const WordTable &words, bool down, uint8_t view_row, uint8_t start_column,
                      const uint32_t *ids, size_t size, bool accepted)
{
    if (!active) return;
    const auto direction = down ? Direction::down : Direction::across;
    for (size_t i = 0; i < size; ++i) {
        (*active)[down].push_back({direction, view_row, start_column, words.words[ids[i]], accepted});
    }
}

SolveTrace trace_moves(const PreparedPosition &position, SortedRack rack)
{
    ViewDecisions decisions;
    struct RestoreRecording {
        ViewDecisions *previous;
        ~RestoreRecording() { active = previous; }
    } restore{active};
    active = &decisions;
    const auto counts = count_moves(position, rack);
    for (bool down : {false, true}) {
        const auto &view = decisions[down];
        const size_t accepted = std::count_if(view.begin(), view.end(),
            [](const Decision &decision) { return decision.accepted; });
        if (accepted != (down ? counts.down : counts.across)) {
            throw std::runtime_error("directional count differs from accepted candidate decisions");
        }
    }
    return {counts, std::move(decisions)};
}

void write_decisions_csv(std::ostream &out, const ViewDecisions &decisions)
{
    out << "direction,row,column,word,accepted\n";
    for (const auto &view : decisions) {
        for (const auto &decision : view) {
            const bool down = decision.direction == Direction::down;
            const int row = down ? decision.start_column : decision.view_row;
            const int column = down ? decision.view_row : decision.start_column;
            out << (down ? "down" : "across") << ',' << row << ',' << column << ','
                << decision.word << ',' << decision.accepted << '\n';
        }
    }
}
