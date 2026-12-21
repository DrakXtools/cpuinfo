import concurrent.futures
import json
import os
import subprocess
import sys
import sysconfig
import unittest

from CPUInfo import CPUInfo


class TestCPUInfo(unittest.TestCase):
    def test_free_threading(self):
        if sysconfig.get_config_var("Py_GIL_DISABLED"):
            self.assertFalse(sys._is_gil_enabled())

    def test_cli_parity(self):
        output = subprocess.check_output(["./cpuinfo"], text=True)
        lines = output.split("Processor Features\n", 1)[1].splitlines()
        flags = {line.split()[0] for line in lines if line.strip()
                 and not line.strip().startswith("[")}
        cpu = CPUInfo()
        if cpu.microarchitecture:
            self.assertIn("Microarchitecture: " + cpu.microarchitecture, output)
        self.assertEqual(flags, set(cpu.features["general"]) |
                         set(cpu.features["architecture"]))
        self.assertLessEqual(cpu.usable_features, flags)
        self.assertEqual(flags & {"littleendian", "bigendian", "middleendian"},
                         {sys.byteorder + "endian"})
        if cpu.architecture == "aarch64" and sys.platform == "linux":
            import ctypes
            getauxval = ctypes.CDLL(None).getauxval
            getauxval.argtypes = [ctypes.c_ulong]
            getauxval.restype = ctypes.c_ulong
            caps = getauxval(16)  # AT_HWCAP
            for bit, name in enumerate(("fp", "asimd", "evtstrm", "aes", "pmull",
                                        "sha1", "sha2", "crc32", "atomics")):
                self.assertEqual(name in flags, bool(caps & (1 << bit)), name)
        self.assertFalse(cpu.supports("no-such-extension"))
        self.assertFalse(cpu.supports("amx_tile"))
        if cpu.supports("avx2"):
            self.assertTrue(cpu.supports("AVX", "osxsave", "xsave"))
        if cpu.isa_level == "x86-64-v4":
            self.assertTrue(cpu.supports("avx512f", "avx512bw", "avx512vl",
                                         "avx512dq", "avx512cd"))
        if cpu.architecture == "x86_64" and os.path.exists("/proc/cpuinfo"):
            with open("/proc/cpuinfo") as stream:
                kernel = set(next(s for s in stream if s.startswith("flags")).split())
            for name in ("avx2", "avx512f", "bmi1", "bmi2"):
                self.assertEqual(cpu.supports(name), name in kernel, name)

    def test_x86_vendor(self):
        cpu = CPUInfo()
        if cpu.architecture not in ("i386", "x86_64"):
            self.skipTest("x86 CPUID only")
        output = subprocess.check_output(["./cpuinfo", "-d", "-"], text=True)
        for signature, vendor in (("GenuineIntel", "Intel"), ("AuthenticAMD", "AMD")):
            if f"Vendor ID string: '{signature}'" in output:
                self.assertEqual(cpu.vendorname, vendor)
                return
        self.skipTest("no known Intel or AMD CPUID signature")

    def test_supports(self):
        cpu = CPUInfo()
        endian = sys.byteorder + "endian"
        self.assertTrue(cpu.supports())
        self.assertTrue(cpu.supports(endian.upper(), endian))
        self.assertFalse(cpu.supports(endian, "no-such-extension"))
        self.assertFalse(cpu.supports("no-such-extension", endian))
        for group in cpu.features.values():
            for name in group:
                self.assertEqual(cpu.supports(name), name in cpu.usable_features)

    def test_snapshot(self):
        cpu = CPUInfo()
        self.assertGreaterEqual(cpu.cores, 1)
        self.assertGreaterEqual(cpu.threads, 1)
        self.assertEqual(json.loads(cpu.to_json())["features"], cpu.features)
        caches, flags = cpu.caches, cpu.features
        self.assertIsInstance(caches, tuple)
        flags["general"].clear()
        self.assertTrue(cpu.features["general"])
        del cpu
        self.assertTrue(all(size >= 0 for _, size in caches))

    def test_concurrent_snapshots(self):
        shared = CPUInfo()

        def read(i):
            cpu = shared if i % 2 else CPUInfo()
            cpu.features["architecture"].clear()
            return json.loads(cpu.to_json())["features"]

        with concurrent.futures.ThreadPoolExecutor(8) as pool:
            for flags in pool.map(read, range(128)):
                self.assertEqual(flags, shared.features)
