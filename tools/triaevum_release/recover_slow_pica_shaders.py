"""Match slow PICA shader compilations to a portable pack and private SPIR-V cache."""

import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re
import struct
from zipfile import ZipFile, is_zipfile

from .common import atomic_write_bytes
from .merge_shader_packs import ENTRY, HEADER, MAX_BYTES, binary_hash, encode

MISS = re.compile(r"Native PICA AOT shader miss: stage=nri_fragment, source=0x([0-9a-fA-F]+), name=(\S+)")
SLOW = re.compile(r"TRIAEVUM_SHADER_COMPILE_SLOW ms=(\d+\.\d+) shader=(\S+)")
CACHE_HEADER = struct.Struct("<6I2Q")
NRI_FRAGMENT = 3
CACHE_FRAGMENT = 2
MAX_LOG_BYTES = 8 << 20
MAX_CACHE_ENTRY = 16 << 20


def read_logs(paths):
    names = defaultdict(set)
    compilations = defaultdict(list)
    for path in paths:
        if is_zipfile(path):
            with ZipFile(path) as archive:
                records = [archive.read(info) for info in archive.infolist()
                           if info.filename.endswith(".log") and info.file_size <= MAX_LOG_BYTES]
        elif path.stat().st_size <= MAX_LOG_BYTES:
            records = [path.read_bytes()]
        else:
            raise ValueError(f"Log exceeds size limit: {path}")
        found = set()
        for data in records:
            log = data.decode("utf-8", errors="replace")
            found.update((int(identifier, 16), name) for identifier, name in MISS.findall(log))
            for duration, name in SLOW.findall(log):
                compilations[name].append(float(duration))
        for identifier, name in found:
            names[name].add(identifier)

    misses = Counter(identifier for identifiers in names.values() for identifier in identifiers)
    slow_ms = Counter()
    for name, times in compilations.items():
        identifiers = names.get(name, set())
        if len(identifiers) == 1:
            slow_ms[next(iter(identifiers))] += sum(times)
    return misses, slow_ms


def pack_index(path):
    size = path.stat().st_size
    with path.open("rb") as stream:
        if not HEADER.size <= size <= MAX_BYTES:
            raise ValueError("Invalid portable pack size")
        magic, version, schema, count, reserved = HEADER.unpack(stream.read(HEADER.size))
        data_size = count * ENTRY.size
        if (magic != b"O3PSAOT\0" or version != 1 or not schema or not count or reserved
                or HEADER.size + data_size > size or data_size > MAX_CACHE_ENTRY):
            raise ValueError("Invalid portable pack index")
        table = stream.read(data_size)
    return schema, {entry[2] for entry in ENTRY.iter_unpack(table) if entry[0] == NRI_FRAGMENT}


def fnv(data, seed):
    for byte in data:
        seed = ((seed ^ byte) * 1099511628211) & 0xffffffffffffffff
    return seed


def recover_entry(path, expected_contract, requested):
    size = path.stat().st_size
    if not CACHE_HEADER.size < size <= MAX_CACHE_ENTRY:
        return None
    data = path.read_bytes()
    magic, version, stage, contract_size, source_size, words, body_size, checksum = CACHE_HEADER.unpack_from(data)
    if ((magic, version, stage) != (0x32565053, 2, CACHE_FRAGMENT) or contract_size != len(expected_contract)
            or not source_size or words < 5 or len(data) - CACHE_HEADER.size != body_size
            or contract_size + source_size + words * 4 != body_size):
        return None
    body = data[CACHE_HEADER.size:]
    if body[:contract_size] != expected_contract:
        return None
    source = body[contract_size:contract_size + source_size]
    primary = binary_hash(source)
    if primary not in requested or fnv(body, 14695981039346656037) != checksum:
        return None
    module = body[contract_size + source_size:]
    spirv = struct.unpack(f"<{words}I", module)
    if spirv[0] != 0x07230203 or spirv[3] == 0 or spirv[4] != 0:
        return None
    offset = 5
    while offset < words:
        count = spirv[offset] >> 16
        if not count or offset + count > words:
            return None
        offset += count
    secondary = fnv(source, 1099511628211 ^ source_size) or 1
    return (NRI_FRAGMENT, primary, secondary, source_size), module


def recover(logs, base_pack, caches, compiler_contract, supplement, limit):
    misses, slow_ms = read_logs(logs)
    schema, present = pack_index(base_pack)
    missing = set(misses) - present
    pending = set(sorted(missing, key=lambda key: (-slow_ms[key], -misses[key], key))[:limit])
    modules = {}
    contract = compiler_contract.encode()
    for cache in caches:
        for path in sorted(cache.rglob("*.spvc")):
            item = recover_entry(path, contract, pending)
            if item is None:
                continue
            key, module = item
            if key in modules and modules[key] != module:
                raise ValueError(f"Conflicting cache modules for source 0x{key[1]:016x}")
            modules[key] = module
    if supplement and modules:
        atomic_write_bytes(supplement, encode(schema, modules))
    return {
        "observed_misses": len(misses),
        "already_in_base_pack": len(misses) - len(missing),
        "selected": len(pending),
        "recovered_modules": len(modules),
        "unavailable": [f"{key:016x}" for key in sorted(pending - {key[1] for key in modules})],
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--log", action="append", required=True, type=Path)
    parser.add_argument("--base-pack", required=True, type=Path)
    parser.add_argument("--cache", action="append", default=[], type=Path)
    parser.add_argument("--compiler-contract", default="")
    parser.add_argument("--supplement", type=Path)
    parser.add_argument("--limit", type=int, default=32)
    args = parser.parse_args()
    if args.limit <= 0 or (args.cache and not args.compiler_contract):
        parser.error("Provide a positive limit and the exact shader compiler contract for cache recovery.")
    if args.supplement and args.supplement.exists():
        parser.error("Use a new path for the private supplement.")
    print(json.dumps(recover(args.log, args.base_pack, args.cache, args.compiler_contract,
                             args.supplement, args.limit), indent=2))
