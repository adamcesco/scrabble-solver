#include "perpendicular_checks.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace {
constexpr uint32_t absent_prefix = 0x1FFFF;
constexpr uint32_t absent_suffix = 0x7FFF;
constexpr uint32_t ineligible = UINT32_MAX;
constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";

bool occupied(const Row &row, int col)
{
    return col >= 0 && col < BOARD_SIZE && (row.occupiedMask & (1u << col));
}

constexpr uint32_t packed_pair(uint32_t prefix, uint32_t suffix)
{
    return (prefix << 15) | suffix;
}

uint32_t assign_role(uint32_t &role, uint32_t &next_id)
{
    if (role == ineligible) {
        role = next_id++;
    }
    return role;
}
}

PerpendicularCheckTable::PerpendicularCheckTable(const WordTable &dictionary)
{
    roles_by_word.reserve(dictionary.count + alphabet.size() + 1);
    for (std::string_view word : dictionary.word_set) {
        roles_by_word.try_emplace(word);
    }
    for (size_t i = 0; i < alphabet.size(); ++i) {
        roles_by_word.try_emplace(alphabet.substr(i, 1));
    }
    roles_by_word.emplace("", RoleIds{absent_prefix, absent_suffix});

    uint32_t next_prefix = 0, next_suffix = 0;
    for (std::string_view word : dictionary.word_set) {
        if (word.size() < MIN_WORD_LEN || word.size() > BOARD_SIZE ||
            !std::all_of(word.begin(), word.end(), [](char c) { return c >= 'A' && c <= 'Z'; })) {
            continue;
        }
        for (size_t gap = 0; gap < word.size(); ++gap) {
            auto left = roles_by_word.find(word.substr(0, gap));
            auto right = roles_by_word.find(word.substr(gap + 1));
            if (left == roles_by_word.end() || right == roles_by_word.end()) {
                continue;
            }
            uint32_t prefix = assign_role(left->second.prefix, next_prefix);
            uint32_t suffix = assign_role(right->second.suffix, next_suffix);
            letters_by_pair[packed_pair(prefix, suffix)] |= 1u << (word[gap] - 'A');
        }
    }
}

struct PerpendicularCheckTable::Run {
    int first, end;  // Occupied columns [first, end).
    RoleIds roles;
};

PerpendicularCheckTable::Run PerpendicularCheckTable::read_run(const Row &row, int tile) const
{
    // The nearest empty column on each side bounds the run. Bit BOARD_SIZE
    // is always empty, including when the run reaches the right edge.
    const unsigned empty = ~static_cast<unsigned>(row.occupiedMask);
    const unsigned left_gaps = empty & ((1u << tile) - 1);
    const int first = left_gaps ? std::numeric_limits<unsigned>::digits - __builtin_clz(left_gaps) : 0;
    const int end = tile + __builtin_ctz(empty >> tile);

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    const char *letters = reinterpret_cast<const char *>(&row.tiles) + first;
#else
    char letters[BOARD_SIZE];
    for (int col = first; col < end; ++col) {
        letters[col - first] = char(row.tiles >> row_tile_shift_at_col(col));
    }
#endif
    const auto found = roles_by_word.find({letters, size_t(end - first)});
    return {first, end, found == roles_by_word.end() ? RoleIds{} : found->second};
}

uint32_t PerpendicularCheckTable::letters_for(uint32_t prefix, uint32_t suffix) const
{
    if (prefix == ineligible || suffix == ineligible) {
        return 0;
    }
    if (prefix == absent_prefix && suffix == absent_suffix) {
        return all_letters;
    }
    auto found = letters_by_pair.find(packed_pair(prefix, suffix));
    return found == letters_by_pair.end() ? 0 : found->second;
}

PerpendicularCheckTable::EndGaps PerpendicularCheckTable::changed_run_checks(const Row &row,
                                                                            uint16_t newly_occupied) const
{
    const Run changed = read_run(row, __builtin_ctz(newly_occupied));
    EndGaps gaps;
    if (changed.first > 0) {
        const auto col = static_cast<uint8_t>(changed.first - 1);
        const auto prefix = occupied(row, col - 1) ? read_run(row, col - 1).roles.prefix : absent_prefix;
        gaps.entries[gaps.count++] = {col, letters_for(prefix, changed.roles.suffix)};
    }
    if (changed.end < BOARD_SIZE) {
        const auto col = static_cast<uint8_t>(changed.end);
        const auto suffix = occupied(row, col + 1) ? read_run(row, col + 1).roles.suffix : absent_suffix;
        gaps.entries[gaps.count++] = {col, letters_for(changed.roles.prefix, suffix)};
    }
    return gaps;
}

struct Board::RunIndex {
    struct GapRoles {
        uint32_t prefix = absent_prefix;
        uint32_t suffix = absent_suffix;
    };
    const PerpendicularCheckTable &lookup;
    GapRoles gaps[BOARD_SIZE][BOARD_SIZE];

    RunIndex(const Row (&rows)[BOARD_SIZE], const PerpendicularCheckTable &lookup) : lookup(lookup)
    {
        for (int row = 0; row < BOARD_SIZE; ++row) {
            for (int col = 0; col < BOARD_SIZE; ++col) {
                if (!occupied(rows[row], col)) continue;
                const auto run = lookup.read_run(rows[row], col);
                if (run.first > 0) gaps[row][run.first - 1].suffix = run.roles.suffix;
                if (run.end < BOARD_SIZE) gaps[row][run.end].prefix = run.roles.prefix;
                col = run.end;  // Skip the empty square after the run.
            }
        }
    }
};

void Board::prepare_perpendicular_checks(const PerpendicularCheckTable &lookup)
{
    auto normal = std::make_shared<RunIndex>(rows, lookup);
    perpendicular_runs = std::make_shared<RunIndex>(perpendicularRows, lookup);
    normal_runs = std::move(normal);
}

uint32_t Board::perpendicular_check_set(uint8_t row, uint8_t col) const
{
    if (!perpendicular_runs) {
        throw std::logic_error("Prepare perpendicular checks before querying the board");
    }
    const auto &gap = perpendicular_runs->gaps[col][row];
    return perpendicular_runs->lookup.letters_for(gap.prefix, gap.suffix);
}
