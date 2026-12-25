"""Small exact cases for the host-only deadline and KV capacity models."""
import unittest
from research.frame_budget import (NS, Result, blocking_budget, context_budget,
                                   p99, replay, select)


class FrameBudget(unittest.TestCase):
    def test_exact_deadline_and_rounding(self):
        self.assertEqual(p99(range(100)), 98)
        r = replay([10, 10], [1], 1, NS // 10, 0)
        self.assertEqual((r.missed, r.completed), (0, 0))
        self.assertEqual(replay([0]*3, [NS], 1, 3, 0).horizon_ns, NS)

    def test_carry_and_incomplete_jobs(self):
        # A chunk started at 4 finishes at 17. The next UI finishes at 21.
        r = replay([4, 4], [13], 1, NS // 10, 0)
        self.assertEqual((r.missed, r.response_p99_ns, r.completed), (1, 11, 1))
        self.assertEqual(replay([1], [5, 5], 2, NS // 10, 0).completed, 0)
        self.assertEqual(replay([0], [5, 5], 2, NS // 10, 0).completed, 1)

    def test_admission_and_offsets(self):
        r = replay([4, 4], [13], 1, NS // 10, 0, guard_ns=13)
        self.assertEqual((r.missed, r.completed), (0, 0))
        self.assertEqual(replay([0], [4], 1, NS // 10, 1, 4).completed, 2)
        self.assertEqual(replay([0], [9, 3], 1, NS // 10, 0, offset_jobs=1).completed, 1)
        # Offsets rotate by complete jobs and never split their output rows.
        self.assertEqual(replay([0], [9, 9, 2, 2], 2, NS // 10, 0, offset_jobs=1).completed, 1)
        self.assertEqual(replay([0], [9, 9, 2, 2], 2, NS // 10, 0).completed, 0)
        with self.assertRaises(ValueError):
            replay([0], [0], 1, 1, 0)

    def test_feasibility_precedes_throughput(self):
        safe = Result(0, 5, 2, 1000, 10000)
        rare = Result(1, 4, 4, 1000, 10000)
        slow = Result(0, 6, 8, 1000, 10000)
        options = {"base": [safe, safe], "fast": [safe, rare], "tail": [slow, safe]}
        self.assertEqual(select(options, 0), "base")
        self.assertEqual(select(options, 1), "fast")
        self.assertIsNone(select({"tail": [slow]}, 1))
        self.assertIsNone(select({"idle": [Result(0, 1, 0, 1000, 10000)]}, 0))

    def test_blocking_bound(self):
        hz = NS // 10
        self.assertEqual(blocking_budget(11, hz, 0), 0)
        self.assertEqual(blocking_budget(1, 3, 1), 333333331)
        for cost in range(9):
            cap = blocking_budget(cost, hz, 1)
            self.assertEqual(cap, 9 - cost)
            for chunk in range(1, cap + 1):
                r = replay([cost, 0, cost, cost] * 10, [chunk, 1], 2, hz, 1)
                self.assertEqual(r.missed, 0)

    def test_capacity(self):
        self.assertIsNone(context_budget(11, 0, 1, 1, 1, 1, 1, 1))
        self.assertEqual(context_budget(12, 0, 1, 1, 1, 1, 1, 1), 0)
        for streams in (1, 2, 8):
            for budget in range(12, 1025):
                n = context_budget(budget, 0, 1, 1, 1, 1, 1, 1, streams)
                self.assertEqual(n % 16, 0)
                self.assertLessEqual(12 + 2 * n * streams, budget)
                self.assertGreater(12 + 2 * (n + 16) * streams, budget)
        with self.assertRaises(ValueError):
            context_budget(512, 0, 1, 1, 1, 1, 1, 1, streams=0)


if __name__ == "__main__":
    unittest.main()
