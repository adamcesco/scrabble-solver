#include "solver.h"
#include "rack_subsets.h"
#include "row_windows.h"

#include <optional>

#ifdef SCRABBLE_TRACE_PLACEMENTS
#include "placement_trace.h"
constexpr bool tracing_placements = true;
#else
constexpr bool tracing_placements = false;
static inline void trace_placements(uint8_t, uint8_t, const uint32_t *, size_t, bool) {}
#endif

namespace {
struct MatchedWindow {
    uint8_t start;
    uint16_t span;
    const WordPattern *pattern;
};

struct RowCrossings {
    uint16_t blocked = 0;
    uint16_t restricted = 0;
    uint32_t allowed_letters[BOARD_SIZE];  // Set for columns in restricted.

    RowCrossings(const Board &board, uint8_t row, uint32_t rack_letters)
    {
        uint16_t columns = row_neighbor_mask(board.rows, row) & ~board.rows[row].occupiedMask;
        while (columns) {
            const uint8_t col = __builtin_ctz(columns);
            const uint32_t allowed = board.perpendicular_check_set(row, col) & rack_letters;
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

    PerpendicularGaps(const RowCrossings &crossings, const MatchedWindow &window)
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
                    uint8_t row, const MatchedWindow &window,
                    const uint64_t *subsets, uint8_t subset_count)
{
    size_t count = 0;
    std::optional<PerpendicularGaps> gaps;
    auto count_group = [&](const uint32_t *ids, size_t size) {
        if (tracing_placements && (window.span & crossings.blocked)) {
            // Qualification records every candidate in a window skipped by the release solver.
            trace_placements(row, window.start, ids, size, false);
            return WordPatternTable::Visit::Continue;
        }
        if (!gaps) {
            gaps.emplace(crossings, window);
        }
        if (gaps->count == 0) {
            count += size;
            trace_placements(row, window.start, ids, size, true);
        } else {
            for (size_t i = 0; i < size; ++i) {
                const bool accepted = gaps->accepts(words.words[ids[i]]);
                count += accepted;
                trace_placements(row, window.start, ids + i, 1, accepted);
            }
        }
        return WordPatternTable::Visit::Continue;
    };

    patterns.visit_matching_groups(*window.pattern, subsets, subset_count, count_group);
    return count;
}

size_t count_direction(const WordTable &words, const WordPatternTable &patterns, const Board &board,
                       const RackSubsets &subsets, uint8_t rack_length, uint32_t rack_letters)
{
    size_t count = 0;
    for (uint8_t row = 0; row < BOARD_SIZE; ++row) {
        // For a given start and number of empty squares there is at most one complete window.
        MatchedWindow windows[MAX_RACK_TILES + 1][BOARD_SIZE];
        uint8_t sizes[MAX_RACK_TILES + 1] = {};
        const RowCrossings crossings(board, row, rack_letters);
        visit_row_windows(board.rows, row, rack_length,
            [&](uint8_t start, const PatternRow &pattern, uint8_t empty) {
                const uint16_t span = low_bit_mask_u16(pattern.length) << start;
                if (!tracing_placements && (span & crossings.blocked)) {
                    return;
                }
                if (const auto *match = patterns.get(pattern)) {
                    windows[empty][sizes[empty]++] = {start, span, match};
                }
            });
        for (uint8_t empty = 1; empty <= rack_length; ++empty) {
            for (uint8_t i = 0; i < sizes[empty]; ++i) {
                count += count_window(words, patterns, crossings, row, windows[empty][i],
                                      subsets.keys[empty], subsets.counts[empty]);
            }
        }
    }
    return count;
}
}

DirectionalCounts count_moves(const WordTable &dictionary, const WordPatternTable &patterns,
                             Board &board, uint64_t sorted_rack, uint8_t rack_length)
{
    const auto subsets = rack_subsets(sorted_rack, rack_length);
    uint32_t letters = 0;
    for (uint8_t i = 0; i < rack_length; ++i) {
        letters |= 1u << (get_byte_64(sorted_rack, i) - 'A');
    }
    const auto across = count_direction(dictionary, patterns, board, subsets, rack_length, letters);
    board.swap_views();
    const auto down = count_direction(dictionary, patterns, board, subsets, rack_length, letters);
    board.swap_views();
    return {across, down};
}
