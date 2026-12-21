"""CPU capabilities exposed by libcpuinfo. Frequencies in MHz, caches in bytes."""
import json
import os
from pathlib import Path
from typing import NamedTuple

from _cpuinfo_native import snapshot as _snapshot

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
    usable: dict


def _nodes():
    try:
        return tuple(sorted(int(p.name[4:]) for p in
                            Path("/sys/devices/system/node").glob("node[0-9]*")
                            if p.name[4:].isdigit()))
    except OSError:
        return ()


_PUBLIC = tuple(name for name in _Snapshot._fields
                if name not in {"general", "architecture_flags", "usable"})


class Cache(NamedTuple):
    l1: int | None
    l2: int | None
    l3: int | None


class CPUInfo:
    """One independent snapshot. Use supports() for vector dispatch."""

    __slots__ = ("_data", "_nodes", "_logical")

    def __init__(self):
        self._data = _Snapshot(*_snapshot())
        self._nodes = _nodes()
        self._logical = os.cpu_count()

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

    @property
    def cache(self):
        """Total reported bytes per level. None indicates no descriptor."""
        return Cache(*(sum(size for label, size in self.caches
                           if label.startswith(f"L{level} ")) or None
                       for level in (1, 2, 3)))

    @property
    def features(self):
        """Advertised flags, including extensions requiring extra OS support."""
        return {"general": self._data.general.copy(),
                "architecture": self._data.architecture_flags.copy()}

    @property
    def usable_features(self):
        return frozenset(self._data.usable)

    def supports(self, *names: str) -> bool:
        """Require every named feature. Unknown names fail closed."""
        usable = self._data.usable
        for name in names:
            if name.lower() not in usable:
                return False
        return True

    @property
    def topology(self):
        return {"cores_per_package": self.cores, "threads_per_core": self.threads,
                "logical_cpus": self._logical}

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
                               topology=self.topology, numa_nodes=self.numa_nodes,
                               virtualization=self.virtualization), sort_keys=True)
