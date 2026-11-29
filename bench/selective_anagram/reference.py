"""Frozen candidate-decision reference for single-solver qualification."""
from bench.measurement_support.benchmark_inputs import ROOT

REVISION = "823763cf735c1930fd357cff0bd5e155aa47341d"
DICTIONARY = "dictionaries/sample_dictionary.txt"
CACHE = "caches/pattern_and_rack_anagram_to_words.cache"
# Games, candidate decisions, and accepted decisions in the four-way archive.
COHORTS = {"development": (30, 72530, 12939), "held-out": (96, 229655, 41494)}
