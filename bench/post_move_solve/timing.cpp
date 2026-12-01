#include "timing.h"

#include <iostream>

// Run in the materialized input directory. After the case records, each request
// supplies the zero-based case index and either "post-move" or "solve-only".
int main(int argc, char **argv)
{
    if (argc != 3) {
        std::cerr << "usage: post_move_timing_worker DICTIONARY CACHE|-\n";
        return 1;
    }
    try {
        auto words = WordTable::from_file(argv[1]);
        const auto patterns = std::string_view(argv[2]) == "-" ? WordPatternTable::from_words(words)
                                                               : WordPatternTable::load(words, argv[2]);
        if (patterns.is_empty()) throw std::runtime_error("could not prepare the word pattern table");
        const PerpendicularCheckTable checks(words);

        size_t size;
        if (!(std::cin >> size) || !size) throw std::runtime_error("missing case count");
        std::vector<TimingCase> cases;
        cases.reserve(size);
        for (size_t i = 0; i < size; ++i) {
            cases.emplace_back(read_post_move_case(std::cin), words, patterns, checks);
        }
        std::cout << "ready " << size << std::endl;
        size_t i;
        while (std::cin >> i) {
            std::string mode;
            if (!(std::cin >> mode) || (mode != "post-move" && mode != "solve-only")) {
                throw std::runtime_error("expected post-move or solve-only");
            }
            auto &input = cases.at(i);
            try {
                const auto sample = measure_call(input, mode == "post-move" ? Mode::post_move : Mode::solve_only);
                check_counts(mode.c_str(), sample.counts, input.expected);
                std::cout << i << ' ' << sample.ns << ' ' << sample.counts.across << ' '
                          << sample.counts.down << std::endl;
            } catch (const std::exception &error) {
                throw std::runtime_error(input.name + ": " + error.what());
            }
        }
        if (!std::cin.eof()) throw std::runtime_error("expected case index");
        words.destroy();
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
