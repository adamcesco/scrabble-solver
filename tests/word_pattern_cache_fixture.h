#pragma once

#include "word_pattern_table.h"

#include <cassert>
#include <cstdlib>
#include <unistd.h>

inline WordPatternTable reload_word_pattern_table(const WordTable &words, const WordPatternTable &built)
{
    char path[] = "/tmp/scrabble_word_pattern_cache_XXXXXX";
    const int fd = mkstemp(path);
    assert(fd >= 0);
    assert(close(fd) == 0);
    assert(built.save(words, path));
    auto loaded = WordPatternTable::load(words, path);
    assert(unlink(path) == 0);
    assert(!loaded.is_empty());
    return loaded;
}
