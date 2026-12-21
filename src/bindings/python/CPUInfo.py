"""CPU capabilities exposed by libcpuinfo. Frequencies in MHz, caches in bytes."""
import json
import os
from pathlib import Path
from typing import NamedTuple

from _cpuinfo_native import capabilities as _capabilities, feature_names, snapshot as _snapshot

_KNOWN = feature_names()

__author__ = "Per Øyvind Karlsen"
__version__ = "0.2.0"


class _Snapshot(NamedTuple):
    vendorname: str
    model: str
    frequency: int
    socket: int
    cores: int
    threads: int
    architecture: str
    isa_level: str | None
    microarchitecture: str | None
    caches: tuple
    general: dict
    architecture_flags: dict
    usable: frozenset
    blocked: dict
    metadata: tuple


def _nodes():
    try:
        return tuple(sorted(int(p.name[4:]) for p in
                            Path("/sys/devices/system/node").glob("node[0-9]*")
                            if p.name[4:].isdigit()))
    except OSError:
        return ()


_PUBLIC = tuple(name for name in _Snapshot._fields
                if name not in {"general", "architecture_flags", "usable", "blocked", "metadata"})


def _cpu_list(text):
    """Parse a Linux cpulist. Reject overlaps and bound sparse/range inputs."""
    if not text:
        return None
    result = []
    for part in text.split(","):
        start, dash, stop = part.partition("-")
        stop = stop if dash else start
        if not all(s.isascii() and s.isdigit() and len(s) <= 7 for s in (start, stop)):
            return None
        lo, hi = int(start), int(stop)
        if lo > hi or hi >= 1 << 20 or (result and lo <= result[-1]):
            return None
        result.extend(range(lo, hi + 1))
    return tuple(result)


def _read_list(path):
    try:
        with open(path, "r", encoding="ascii") as stream:
            data = stream.read(8192)
        return _cpu_list(data.removesuffix("\n")) if len(data) < 8192 else None
    except (OSError, UnicodeError):
        return None


def _affinity():
    try:
        return tuple(sorted(os.sched_getaffinity(0)))
    except (AttributeError, OSError, NotImplementedError):
        return None


def _proc_core_count(allowed, path="/proc/cpuinfo"):
    """Fallback for x86 guests with no sysfs. Core IDs are package-local."""
    cores = {}
    record = {}
    try:
        with open(path, encoding="ascii", errors="replace") as stream:
            for line in stream:
                key, _, value = line.partition(":")
                key = key.strip()
                if key == "processor":
                    record = {}
                if key in ("processor", "physical id", "core id"):
                    record[key] = int(value)
                    if len(record) == 3 and min(record.values()) >= 0:
                        number = record["processor"]
                        if number in allowed:
                            cores[number] = (record["physical id"], record["core id"])
                            if len(cores) == len(allowed):
                                return len(set(cores.values()))
    except (OSError, ValueError):
        return None
    return None


def _core_counts(cpus, architecture, root=Path("/sys"), proc="/proc/cpuinfo"):
    """Count cores intersecting this thread's affinity, including partial SMT."""
    unknown = (None, None, None)
    if not cpus:
        return unknown
    allowed = set(cpus)
    base = root / "devices/system/cpu"
    try:
        has_sysfs = base.is_dir()
    except OSError:
        has_sysfs = False
    if not has_sysfs:
        if architecture in ("i386", "x86_64"):
            return _proc_core_count(allowed, proc), None, None
        return unknown
    pmu = root / "bus/event_source/devices"
    big = set(_read_list(pmu / "cpu_core/cpus") or ())
    small = set(_read_list(pmu / "cpu_atom/cpus") or ())
    classified = bool(big and small and big.isdisjoint(small))
    seen = set()
    total = performance = efficiency = 0
    for number in cpus:
        if number in seen:
            continue
        topo = base / f"cpu{number}" / "topology"
        siblings = _read_list(topo / "core_cpus_list") or _read_list(topo / "thread_siblings_list")
        if not siblings or number not in siblings or not seen.isdisjoint(siblings):
            return unknown
        seen.update(siblings)
        total += 1
        if classified:
            if big.issuperset(siblings):
                performance += 1
            elif small.issuperset(siblings):
                efficiency += 1
            else:
                classified = False
    return (total, performance, efficiency) if classified else (total, None, None)


class CacheDetail(NamedTuple):
    level: int
    kind: str
    size_bytes: int | None
    line_size: int | None
    ways: int | None
    shared_cpus: tuple[int, ...] | None


class _CacheTotals(NamedTuple):
    l1: int | None
    l2: int | None
    l3: int | None


class Cache(_CacheTotals):
    """Retain the three-element tuple interface, including unpacking."""

    # namedtuple._make and _replace may bypass __new__. Synthetic totals
    # have no underlying descriptors from which to infer geometry.
    _details = ()

    def __new__(cls, l1, l2, l3, details=()):
        obj = super().__new__(cls, l1, l2, l3)
        obj._details = details
        return obj

    def _l1(self, kind):
        return sum(d.size_bytes for d in self._details
                   if d.level == 1 and d.kind == kind and d.size_bytes) or None

    l1d = property(lambda self: self._l1("data"))
    l1i = property(lambda self: self._l1("code"))

    @property
    def line_size(self):
        sizes = {d.line_size for d in self._details if d.line_size}
        return sizes.pop() if len(sizes) == 1 else None


class Capabilities:
    """Dispatch flags for a single sample. No machine-wide cached decisions."""

    __slots__ = ("_usable", "_blocked")

    def __init__(self, usable, blocked):
        self._usable = usable
        self._blocked = blocked

    @property
    def usable_features(self):
        return self._usable

    def supports(self, *names: str) -> bool:
        """Require every named feature. Unknown names fail closed."""
        usable = self._usable
        for name in names:
            if name.lower() not in usable:
                return False
        return True

    def explain(self, name: str):
        key = name.lower()
        usable = key in self._usable
        if usable:
            reason = "usable"
        elif key in self._blocked:
            reason = self._blocked[key]
        else:
            reason = "not_advertised" if key in _KNOWN else "unknown_feature"
        return {"name": key, "advertised": usable or key in self._blocked,
                "usable": usable, "reason": reason}

    def to_json(self):
        return json.dumps({"usable_features": sorted(self._usable),
                           "blocked_features": self._blocked}, sort_keys=True)


def capabilities():
    """Sample instruction flags without fetching caches, frequency or topology."""
    return Capabilities(*_capabilities())


class CPUInfo(Capabilities):
    """One independent snapshot. Use supports() for vector dispatch."""

    __slots__ = ("_data", "_nodes", "_logical", "_available", "_counts", "_details")

    def __init__(self):
        self._data = _Snapshot(*_snapshot())
        self._nodes = _nodes()
        self._logical = os.cpu_count()
        super().__init__(self._data.usable, self._data.blocked)
        self._available = _affinity()
        self._counts = _core_counts(self._available, self.architecture)
        self._details = tuple(
            CacheDetail(level, kind, size if kind != "trace" else None,
                        line or None, ways or None, _cpu_list(shared))
            for (_, size), (level, kind, line, ways, shared)
            in zip(self.caches, self._data.metadata, strict=True)
        )

    vendorname = property(lambda self: self._data.vendorname)
    model = property(lambda self: self._data.model)
    frequency = property(lambda self: self._data.frequency)
    socket = property(lambda self: self._data.socket)
    cores = property(lambda self: self._data.cores)
    threads = property(lambda self: self._data.threads)
    architecture = property(lambda self: self._data.architecture)
    isa_level = property(lambda self: self._data.isa_level)
    microarchitecture = property(lambda self: self._data.microarchitecture)
    caches = property(lambda self: self._data.caches)
    cache_details = property(lambda self: self._details)
    available_cpus = property(lambda self: self._available)
    physical_cores = property(lambda self: self._counts[0])
    performance_cores = property(lambda self: self._counts[1])
    efficiency_cores = property(lambda self: self._counts[2])

    @property
    def cache(self):
        """Total reported bytes per level. None indicates no descriptor."""
        return Cache(*(sum(size for label, size in self.caches
                           if label.startswith(f"L{level} ")) or None
                       for level in (1, 2, 3)), details=self._details)

    @property
    def features(self):
        """Advertised flags, including extensions requiring extra OS support."""
        return {"general": self._data.general.copy(),
                "architecture": self._data.architecture_flags.copy()}

    @property
    def topology(self):
        return {"cores_per_package": self.cores, "threads_per_core": self.threads,
                "logical_cpus": self._logical, "available_cpus": self.available_cpus,
                "physical_cores": self.physical_cores,
                "performance_cores": self.performance_cores,
                "efficiency_cores": self.efficiency_cores}

    @property
    def numa_nodes(self):
        return self._nodes

    @property
    def virtualization(self):
        return {"hypervisor": self.supports("hypervisor"),
                "vmx": self.supports("vmx"), "svm": self.supports("svm")}

    def to_json(self):
        data = {name: getattr(self, name) for name in _PUBLIC}
        return json.dumps(dict(data, features=self.features,
                               usable_features=sorted(self.usable_features),
                               blocked_features=self._blocked,
                               cache_details=[d._asdict() for d in self.cache_details],
                               topology=self.topology, numa_nodes=self.numa_nodes,
                               virtualization=self.virtualization), sort_keys=True)
