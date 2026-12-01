#include "solver.h"
#include "rack_subsets.h"
#include "row_windows.h"

#include <optional>

#ifdef SCRABBLE_TRACE_PLACEMENTS
#include "placement_trace.h"
constexpr bool tracing_placements = true;
#else
constexpr bool tracing_placements = false;
static inline void trace_placements(const WordTable &, Direction, uint8_t, uint8_t, const uint32_t *, size_t, bool) {}
#endif

namespace {
struct RowCrossings {
    uint16_t blocked = 0;
    uint16_t restricted = 0;
    uint32_t allowed_letters[BOARD_SIZE];  // Set for columns in restricted.

    RowCrossings(uint16_t columns, const std::array<uint32_t, BOARD_SIZE> &check_sets, uint32_t rack_letters)
    {
        while (columns) {
            const uint8_t col = __builtin_ctz(columns);
            const uint32_t allowed = check_sets[col] & rack_letters;
            if (allowed == 0) {
                blocked |= bit_at_u16(col);
            } else if (allowed != rack_letters) {
                restricted |= bit_at_u16(col);
                allowed_letters[col] = allowed;
            }
            columns &= columns - 1u;
        }
    }
};

struct PerpendicularGaps {
    struct Gap {
        uint8_t offset;
        uint32_t letters;
    };
    Gap gaps[MAX_RACK_TILES];
    uint8_t count = 0;

    PerpendicularGaps(const RowCrossings &crossings, const PreparedWindow &window)
    {
        uint16_t columns = window.span & crossings.restricted;
        while (columns) {
            const uint8_t col = __builtin_ctz(columns);
            gaps[count++] = {static_cast<uint8_t>(col - window.start), crossings.allowed_letters[col]};
            columns &= columns - 1u;
        }
    }

    bool accepts(const char *word) const
    {
        for (uint8_t i = 0; i < count; ++i) {
            const auto &gap = gaps[i];
            if (!(gap.letters & (1u << (word[gap.offset] - 'A')))) {
                return false;
            }
        }
        return true;
    }
};

size_t count_window(const WordTable &words, const WordPatternTable &patterns, const RowCrossings &crossings,
                    Direction direction, uint8_t row, const PreparedWindow &window,
                    const uint64_t *subsets, uint8_t subset_count)
{
    size_t count = 0;
    std::optional<PerpendicularGaps> gaps;
    auto count_group = [&](const uint32_t *ids, size_t size) {
        if (tracing_placements && (window.span & crossings.blocked)) {
            // Qualification records every candidate in a window skipped by the release solver.
            trace_placements(words, direction, row, window.start, ids, size, false);
            return WordPatternTable::Visit::Continue;
        }
        if (!gaps) {
            gaps.emplace(crossings, window);
        }
        if (gaps->count == 0) {
            count += size;
            trace_placements(words, direction, row, window.start, ids, size, true);
        } else {
            for (size_t i = 0; i < size; ++i) {
                const bool accepted = gaps->accepts(words.words[ids[i]]);
                count += accepted;
                trace_placements(words, direction, row, window.start, ids + i, 1, accepted);
            }
        }
        return WordPatternTable::Visit::Continue;
    };

    patterns.visit_matching_groups(*window.pattern, subsets, subset_count, count_group);
    return count;
}

} // namespace

PreparedPosition::PreparedPosition(Board board, const WordTable &words, const WordPatternTable &table,
                                   const PerpendicularCheckTable &checks)
    : dictionary(words), patterns(table)
{
    board.prepare_perpendicular_checks(checks);
    for (auto &view : views) {
        for (uint8_t row = 0; row < BOARD_SIZE; ++row) {
            auto &prepared = view[row];
            prepared.crossing_columns = row_neighbor_mask(board.rows, row) & ~board.rows[row].occupiedMask;
            for (uint16_t columns = prepared.crossing_columns; columns; columns &= columns - 1u) {
                const uint8_t col = __builtin_ctz(columns);
                prepared.check_sets[col] = board.perpendicular_check_set(row, col);
            }
            visit_row_windows(board.rows, row, MAX_RACK_TILES,
                [&](uint8_t start, const PatternRow &pattern, uint8_t empty) {
                    const uint16_t span = low_bit_mask_u16(pattern.length) << start;
                    prepared.windows.push_back({patterns.get(pattern), span, start, empty});
                });
        }
        board.swap_views();
    }
}

DirectionalCounts count_moves(const PreparedPosition &position, SortedRack rack)
{
    const auto subsets = rack_subsets(rack.tiles, rack.length);
    uint32_t letters = 0;
    for (uint8_t i = 0; i < rack.length; ++i) {
        letters |= 1u << (get_byte_64(rack.tiles, i) - 'A');
    }

    auto count_direction = [&](Direction direction) {
        size_t count = 0;
        for (uint8_t row = 0; row < BOARD_SIZE; ++row) {
            const auto &prepared = position.views[static_cast<size_t>(direction)][row];
            const RowCrossings crossings(prepared.crossing_columns, prepared.check_sets, letters);
            for (const auto &window : prepared.windows) {
                const uint8_t empty = window.empty_count;
                if (!window.pattern || empty > rack.length ||
                    (!tracing_placements && (window.span & crossings.blocked))) {
                    continue;
                }
                count += count_window(position.dictionary, position.patterns, crossings, direction, row, window,
                                      subsets.keys[empty], subsets.counts[empty]);
            }
        }
        return count;
    };
    return {count_direction(Direction::across), count_direction(Direction::down)};
}
