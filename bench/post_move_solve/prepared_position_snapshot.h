#ifndef POST_MOVE_PREPARED_POSITION_SNAPSHOT_H
#define POST_MOVE_PREPARED_POSITION_SNAPSHOT_H

#include "solver.h"

#include <stdexcept>
#include <string>

struct PreparedPositionSnapshot {
    static uint32_t check_set(const PreparedPosition &position, Direction direction, uint8_t row, uint8_t col)
    {
        return position.views[static_cast<size_t>(direction)].rows[row].check_sets[col];
    }

    // A vector copy preserves its contents but can drop the spare capacity
    // left by preparation. Keep that capacity available to the timed move.
    static PreparedPosition copy(const PreparedPosition &saved)
    {
        PreparedPosition result = saved;
        for (size_t view = 0; view < saved.views.size(); ++view) {
            for (int row = 0; row < BOARD_SIZE; ++row) {
                result.views[view].rows[row].windows.reserve(saved.views[view].rows[row].windows.capacity());
            }
        }
        return result;
    }

    static void restore(PreparedPosition &working, const PreparedPosition &saved)
    {
        working = copy(saved);
        check_restored(working, saved);
    }

    static void check_restored(const PreparedPosition &actual, const PreparedPosition &expected)
    {
        check(actual, expected, "restored position", true);
    }

    // Both positions use the same immutable tables. Equal pattern pointers therefore
    // identify exactly the same matches, including a null pointer for no matches.
    static void check(const PreparedPosition &actual, const PreparedPosition &expected,
                      const char *context = "prepared position", bool check_capacity = false)
    {
        if (actual.dictionary != expected.dictionary || actual.patterns != expected.patterns
            || actual.checks != expected.checks) {
            throw std::runtime_error(std::string(context) + ": different lookup tables");
        }
        for (size_t view = 0; view < actual.views.size(); ++view) {
            for (int row = 0; row < BOARD_SIZE; ++row) {
                auto fail = [&](const std::string &field) {
                    throw std::runtime_error(std::string(context) + (view == 0 ? ": across" : ": down")
                                             + " row " + std::to_string(row) + ": " + field + " mismatch");
                };
                const Row &a = actual.views[view].tiles[row], &b = expected.views[view].tiles[row];
                if (a.tiles != b.tiles) fail("tiles");
                if (a.occupiedMask != b.occupiedMask) fail("occupancy");
                const auto &left = actual.views[view].rows[row], &right = expected.views[view].rows[row];
                if (left.neighbor_columns != right.neighbor_columns) fail("adjacent occupancy");
                if (left.crossing_columns != right.crossing_columns) fail("crossing columns");
                if (left.windows.size() != right.windows.size()) fail("window count");
                if (check_capacity && left.windows.capacity() != right.windows.capacity()) fail("window capacity");
                for (size_t i = 0; i < left.windows.size(); ++i) {
                    const auto &x = left.windows[i], &y = right.windows[i];
                    if (x.start != y.start || x.span != y.span || x.empty_count != y.empty_count) {
                        fail("window " + std::to_string(i));
                    }
                    if (x.pattern != y.pattern) fail("pattern matches for window " + std::to_string(i));
                }
                for (int col = 0; col < BOARD_SIZE; ++col) {
                    if (left.check_sets[col] != right.check_sets[col]) {
                        fail("perpendicular-check set at column " + std::to_string(col));
                    }
                }
            }
        }
    }
};

#endif
