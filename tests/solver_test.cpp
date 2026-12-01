#include "solver.h"
#include "perpendicular_checks.h"
#include "solver_board_snapshot.h"
#include "two_window_fixture.h"

#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <type_traits>
#include <unistd.h>

static_assert(!std::is_constructible_v<PreparedPosition, Board, const WordTable &, WordPatternTable &&,
                                       const PerpendicularCheckTable &>);
static_assert(!std::is_constructible_v<PreparedPosition, Board, WordTable &&, const WordPatternTable &,
                                       const PerpendicularCheckTable &>);

static char temp_dictionary_path[128];

static void setup(void)
{
    snprintf(temp_dictionary_path, sizeof(temp_dictionary_path), "/tmp/scrabble_rack_solver_%ld.txt", (long)getpid());
}

static void cleanup_after_each(void)
{
    remove(temp_dictionary_path);
}

static void write_text_file(const char *contents)
{
    FILE *file = fopen(temp_dictionary_path, "w");
    assert(file != NULL);
    fputs(contents, file);
    fclose(file);
}

static size_t solve_with_dictionary(Board *board, const char *dictionary_contents, const char *rack)
{
    write_text_file(dictionary_contents);

    WordTable dictionary = WordTable::from_file(temp_dictionary_path);
    WordPatternTable patterns = WordPatternTable::from_words(dictionary);
    PerpendicularCheckTable lookup(dictionary);
    const PreparedPosition position(*board, dictionary, patterns, lookup);
    const auto counts = count_moves(position, SortedRack(rack));
    dictionary.destroy();

    return counts.across;
}

static void counts_words_matching_board_pattern_and_rack_subset(void)
{
    Board board = {};

    board.rows[7] = make_row(".......A.......");
    board.perpendicularRows[7] = make_row(".......A.......");

    assert(solve_with_dictionary(&board, "CAT\nDOG\n", "CT") == 1);
    assert(board.rows[7].tiles == make_row(".......A.......").tiles);
    assert(board.perpendicularRows[7].tiles == make_row(".......A.......").tiles);
}

static void rejects_candidates_with_invalid_perpendicular_words(void)
{
    Board board = {};

    board.rows[7] = make_row(".......A.......");
    board.rows[8] = make_row("......T........");
    board.perpendicularRows[6] = make_row("........T......");
    board.perpendicularRows[7] = make_row(".......A.......");

    assert(solve_with_dictionary(&board, "CAT\n", "CT") == 0);
}

static void rejects_windows_with_blank_only_patterns(void)
{
    Board board = {};

    assert(solve_with_dictionary(&board, "CAT\n", "ACT") == 0);
}

static void allows_blank_only_window_touching_neighboring_row(void)
{
    Board board = {};

    board.rows[6] = make_row(".......X.......");
    board.perpendicularRows[7] = make_row("......X........");

    assert(solve_with_dictionary(&board, "CAT\nXA\n", "ACT") > 0);
}

static void allows_blank_only_window_using_letters_after_matching_rack_length_prefix(void)
{
    Board board = {};

    board.rows[6] = make_row(".......X.......");
    board.perpendicularRows[7] = make_row("......X........");

    assert(solve_with_dictionary(&board, "CHAI\nXA\nXC\nXH\nXI\n", "ACFHIIU") > 0);
}

static void rejects_windows_that_start_inside_existing_row_word(void)
{
    Board board = {};

    board.rows[7] = make_row("XA.............");
    board.perpendicularRows[0] = make_row(".......X.......");
    board.perpendicularRows[1] = make_row(".......A.......");

    assert(solve_with_dictionary(&board, "ACT\n", "CT") == 0);
}

static void rejects_windows_that_end_inside_existing_row_word(void)
{
    Board board = {};

    board.rows[7] = make_row("............AX.");
    board.perpendicularRows[12] = make_row(".......A.......");
    board.perpendicularRows[13] = make_row(".......X.......");

    assert(solve_with_dictionary(&board, "CTA\n", "CT") == 0);
}

static void allows_window_starting_at_left_board_edge(void)
{
    Board board = {};

    board.rows[7] = make_row("CA.............");
    board.perpendicularRows[0] = make_row(".......C.......");
    board.perpendicularRows[1] = make_row(".......A.......");

    assert(solve_with_dictionary(&board, "CAT\n", "T") == 1);
}

static void allows_window_ending_at_right_board_edge(void)
{
    Board board = {};

    board.rows[7] = make_row(".............AT");
    board.perpendicularRows[13] = make_row(".......A.......");
    board.perpendicularRows[14] = make_row(".......T.......");

    assert(solve_with_dictionary(&board, "CAT\n", "C") == 1);
}

static void preserves_directional_counts_after_an_impossible_window()
{
    auto words = load_dictionary(selective_anagram_dictionary().c_str());
    PerpendicularCheckTable lookup(words);
    const SortedRack rack(two_window_rack);
    for (const auto &patterns : two_window_tables(words)) {
        auto board = two_window_board();
        board.prepare_perpendicular_checks(lookup);
        for (bool transposed : {false, true}) {
            if (transposed) board.swap_views();
            const SolverBoardSnapshot before{board};
            const PreparedPosition position(board, words, patterns, lookup);
            for (const SortedRack &candidate_rack : {rack, SortedRack("Z"), rack}) {
                const auto counts = count_moves(position, candidate_rack);
                if (candidate_rack.length == 1) {
                    assert(counts.across == 0 && counts.down == 0);
                } else {
                    assert(counts.across == (transposed ? 24u : 30u));
                    assert(counts.down == (transposed ? 30u : 24u));
                }
            }
            before.check(board);
        }
    }
    words.destroy();
}

static void run_test(const char *name, void (*test)(void))
{
    setup();
    test();
    cleanup_after_each();
    printf("PASS %s\n", name);
}

int main(void)
{
    run_test("counts_words_matching_board_pattern_and_rack_subset", counts_words_matching_board_pattern_and_rack_subset);
    run_test("rejects_candidates_with_invalid_perpendicular_words", rejects_candidates_with_invalid_perpendicular_words);
    run_test("rejects_windows_with_blank_only_patterns", rejects_windows_with_blank_only_patterns);
    run_test("allows_blank_only_window_touching_neighboring_row", allows_blank_only_window_touching_neighboring_row);
    run_test("allows_blank_only_window_using_letters_after_matching_rack_length_prefix", allows_blank_only_window_using_letters_after_matching_rack_length_prefix);
    run_test("rejects_windows_that_start_inside_existing_row_word", rejects_windows_that_start_inside_existing_row_word);
    run_test("rejects_windows_that_end_inside_existing_row_word", rejects_windows_that_end_inside_existing_row_word);
    run_test("allows_window_starting_at_left_board_edge", allows_window_starting_at_left_board_edge);
    run_test("allows_window_ending_at_right_board_edge", allows_window_ending_at_right_board_edge);
    run_test("preserves_directional_counts_after_an_impossible_window", preserves_directional_counts_after_an_impossible_window);

    return 0;
}
