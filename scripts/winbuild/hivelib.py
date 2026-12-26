#!/usr/bin/env python3
"""Offline Windows registry hive editing with a swappable backend.

Primary backend: python3-hivex (apt: python3-hivex, libhivex — Ubuntu official
source, CI policy compliant). Fallback: vendored regipy (pure python, MIT).
Both expose the same minimal surface used by the trim/bake layers:

    hive = Hive(path)              # opens writable
    hive.set_value(key_path, name, data, reg_type)   # creates keys as needed
    hive.delete_subkey(key_path, name)
    hive.list_subkeys(key_path) -> [name, ...]
    hive.get_value(key_path, name) -> (type, bytes) or None
    hive.close()                   # commits (hivex) / saves (regipy)

    reg_type: 1 = REG_SZ (python str, stored as UTF-16LE+NUL),
              2 = REG_EXPAND_SZ (python str; SCM expands \\SystemRoot etc.),
              4 = REG_DWORD (python int),
              7 = REG_MULTI_SZ (python list[str]).
    """

import struct

REG_SZ = 1
REG_EXPAND_SZ = 2
REG_DWORD = 4
REG_MULTI_SZ = 7


class HiveError(Exception):
    pass


class _HivexBackend:
    def __init__(self, path: str) -> None:
        import hivex  # type: ignore
        self._path = path
        self._h = hivex.Hivex(path, write=True)
        if self._h is None:
            raise HiveError(f"hivex cannot open {path}")
        self._root = self._h.root()

    def _walk(self, path: str):
        node = self._root
        for part in self._split(path):
            node = self._h.node_get_child(node, part)
            if node is None:
                return None
        return node

    def _create_path(self, path: str):
        node = self._root
        for part in self._split(path):
            child = self._h.node_get_child(node, part)
            if child is None:
                child = self._h.node_add_child(node, part)
                if child is None:
                    raise HiveError(f"hivex: cannot create key {path}")
            node = child
        return node

    @staticmethod
    def _split(path: str):
        return [p for p in path.replace("/", "\\").split("\\") if p]

    def set_value(self, key_path: str, name: str, data, reg_type: int) -> None:
        node = self._walk(key_path)
        if node is None:
            node = self._create_path(key_path)
        if reg_type == REG_DWORD:
            raw = struct.pack("<I", int(data))
        elif reg_type in (REG_SZ, REG_EXPAND_SZ):
            raw = (str(data) + "\0").encode("utf-16-le")
        elif reg_type == REG_MULTI_SZ:
            parts = [str(x) for x in data]
            raw = b"".join((p + "\0").encode("utf-16-le") for p in parts) + b"\0\0"
        else:
            raise HiveError(f"unsupported reg_type {reg_type}")
        # python-hivex API: node_set_value takes a dict (the libhivex
        # hivex_value struct mapping: key/t/value), not a Value object.
        self._h.node_set_value(node, {"key": name, "t": reg_type, "value": raw})

    def delete_subkey(self, key_path: str, name: str) -> bool:
        parent = self._walk(key_path)
        if parent is None:
            return False
        child = self._h.node_get_child(parent, name)
        if child is None:
            return False
        # python-hivex: node_delete_child(node) takes ONLY the node handle
        # and deletes recursively (all values + subnodes). libguestfs
        # hivex.3: "Delete the node. All values at the node and all
        # subnodes are deleted (recursively)"; NIST CFReDS python-hivex
        # sample calls h.node_delete_child(child). The old two-arg call
        # (parent, name) raised TypeError on CI (run 51581546609: 13 trim
        # app options failed AFTER filesystem payload deletion succeeded).
        self._h.node_delete_child(child)
        return True

    def list_subkeys(self, key_path: str):
        node = self._walk(key_path)
        if node is None:
            return []
        return [self._h.node_name(n) for n in self._h.node_children(node)]

    def get_value(self, key_path: str, name: str):
        node = self._walk(key_path)
        if node is None:
            return None
        for v in self._h.node_values(node):
            if self._h.value_key(v) == name:
                # python-hivex: type and value are separate accessors
                # (value_value returns bytes only, not a (type, value) pair).
                return (self._h.value_type(v), self._h.value_value(v))
        return None

    def close(self) -> None:
        self._h.commit(self._path)


class _RegipyBackend:
    """Fallback backend (vendored regipy, pure python)."""

    def __init__(self, path: str) -> None:
        from regipy.registry import RegistryHive  # type: ignore
        from regipy.registry import RegistryType
        self._RegistryType = RegistryType
        self._path = path
        self._hive = RegistryHive(path)

    @staticmethod
    def _norm(path: str) -> str:
        p = path.replace("/", "\\")
        return "\\" + p.lstrip("\\") if not p.startswith("\\") else p

    def set_value(self, key_path: str, name: str, data, reg_type: int) -> None:
        from regipy.registry_names import RegistryType
        if reg_type == REG_DWORD:
            vt = RegistryType.REG_DWORD
        elif reg_type == REG_MULTI_SZ:
            vt = RegistryType.REG_MULTI_SZ
        elif reg_type == REG_EXPAND_SZ:
            vt = RegistryType.REG_EXPAND_SZ
        else:
            vt = RegistryType.REG_SZ
        key = self._hive.get_key(self._norm(key_path), create=True)
        if reg_type == REG_DWORD:
            key.set_value(name, int(data), vt)
        elif reg_type == REG_MULTI_SZ:
            key.set_value(name, [str(x) for x in data], vt)
        else:
            key.set_value(name, str(data), vt)

    def delete_subkey(self, key_path: str, name: str) -> bool:
        key = self._hive.get_key(self._norm(key_path))
        if key is None:
            return False
        try:
            key.delete_key(name)
            return True
        except Exception:
            return False

    def list_subkeys(self, key_path: str):
        key = self._hive.get_key(self._norm(key_path))
        return [k.name for k in key.iter_subkeys()] if key else []

    def get_value(self, key_path: str, name: str):
        key = self._hive.get_key(self._norm(key_path))
        if key is None:
            return None
        v = key.get_value(name)
        return (v.type, v.value) if v is not None else None

    def close(self) -> None:
        self._hive.flush() if hasattr(self._hive, "flush") else self._hive.save(self._path)


def open_hive(path: str):
    """Pick the best available backend (hivex > regipy)."""
    try:
        import hivex  # noqa: F401
        return _HivexBackend(path)
    except ImportError:
        pass
    try:
        import regipy  # noqa: F401
        return _RegipyBackend(path)
    except ImportError:
        raise HiveError(
            "no hive backend: install python3-hivex (apt) or vendor regipy "
            "into scripts/winbuild/vendor/regipy")


def control_set(system_hive) -> str:
    """Resolve the active ControlSet (SYSTEM\\Select\\Current) -> 'ControlSet00N'."""
    v = system_hive.get_value("Select", "Current")
    if v is None:
        return "ControlSet001"
    t, raw = v
    if t == REG_DWORD and len(raw) == 4:
        n = struct.unpack("<I", raw)[0]
        if 1 <= n <= 999:
            return f"ControlSet{n:03d}"
    return "ControlSet001"
