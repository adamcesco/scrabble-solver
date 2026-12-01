#include "solver.h"
#include "perpendicular_checks.h"
#include "rack_subsets.h"
#include "row_windows.h"

#include <algorithm>
#include <optional>

#ifdef SCRABBLE_TRACE_ROW_REBUILDS
void trace_row_rebuild(Direction direction, uint8_t row);
#endif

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

// The only empty squares with changed prefix/suffix words border a run containing a new tile.
uint16_t gaps_at_changed_runs(uint16_t occupied, uint16_t placed)
{
    uint16_t gaps = 0;
    while (placed) {
        const uint8_t tile = __builtin_ctz(placed);
        uint8_t start = tile, end = tile + 1;
        while (start > 0 && (occupied & bit_at_u16(start - 1))) --start;
        while (occupied & bit_at_u16(end)) ++end;
        if (start > 0) gaps |= bit_at_u16(start - 1);
        if (end < BOARD_SIZE) gaps |= bit_at_u16(end);
        placed &= ~low_bit_mask_u16(end);
    }
    return gaps;
}

} // namespace

PreparedPosition::PreparedPosition(Board board, const WordTable &words, const WordPatternTable &table,
                                   const PerpendicularCheckTable &lookup)
    : dictionary(&words), patterns(&table), checks(&lookup)
{
    board.prepare_perpendicular_checks(lookup);
    for (Direction direction : {Direction::across, Direction::down}) {
        auto &view = views[static_cast<size_t>(direction)];
        std::copy_n(board.rows, BOARD_SIZE, view.tiles);
        for (uint8_t row = 0; row < BOARD_SIZE; ++row) {
            auto &prepared = view.rows[row];
            rebuild_windows(direction, row);
            prepared.check_sets.fill(PerpendicularCheckTable::all_letters);
            for (uint16_t columns = prepared.crossing_columns; columns; columns &= columns - 1u) {
                const uint8_t col = __builtin_ctz(columns);
                prepared.check_sets[col] = board.perpendicular_check_set(row, col);
            }
        }
        board.swap_views();
    }
}

void PreparedPosition::rebuild_windows(Direction direction, uint8_t row)
{
#ifdef SCRABBLE_TRACE_ROW_REBUILDS
    trace_row_rebuild(direction, row);
#endif
    auto &view = views[static_cast<size_t>(direction)];
    auto &prepared = view.rows[row];
    prepared.neighbor_columns = row_neighbor_mask(view.tiles, row);
    prepared.crossing_columns = prepared.neighbor_columns & ~view.tiles[row].occupiedMask;
    prepared.windows.clear();
    visit_row_windows(view.tiles, row, MAX_RACK_TILES,
        [&](uint8_t start, const PatternRow &pattern, uint8_t empty) {
            const uint16_t span = low_bit_mask_u16(pattern.length) << start;
            prepared.windows.push_back({patterns->get(pattern), span, start, empty});
        });
}

DirectionalCounts apply_move_and_count(PreparedPosition &position, const std::vector<PlacedTile> &move, SortedRack rack)
{
    uint16_t placed[2][BOARD_SIZE]{};
    for (const auto &tile : move) {
        auto place = [&](size_t view, uint8_t row, uint8_t col) {
            auto &tiles = position.views[view].tiles[row];
            tiles.tiles |= RowTiles(tile.letter) << row_tile_shift_at_col(col);
            tiles.occupiedMask |= bit_at_u16(col);
            placed[view][row] |= bit_at_u16(col);
        };
        place(0, tile.row, tile.col);
        place(1, tile.col, tile.row);
    }
    for (Direction direction : {Direction::across, Direction::down}) {
        const size_t index = static_cast<size_t>(direction);
        auto &view = position.views[index];
        auto &crossing_view = position.views[1 - index];
        for (uint8_t row = 0; row < BOARD_SIZE; ++row) {
            const uint16_t added = placed[index][row];
            if (added || row_neighbor_mask(view.tiles, row) != view.rows[row].neighbor_columns) {
                position.rebuild_windows(direction, row);
            }
            const Row &tiles = view.tiles[row];
            for (uint16_t columns = added; columns; columns &= columns - 1u) {
                const uint8_t col = __builtin_ctz(columns);
                view.rows[row].check_sets[col] = PerpendicularCheckTable::all_letters;
            }
            uint16_t gaps = gaps_at_changed_runs(tiles.occupiedMask, added);
            while (gaps) {
                const uint8_t col = __builtin_ctz(gaps);
                crossing_view.rows[col].check_sets[row] = position.checks->letters_at_gap(tiles, col);
                gaps &= gaps - 1u;
            }
        }
    }
    return count_moves(position, rack);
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
            const auto &prepared = position.views[static_cast<size_t>(direction)].rows[row];
            const RowCrossings crossings(prepared.crossing_columns, prepared.check_sets, letters);
            for (const auto &window : prepared.windows) {
                const uint8_t empty = window.empty_count;
                if (!window.pattern || empty > rack.length ||
                    (!tracing_placements && (window.span & crossings.blocked))) {
                    continue;
                }
                count += count_window(*position.dictionary, *position.patterns, crossings, direction, row, window,
                                      subsets.keys[empty], subsets.counts[empty]);
            }
        }
        return count;
    };
    return {count_direction(Direction::across), count_direction(Direction::down)};
}
