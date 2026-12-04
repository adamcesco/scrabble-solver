#include "solver.h"
#include "perpendicular_checks.h"
#include "rack_subsets.h"
#include "row_windows.h"

#include <algorithm>
#include <optional>

#ifdef SCRABBLE_TRACE_ROW_REBUILDS
void trace_row_rebuild(Direction direction, uint8_t row);
#endif
#ifdef SCRABBLE_TRACE_GAP_REFRESHES
void trace_gap_refresh(Direction direction, uint8_t row, uint8_t col);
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

} // namespace

void PreparedPosition::set_gap_check(Direction direction, uint8_t row, uint8_t col, uint32_t letters)
{
    views[static_cast<size_t>(direction)].rows[row].check_sets[col] = letters;
#ifdef SCRABBLE_TRACE_GAP_REFRESHES
    trace_gap_refresh(direction, row, col);
#endif
}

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
                set_gap_check(direction, row, col, board.perpendicular_check_set(row, col));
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

void PreparedPosition::refresh_checks(Direction direction, uint8_t row, uint16_t newly_occupied)
{
    const auto index = static_cast<size_t>(direction);
    auto &view = views[index];
    for (uint16_t columns = newly_occupied; columns; columns &= columns - 1u) {
        view.rows[row].check_sets[__builtin_ctz(columns)] = PerpendicularCheckTable::all_letters;
    }
    const auto gaps = checks->changed_run_checks(view.tiles[row], newly_occupied);
    const auto crossing = static_cast<Direction>(1 - index);
    for (uint8_t i = 0; i < gaps.count; ++i) {
        const auto &gap = gaps.entries[i];
        set_gap_check(crossing, gap.col, row, gap.letters);
    }
}

DirectionalCounts apply_move_and_count(PreparedPosition &position, const std::vector<PlacedTile> &move, SortedRack rack)
{
    uint16_t placed[2][BOARD_SIZE]{};
    uint16_t touched_rows[2]{};
    for (const auto &tile : move) {
        auto place = [&](size_t view, uint8_t row, uint8_t col) {
            auto &tiles = position.views[view].tiles[row];
            tiles.tiles |= RowTiles(tile.letter) << row_tile_shift_at_col(col);
            tiles.occupiedMask |= bit_at_u16(col);
            placed[view][row] |= bit_at_u16(col);
            touched_rows[view] |= bit_at_u16(row);
        };
        place(0, tile.row, tile.col);
        place(1, tile.col, tile.row);
    }
    for (Direction direction : {Direction::across, Direction::down}) {
        const size_t index = static_cast<size_t>(direction);
        auto &view = position.views[index];
        const uint16_t touched = touched_rows[index];
        // Only a touched row or an immediate neighbor can need new windows.
        uint16_t rows = (touched | (touched >> 1) | (touched << 1)) & low_bit_mask_u16(BOARD_SIZE);
        for (; rows; rows &= rows - 1u) {
            const uint8_t row = __builtin_ctz(rows);
            const uint16_t added = placed[index][row];
            if (added || row_neighbor_mask(view.tiles, row) != view.rows[row].neighbor_columns) {
                position.rebuild_windows(direction, row);
            }
            if (added) position.refresh_checks(direction, row, added);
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
