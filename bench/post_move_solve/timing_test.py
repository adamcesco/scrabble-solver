"""The shuffled paired schedule and game-level latency report."""

import unittest
from collections import Counter

from bench.post_move_solve.timing import analyze, scheduled_pairs


class TimingReportTest(unittest.TestCase):
    def test_schedule_shuffles_each_round_and_alternates_each_turn(self):
        blocks = list(scheduled_pairs(3))
        self.assertEqual(blocks[:3], [(0, 1, ("post-move", "solve-only")),
                                      (2, 1, ("post-move", "solve-only")),
                                      (1, 1, ("solve-only", "post-move"))])
        for rep in range(1, 41):
            self.assertCountEqual([i for i, r, _ in blocks if r == rep], [0, 1, 2])
        for i in range(3):
            orders = [order for index, _, order in blocks if index == i]
            self.assertEqual(Counter(orders), {("post-move", "solve-only"): 20,
                                               ("solve-only", "post-move"): 20})
            self.assertTrue(all(right == left[::-1] for left, right in zip(orders, orders[1:])))

    def test_report_preserves_negative_differences_and_weights_stages_equally(self):
        cases = [dict(case=name, stage=stage, across=13, down=5) for name, stage in
                 [("a#2", "early"), ("b#3", "early"), ("c#4", "middle"), ("d#5", "late")]]
        rows = []
        for i, rep, order in scheduled_pairs(4):
            # Each turn has 20 samples one microsecond above and 20 below its mean.
            post_us = [104, 110, 92, 95][i] + (1 if rep % 2 else -1)
            rows.append(dict(case=cases[i]["case"], stage=cases[i]["stage"], repetition=str(rep),
                             first_mode=order[0], post_move_ns=str(post_us * 1000), solve_only_ns="100000",
                             post_move_across="13", post_move_down="5", solve_only_across="13", solve_only_down="5"))
        turns, summary = analyze(cases, rows)
        self.assertEqual([turn["difference_us"] for turn in turns], [4, 10, -8, -5])
        self.assertEqual(turns[2], dict(case="c#4", stage="middle", pairs=40, post_move_us=92,
                                        solve_only_us=100, difference_us=-8))
        self.assertEqual(summary, dict(games=4, pairs=160, post_move_us=98, solve_only_us=100,
                                       difference_us=-2, low95_us=-3, high95_us=-1))

    def test_report_rejects_wrong_turn_order_counts_or_elapsed_time(self):
        case = dict(case="a#3", stage="early", across=13, down=5)
        row = dict(**case, repetition="1", first_mode="post-move", post_move_ns="100", solve_only_ns="200",
                   post_move_across="13", post_move_down="5", solve_only_across="13", solve_only_down="5")
        for field, wrong, reason in [("case", "b#2", "schedule"), ("stage", "late", "schedule"),
                                     ("repetition", "2", "schedule"), ("first_mode", "solve-only", "schedule"),
                                     ("post_move_across", "12", "counts"), ("solve_only_down", "4", "counts"),
                                     ("post_move_ns", "0", "elapsed")]:
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, reason):
                analyze([case], [row | {field: wrong}])


if __name__ == "__main__":
    unittest.main()
