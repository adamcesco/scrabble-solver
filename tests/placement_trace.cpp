#include "placement_trace.h"
#include "solver_board_snapshot.h"

#include <algorithm>
#include <ostream>
#include <stdexcept>

namespace {
struct Recording {
    const WordTable &words;
    const Board &board;
    SolverBoardSnapshot snapshot;
    ViewDecisions decisions;
};

thread_local Recording *active;
}

void trace_placements(uint8_t view_row, uint8_t start_column, const uint32_t *ids, size_t size, bool accepted)
{
    if (!active) return;
    const bool down = active->snapshot.is_down(active->board);
    const auto direction = down ? Direction::down : Direction::across;
    for (size_t i = 0; i < size; ++i) {
        active->decisions[down].push_back({direction, view_row, start_column, active->words.words[ids[i]], accepted});
    }
}

SolveTrace trace_moves(const WordTable &words, const WordPatternTable &patterns, Board &board, SortedRack rack)
{
    Recording recording{words, board, {board}, {}};
    struct RestoreRecording {
        Recording *previous;
        ~RestoreRecording() { active = previous; }
    } restore{active};
    active = &recording;
    const auto counts = count_moves(words, patterns, board, rack.tiles, rack.length);
    recording.snapshot.check(board);
    for (bool down : {false, true}) {
        const auto &view = recording.decisions[down];
        const size_t accepted = std::count_if(view.begin(), view.end(),
            [](const Decision &decision) { return decision.accepted; });
        if (accepted != (down ? counts.down : counts.across)) {
            throw std::runtime_error("directional count differs from accepted candidate decisions");
        }
    }
    return {counts, std::move(recording.decisions)};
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
