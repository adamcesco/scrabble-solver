#include "case_input.h"
#include "perpendicular_checks.h"
#include "prepared_position_snapshot.h"

#include <iostream>

namespace {
using Rebuilds = std::array<std::array<unsigned, BOARD_SIZE>, 2>;
Rebuilds rebuilds{};

// Read the original board cell by cell, transposing coordinates for the down view.
char tile(const Board &board, Direction direction, int row, int col)
{
    if (row < 0 || row >= BOARD_SIZE) return 0;
    if (direction == Direction::down) std::swap(row, col);
    return (board.rows[row].tiles >> row_tile_shift_at_col(col)) & ROW_TILE_MASK;
}

bool row_changed(const Board &before, const Board &after, Direction direction, int row)
{
    for (int col = 0; col < BOARD_SIZE; ++col) {
        if (tile(before, direction, row, col) != tile(after, direction, row, col)) return true;
        const auto has_neighbor = [&](const Board &board) {
            return tile(board, direction, row - 1, col) || tile(board, direction, row + 1, col);
        };
        if (has_neighbor(before) != has_neighbor(after)) return true;
    }
    return false;
}

std::string check_rebuilds(const PostMoveCase &input, Direction direction)
{
    std::string rows;
    for (int row = 0; row < BOARD_SIZE; ++row) {
        const unsigned expected = row_changed(input.before, input.after, direction, row);
        const unsigned observed = rebuilds[static_cast<size_t>(direction)][row];
        if (expected != observed) {
            const std::string view = direction == Direction::across ? "across" : "down";
            throw std::runtime_error(view + " row " + std::to_string(row) + ": expected "
                                     + std::to_string(expected) + " rebuilds, observed "
                                     + std::to_string(observed));
        }
        if (observed) {
            if (!rows.empty()) rows += ' ';
            rows += std::to_string(row);
        }
    }
    return rows;
}

void qualify(const PostMoveCase &input, const WordTable &words, const WordPatternTable &patterns,
             const PerpendicularCheckTable &checks)
{
    const PreparedPosition saved(input.before, words, patterns, checks);
    PreparedPosition working = saved;
    const PreparedPosition fresh(input.after, words, patterns, checks);
    rebuilds = {};
    const auto post_move = apply_move_and_count(working, input.move, input.rack);
    const auto across_rows = check_rebuilds(input, Direction::across);
    const auto down_rows = check_rebuilds(input, Direction::down);
    PreparedPositionSnapshot::check(working, fresh, "post-move position");
    const auto solve_only = count_moves(fresh, input.rack);

    check_counts("post-move", post_move, input.expected);
    check_counts("solve-only", solve_only, input.expected);
    working = saved;
    // Independent preparation also detects mutation of the saved pre-move copy.
    PreparedPositionSnapshot::check(working, PreparedPosition(input.before, words, patterns, checks),
                                    "restored position");
    std::cout << input.name << ',' << input.expected.across << ',' << input.expected.down << ','
              << post_move.across << ',' << post_move.down << ',' << solve_only.across << ','
              << solve_only.down << ',' << across_rows << ',' << down_rows << ",match,match\n";
}
} // namespace

void trace_row_rebuild(Direction direction, uint8_t row)
{
    ++rebuilds[static_cast<size_t>(direction)][row];
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        std::cerr << "usage: post_move_qualification DICTIONARY CACHE|-\n";
        return 1;
    }
    try {
        auto words = WordTable::from_file(argv[1]);
        auto patterns = std::string_view(argv[2]) == "-" ? WordPatternTable::from_words(words)
                                                         : WordPatternTable::load(words, argv[2]);
        if (patterns.is_empty()) throw std::runtime_error("could not prepare the word pattern table");
        PerpendicularCheckTable checks(words);
        size_t size;
        if (!(std::cin >> size) || !size) throw std::runtime_error("missing case count");
        std::cout << "case,expected_across,expected_down,post_move_across,post_move_down,"
                     "solve_only_across,solve_only_down,rebuilt_across_rows,rebuilt_down_rows,"
                     "prepared_state,restored_state\n";
        for (size_t i = 0; i < size; ++i) {
            const auto input = read_post_move_case(std::cin);
            try {
                qualify(input, words, patterns, checks);
            } catch (const std::exception &error) {
                throw std::runtime_error(input.name + ": " + error.what());
            }
        }
        words.destroy();
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
