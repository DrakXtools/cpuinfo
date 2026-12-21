import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

import CPUInfo as lib


class CapabilityTests(unittest.TestCase):
    def test_lightweight(self):
        full = lib.CPUInfo()
        with patch.object(lib, "_snapshot", side_effect=AssertionError), \
             patch.object(lib, "_core_counts", side_effect=AssertionError), \
             patch.object(lib, "_nodes", side_effect=AssertionError):
            quick = lib.capabilities()
        self.assertIsInstance(quick.usable_features, frozenset)
        self.assertEqual(full.usable_features, quick.usable_features)
        self.assertIs(quick.usable_features, quick.usable_features)
        self.assertEqual(json.loads(quick.to_json())["usable_features"],
                         sorted(full.usable_features))
        flags = set().union(*full.features.values())
        for name in flags:
            info = quick.explain(name.upper())
            self.assertEqual(info, full.explain(name))
            self.assertTrue(info["advertised"])
            self.assertEqual(info["usable"], quick.supports(name))
            self.assertEqual(info["reason"] == "usable", quick.supports(name))
        self.assertEqual(quick.explain("made-up")["reason"], "unknown_feature")
        opposite = "bigendian" if sys.byteorder == "little" else "littleendian"
        self.assertEqual(quick.explain(opposite)["reason"], "not_advertised")

    def test_blocked(self):
        caps = lib.Capabilities(frozenset({"avx2"}), {"avx512f": "xcr0_opmask_zmm_disabled"})
        self.assertFalse(caps.supports("avx2", "AVX512F"))
        answer = caps.explain("AVX512F")
        self.assertEqual(answer, {"name": "avx512f", "usable": False,
                                  "advertised": True, "reason": "xcr0_opmask_zmm_disabled"})
        answer.clear()
        self.assertEqual(json.loads(caps.to_json())["blocked_features"]["avx512f"],
                         caps.explain("avx512f")["reason"])

    def test_cache_details(self):
        cpu = lib.CPUInfo()
        details = cpu.cache_details
        self.assertIsInstance(details, tuple)
        self.assertEqual(len(cpu.caches), len(details))
        self.assertEqual(len(cpu.cache), 3)
        for (_, size), detail in zip(cpu.caches, details):
            self.assertEqual(detail.size_bytes, None if detail.kind == "trace" else size)
        self.assertEqual(json.loads(cpu.to_json())["cache_details"],
                         json.loads(json.dumps([d._asdict() for d in details])))
        data = lib.CacheDetail(1, "data", 65536, 64, 8, (0, 2))
        code = lib.CacheDetail(1, "code", 32768, 128, 8, (0,))
        c = lib.Cache(98304, None, None, (data, code))
        self.assertEqual((c.l1d, c.l1i, c.line_size), (65536, 32768, None))
        self.assertEqual(tuple(c), (98304, None, None))
        for synthetic in (c._replace(l1=1), lib.Cache._make([1, 2, 3])):
            self.assertEqual((synthetic.l1d, synthetic.l1i, synthetic.line_size),
                             (None, None, None))

    @unittest.skipUnless(hasattr(os, "sched_setaffinity"), "requires thread affinity")
    def test_restricted_affinity(self):
        previous = os.sched_getaffinity(0)
        chosen = max(previous)
        try:
            os.sched_setaffinity(0, {chosen})
            cpu = lib.CPUInfo()
            self.assertEqual(os.sched_getaffinity(0), {chosen})
        finally:
            os.sched_setaffinity(0, previous)
        self.assertEqual(cpu.available_cpus, (chosen,))
        self.assertEqual(cpu.topology["logical_cpus"], os.cpu_count())
        self.assertIn(cpu.physical_cores, (1, None))
        self.assertEqual(json.loads(cpu.to_json())["topology"]["available_cpus"], [chosen])

    def test_cpulist(self):
        self.assertEqual(lib._cpu_list("0,2-4,10000"), (0, 2, 3, 4, 10000))
        self.assertEqual(lib._cpu_list("0"), (0,))
        for text in ("", "1,,2", "1,", "-1", "2-1", "2,1", "1-4,4", "+5",
                     "1-3-4", "0-999999999", "1\x00", "1\n2", "a"):
            self.assertIsNone(lib._cpu_list(text), text)

    def test_mixed_smt(self):
        with tempfile.TemporaryDirectory() as path:
            root = Path(path)
            base = root / "devices/system/cpu"
            for i in range(12):
                topo = base / f"cpu{i}/topology"
                topo.mkdir(parents=True)
                name = "thread_siblings_list" if i % 2 else "core_cpus_list"
                group = f"{i % 4},{i % 4 + 4}" if i < 8 else str(i)
                (topo / name).write_text(group + "\n")
            for kind, text in (("core", "0-7"), ("atom", "8-11")):
                pmu = root / f"bus/event_source/devices/cpu_{kind}"
                pmu.mkdir(parents=True)
                (pmu / "cpus").write_text(text)
            counts = lib._core_counts
            self.assertEqual(counts(range(12), "x86_64", root), (8, 4, 4))
            self.assertEqual(counts((4, 5, 9), "x86_64", root), (3, 2, 1))
            self.assertEqual(counts((0, 4), "x86_64", root), (1, 1, 0))
            (pmu / "cpus").write_text("6-11")
            self.assertEqual(counts(range(12), "x86_64", root), (8, None, None))
            (base / "cpu8/topology/core_cpus_list").unlink()
            self.assertEqual(counts(range(12), "x86_64", root), (None, None, None))

    def test_guest_multiple_sockets(self):
        with tempfile.TemporaryDirectory() as path:
            proc = Path(path) / "cpuinfo"
            proc.write_text("".join(
                f"processor : {n}\nphysical id : {n // 2}\ncore id : 0\n\n"
                for n in range(4)))
            self.assertEqual(lib._proc_core_count({0, 1, 2, 3}, proc), 2)
            with patch.object(Path, "is_dir", side_effect=PermissionError):
                self.assertEqual(lib._core_counts((0, 1), "x86_64", Path(path), proc),
                                 (1, None, None))
                self.assertEqual(lib._core_counts((0, 1), "arm", Path(path), proc),
                                 (None, None, None))
            self.assertIsNone(lib._proc_core_count({0, 7}, proc))
