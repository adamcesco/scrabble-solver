#pragma once

#include "case_input.h"
#include "perpendicular_checks.h"
#include "prepared_position_snapshot.h"

#include <chrono>
#include <utility>

enum class Mode { post_move, solve_only };

struct TimingCase {
    std::string name;
    std::vector<PlacedTile> move;
    SortedRack rack;
    DirectionalCounts expected;
    PreparedPosition saved, working, after;

    TimingCase(PostMoveCase input, const WordTable &words, const WordPatternTable &patterns,
               const PerpendicularCheckTable &checks)
        : name(std::move(input.name)), move(std::move(input.move)), rack(input.rack), expected(input.expected),
          saved(input.before, words, patterns, checks), working(saved), after(input.after, words, patterns, checks)
    {}

    void restore()
    {
        working = saved;
        PreparedPositionSnapshot::check(working, saved, "restored position");
    }
};

struct TimingSample {
    std::int64_t ns;
    DirectionalCounts counts;
};

template <typename Clock = std::chrono::steady_clock, typename Case>
TimingSample measure_call(Case &input, Mode mode)
{
    auto time_call = [](auto solve) {
        const auto start = Clock::now();
        const auto counts = solve();
        const auto end = Clock::now();
        return TimingSample{std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count(), counts};
    };
    if (mode == Mode::solve_only) {
        return time_call([&] { return count_moves(input.after, input.rack); });
    }
    const auto sample = time_call([&] { return apply_move_and_count(input.working, input.move, input.rack); });
    input.restore();
    return sample;
}
