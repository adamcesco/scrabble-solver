#include "perpendicular_checks.h"
#include "solver.h"
#include "sorted_rack.h"

#include <chrono>
#include <iostream>
#include <sys/resource.h>
#include <vector>

// The same batch driver runs against both APIs. Only preparation and the call
// signature differ. Input is the rack list followed by the ordered board paths.
int main(int argc, char **argv)
{
    if (argc != 3) return 1;
    auto words = WordTable::from_file(argv[1]);
    const auto patterns = WordPatternTable::load(words, argv[2]);
    if (patterns.is_empty()) return 1;
    const PerpendicularCheckTable checks(words);

    size_t rack_count, board_count, repetitions;
    if (!(std::cin >> rack_count >> board_count >> repetitions) || !rack_count || !board_count || !repetitions) return 1;
    std::vector<SortedRack> racks;
    std::string text;
    for (size_t i = 0; i < rack_count; ++i) {
        if (!(std::cin >> text)) return 1;
        racks.emplace_back(text);
    }

#ifdef BASELINE_SOLVER
    std::vector<Board> positions;
#else
    std::vector<PreparedPosition> positions;
#endif
    positions.reserve(board_count);
    for (size_t i = 0; i < board_count; ++i) {
        if (!(std::cin >> text)) return 1;
        auto board = board_from_csv(text.c_str());
#ifdef BASELINE_SOLVER
        board.prepare_perpendicular_checks(checks);
        positions.push_back(std::move(board));
#else
        positions.emplace_back(std::move(board), words, patterns, checks);
#endif
    }

    using Clock = std::chrono::steady_clock;
    std::vector<DirectionalCounts> counts(rack_count);
    for (size_t board = 0; board < positions.size(); ++board) {
        // Repetition zero warms the complete rack sequence on this board.
        for (size_t rep = 0; rep <= repetitions; ++rep) {
            rusage before{}, after{};
            getrusage(RUSAGE_SELF, &before);
            const auto start = Clock::now();
            for (size_t i = 0; i < racks.size(); ++i) {
#ifdef BASELINE_SOLVER
                counts[i] = count_moves(words, patterns, positions[board], racks[i].tiles, racks[i].length);
#else
                counts[i] = count_moves(positions[board], racks[i]);
#endif
            }
            const auto end = Clock::now();
            getrusage(RUSAGE_SELF, &after);
            const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
            std::cout << board << ' ' << rep << ' ' << ns << ' ' << after.ru_majflt - before.ru_majflt;
            for (const auto &count : counts) std::cout << ' ' << count.across << ' ' << count.down;
            std::cout << '\n';
        }
    }
    words.destroy();
}
