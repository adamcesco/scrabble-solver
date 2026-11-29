#pragma once

#include "board.h"

#include <iomanip>
#include <sstream>
#include <stdexcept>

struct SolverBoardSnapshot {
    Board original;

    bool is_down(const Board &board) const
    {
        return board.normal_runs == original.perpendicular_runs;
    }

    void check(const Board &board) const
    {
        check_rows("across", original.rows, board.rows);
        check_rows("down", original.perpendicularRows, board.perpendicularRows);
        // These pointers identify immutable grids, including IDs that no candidate reads.
        if (board.normal_runs != original.normal_runs) {
            throw std::runtime_error("across perpendicular-check grid changed");
        }
        if (board.perpendicular_runs != original.perpendicular_runs) {
            throw std::runtime_error("down perpendicular-check grid changed");
        }
    }

private:
    static std::string hex_value(RowTiles value)
    {
        std::ostringstream out;
        out << "0x" << std::hex;
        if (auto high = static_cast<uint64_t>(value >> 64)) {
            out << high << std::setfill('0') << std::setw(16);
        }
        out << static_cast<uint64_t>(value);
        return out.str();
    }

    static void check_rows(const char *direction, const Row (&expected)[BOARD_SIZE], const Row (&actual)[BOARD_SIZE])
    {
        for (int row = 0; row < BOARD_SIZE; ++row) {
            auto check = [&](const char *field, RowTiles before, RowTiles after) {
                if (before != after) {
                    throw std::runtime_error(std::string(direction) + " row " + std::to_string(row) + " " + field +
                                             ": expected " + hex_value(before) + ", got " + hex_value(after));
                }
            };
            check("tiles", expected[row].tiles, actual[row].tiles);
            check("occupiedMask", expected[row].occupiedMask, actual[row].occupiedMask);
        }
    }
};
