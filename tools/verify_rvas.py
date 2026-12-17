#!/usr/bin/env python3
"""Verify every GTA VI 1.0.2.1 RVA and prologue in native/src/rva_1021.h against game_scarlett_master.exe."""

import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
RVA_H = ROOT / "native" / "src" / "rva_1021.h"
DEFAULT_EXE = pathlib.Path(r"d:\GTAVI\GTA6.Xbox.v1.0.2.1-\game_scarlett_master.exe")


def parse_pe(exe_bytes: bytes):
    pe = struct.unpack_from("<I", exe_bytes, 0x3C)[0]
    coff_ts = struct.unpack_from("<I", exe_bytes, pe + 8)[0]
    nsec = struct.unpack_from("<H", exe_bytes, pe + 6)[0]
    optsz = struct.unpack_from("<H", exe_bytes, pe + 20)[0]
    img_sz = struct.unpack_from("<I", exe_bytes, pe + 24 + 56)[0]
    so = pe + 24 + optsz
    secs = []
    for i in range(nsec):
        o = so + i * 40
        name = exe_bytes[o : o + 8].rstrip(b"\0").decode("ascii", "ignore")
        vs, va, rs, ra = struct.unpack_from("<IIII", exe_bytes, o + 8)
        secs.append((name, vs, va, rs, ra))
    return coff_ts, img_sz, secs


def rva_in_pe(rva: int, secs) -> bool:
    return any(va <= rva < va + vs for _, vs, va, _, _ in secs)


def rva_to_off(rva: int, secs) -> int:
    for _, vs, va, rs, ra in secs:
        if va <= rva < va + vs:
            off = ra + (rva - va)
            return off if off < ra + rs else -1
    return -1


def main() -> int:
    exe_path = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_EXE
    if not exe_path.exists():
        print(f"SKIP: game executable not found at {exe_path} (expected on clean CI).")
        return 0

    hdr_text = RVA_H.read_text(encoding="utf-8")
    rvas = {
        m.group(1): int(m.group(2), 0)
        for m in re.finditer(r"constexpr\s+uint32_t\s+([A-Z0-9_]+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)u;", hdr_text)
    }

    exe_bytes = exe_path.read_bytes()
    coff_ts, img_sz, secs = parse_pe(exe_bytes)
    assert coff_ts == rvas["TARGET_COFF_TIMESTAMP"], f"COFF mismatch: 0x{coff_ts:08X}"
    assert img_sz == rvas["TARGET_IMAGE_SIZE"], f"ImageSize mismatch: {img_sz}"

    # Verify prologue bytes for all 4 hooked RVAs
    checks = [
        ("DISMEMBERMENT_EXECUTE", bytes([0x41, 0x57, 0x41, 0x56, 0x41, 0x55])),
        ("CRSKELETON_POSE_FUSED", bytes([0x41, 0x57, 0x41, 0x56, 0x41, 0x55])),
        ("CRSKELETON_UPDATE",     bytes([0x56, 0x57, 0x48, 0x83, 0xEC, 0x28])),
        ("SCRIPT_TICK",           bytes([0x41, 0x57, 0x41, 0x56, 0x41, 0x55])),
    ]
    for name, expected in checks:
        off = rva_to_off(rvas[name], secs)
        assert off > 0, f"Invalid RVA for {name}"
        actual = exe_bytes[off : off + len(expected)]
        assert actual == expected, f"Prologue mismatch for {name}: got {actual.hex(' ')}, expected {expected.hex(' ')}"
        print(f"  [OK] {name:24s} RVA=0x{rvas[name]:08X} prologue={actual.hex(' ')}")

    # Verify all remaining RVAs resolve inside valid PE virtual sections (including .bss tail of .data)
    for name, val in rvas.items():
        if name.startswith("TARGET_"):
            continue
        assert rva_in_pe(val, secs), f"{name} (0x{val:08X}) outside PE sections"
    print(f"ALL RVAS VERIFIED ({len(rvas) - 2} symbols checked against 1.0.2.1 COFF=0x{coff_ts:08X})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
