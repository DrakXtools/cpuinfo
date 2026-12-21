"""Run inside the guest CPython, without site packages or a forced GIL setting."""
import sys

if not __debug__:
    raise RuntimeError("Guest checks require Python assertions")

arch, mode, *dynamic = sys.argv[1:]
expected_gil = mode == "gil"
assert mode in ("gil", "free")
version = dynamic[0] if dynamic else "3.14"
assert sys.version_info[:2] == tuple(map(int, version.split(".")))


def gil_enabled():
    if sys.version_info < (3, 13):
        return True
    return sys._is_gil_enabled()


assert gil_enabled() == expected_gil
assert "gil" not in sys._xoptions

import _cpuinfo_native
if dynamic:
    from importlib.machinery import ExtensionFileLoader
    assert isinstance(_cpuinfo_native.__loader__, ExtensionFileLoader)
    assert _cpuinfo_native.__spec__.origin == dynamic[1]
    assert "_cpuinfo_native" not in sys.builtin_module_names
else:
    assert _cpuinfo_native.__spec__.origin == "built-in"
assert gil_enabled() == expected_gil

import json
import threading
from CPUInfo import CPUInfo, capabilities

assert gil_enabled() == expected_gil
# qemu-python.sh and qemu-dynamic.sh install this fixture for the shared
# Linux cache backends. Check bytes, ordering and the legacy aggregate API.
fixture_arch = arch in {"arm", "aarch64", "mips", "mipsel", "mips64", "mips64el",
                        "riscv32", "riscv64", "loongarch64"}
expected_caches = (("L1 code cache", 32 * 1024),
                   ("L1 data cache", 64 * 1024),
                   ("L2 unified cache", 2 * 1024**2),
                   ("L3 unified cache", 8 * 1024**2),
                   ("L4 unified cache", (2**31 - 1) * 1024))


def check_caches(cpu):
    assert isinstance(cpu.caches, tuple)
    assert json.loads(cpu.to_json())["caches"] == [list(d) for d in cpu.caches]
    if fixture_arch:
        assert cpu.caches == expected_caches, (threading.current_thread().name,
                                               cpu.caches, expected_caches)
        assert cpu.cache == (96 * 1024, 2 * 1024**2, 8 * 1024**2), cpu.cache
        assert (cpu.cache.l1d, cpu.cache.l1i, cpu.cache.line_size) == (65536, 32768, 64)
        assert cpu.cache_details[0].shared_cpus == (0,)
        assert cpu.cache_details[2].shared_cpus == (0, 1, 8)
        assert cpu.cache_details[2].ways == 16
        assert cpu.cache_details[4].line_size is None
        assert cpu.cache_details[4].shared_cpus is None


shared = CPUInfo()
check_caches(shared)
if arch in {"arm", "aarch64"}:
    assert shared.frequency == 2400, shared.frequency
if arch in {"mips", "mipsel", "mips64", "mips64el"}:
    assert shared.frequency == 900, shared.frequency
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
        check_caches(cpu)
        caps = capabilities()
        assert caps.usable_features == cpu.usable_features
        assert caps.explain("nonexistent-instruction")["reason"] == "unknown_feature"
        assert caps.explain(sys.byteorder + "endian")["usable"]
        flags = cpu.features
        flags["general"].clear()
        assert cpu.features["general"]
        assert json.loads(cpu.to_json())["features"] == cpu.features
        assert gil_enabled() == expected_gil
    finished[index] = True


threads = [threading.Thread(target=exercise, args=(i,)) for i in range(workers)]
for thread in threads:
    thread.start()
for thread in threads:
    thread.join()
assert all(finished) and gil_enabled() == expected_gil
print(f"PASS {arch} CPython {sys.version.split()[0]} GIL={gil_enabled()} "
      f"workers={workers} byteorder={sys.byteorder} module={_cpuinfo_native.__spec__.origin}")
