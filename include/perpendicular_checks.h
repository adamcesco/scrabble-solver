#ifndef PERPENDICULAR_CHECKS_H
#define PERPENDICULAR_CHECKS_H

#include "board.h"
#include "word_table.h"

#include <string_view>
#include <unordered_map>

class PerpendicularCheckTable {
public:
    static constexpr uint32_t all_letters = (1u << 26) - 1;

    // The loaded dictionary owns the word storage and must outlive this table.
    explicit PerpendicularCheckTable(const WordTable &dictionary);
    PerpendicularCheckTable(WordTable &&) = delete;

private:
    friend struct Board;
    friend class PreparedPosition;

    struct EndGap {
        uint8_t col;
        uint32_t letters;
    };
    struct EndGaps {
        EndGap entries[2]{};
        uint8_t count = 0;
    };
    // All newly occupied columns in this row belong to one completed run.
    EndGaps changed_run_checks(const Row &row, uint16_t newly_occupied) const;

    struct RoleIds {
        uint32_t prefix = UINT32_MAX;
        uint32_t suffix = UINT32_MAX;
    };
    struct Run;
    Run read_run(const Row &row, int tile) const;
    uint32_t letters_for(uint32_t prefix, uint32_t suffix) const;
    std::unordered_map<std::string_view, RoleIds> roles_by_word;
    std::unordered_map<uint32_t, uint32_t> letters_by_pair;
};

#endif
