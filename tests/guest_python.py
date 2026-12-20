"""Run inside the guest CPython, without site packages or a forced GIL setting."""
import sys

if not __debug__:
    raise RuntimeError("Guest checks require Python assertions")

arch, mode = sys.argv[1:]
expected_gil = mode == "gil"
assert mode in ("gil", "free")
assert sys.version_info[:2] == (3, 14)
assert sys._is_gil_enabled() == expected_gil
assert "gil" not in sys._xoptions

import _cpuinfo_native
assert _cpuinfo_native.__spec__.origin == "built-in"
assert sys._is_gil_enabled() == expected_gil

import json
import threading
from CPUInfo import CPUInfo

assert sys._is_gil_enabled() == expected_gil
shared = CPUInfo()
assert shared.architecture == arch
assert shared.supports(sys.byteorder + "endian")
assert not shared.supports("nonexistent-instruction")
assert shared.usable_features <= set().union(*shared.features.values())
assert shared.cores >= 1 and shared.threads >= 1
assert json.loads(shared.to_json())["microarchitecture"] == shared.microarchitecture

# A failed worker must fail the process, even if the exception was in a thread.
workers = 4
barrier = threading.Barrier(workers, timeout=60)
finished = [False] * workers


def exercise(index):
    barrier.wait()
    for i in range(16):
        cpu = CPUInfo() if i % 2 else shared
        assert cpu.architecture == arch
        flags = cpu.features
        flags["general"].clear()
        assert cpu.features["general"]
        assert json.loads(cpu.to_json())["features"] == cpu.features
        assert sys._is_gil_enabled() == expected_gil
    finished[index] = True


threads = [threading.Thread(target=exercise, args=(i,)) for i in range(workers)]
for thread in threads:
    thread.start()
for thread in threads:
    thread.join()
assert all(finished) and sys._is_gil_enabled() == expected_gil
print(f"PASS {arch} CPython {sys.version.split()[0]} GIL={sys._is_gil_enabled()} "
      f"workers={workers} byteorder={sys.byteorder}")
