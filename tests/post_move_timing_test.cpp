#include "../bench/post_move_solve/timing.h"
#include "perpendicular_fixtures.h"
#include "placement_trace.h"

#include <cassert>
#include <chrono>

using namespace std::chrono_literals;

// Charge the controlled clock when the real solver rebuilds a row or accepts a
// candidate. At each clock edge, check the entire position against a fresh board.
struct FixtureClock {
    static inline std::chrono::nanoseconds elapsed{};
    static inline const TimingCase *input = nullptr;
    static inline bool started = false;
    static inline Mode mode = Mode::post_move;

    static auto now()
    {
        if (started && mode == Mode::post_move) {
            PreparedPositionSnapshot::check(input->working, input->after);
        } else {
            PreparedPositionSnapshot::check_restored(input->working, input->saved);
        }
        started = !started;
        return elapsed;
    }
};

void trace_row_rebuild(Direction, uint8_t)
{
    FixtureClock::elapsed += 11ns;
}

void trace_placements(const WordTable &, Direction, uint8_t, uint8_t,
                      const uint32_t *, size_t count, bool accepted)
{
    if (accepted) FixtureClock::elapsed += 5ns * count;
}

struct FixtureCase : TimingCase {
    using TimingCase::TimingCase;
    std::chrono::nanoseconds restoration_cost{};

    void restore()
    {
        TimingCase::restore();
        FixtureClock::elapsed += restoration_cost;
    }
};

int main()
{
    auto words = load_dictionary("AT\nCAT\nAC\nTC\n");
    const auto patterns = WordPatternTable::from_words(words);
    const PerpendicularCheckTable checks(words);
    // Opening AT touches three normal rows and four perpendicular rows. With C,
    // CAT is possible across, and AC and TC are possible down.
    const PostMoveCase opening{"opening", {}, board_at(7, 7, {"AT"}), SortedRack("C"),
                               {1, 2}, {{7, 7, 'A'}, {7, 8, 'T'}}};
    FixtureCase input(opening, words, patterns, checks);
    FixtureClock::input = &input;
    for (auto cost : {1ns, 10000ns}) {
        input.restoration_cost = cost;
        // Two warm-ups and the recorded call all go through the worker's measurement path.
        for (int repetition = 0; repetition < 3; ++repetition) {
            const auto before = FixtureClock::elapsed;
            const auto sample = measure_call<FixtureClock>(input, Mode::post_move);
            assert(sample.ns == 92);  // 7 rebuilt rows * 11 ns + 3 decisions * 5 ns
            assert(sample.counts.across == 1 && sample.counts.down == 2);
            PreparedPositionSnapshot::check_restored(input.working, input.saved);
            assert(FixtureClock::elapsed - before == 92ns + cost);
        }
    }
    FixtureClock::mode = Mode::solve_only;
    const auto before_solve = FixtureClock::elapsed;
    const auto solve_only = measure_call<FixtureClock>(input, Mode::solve_only);
    assert(solve_only.ns == 15);  // Only the three accepted decisions.
    assert(solve_only.counts.across == 1 && solve_only.counts.down == 2);
    assert(FixtureClock::elapsed - before_solve == 15ns);

    // Preparing AT leaves spare capacity in its nonempty window lists. Every
    // call, including the first, must start with the same room for new windows.
    const PostMoveCase extension{"extend AT", opening.after, board_at(7, 6, {"CAT"}),
                                 SortedRack(""), {0, 0}, {{7, 6, 'C'}}};
    FixtureCase nonempty(extension, words, patterns, checks);
    FixtureClock::input = &nonempty;
    FixtureClock::mode = Mode::post_move;
    for (int repetition = 0; repetition < 3; ++repetition) {
        measure_call<FixtureClock>(nonempty, Mode::post_move);
        PreparedPositionSnapshot::check_restored(nonempty.working, nonempty.saved);
    }
    words.destroy();
}
