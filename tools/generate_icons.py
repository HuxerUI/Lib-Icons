#!/usr/bin/env python3
"""
Generate HuxerUI::Icons headers, sharded compact bytecode sources, and optional registry
from a Lucide SVG icons directory.

Usage:
    python tools/generate_icons.py --lucide-dir <path-to-lucide-repo> [--version 1.91.0]
"""

from __future__ import annotations

import argparse
import math
import re
import struct
import sys
import xml.etree.ElementTree as ET
from collections import defaultdict
from pathlib import Path

# Fixed-point scale: 1/256 logical pixel (range [-128.0, 127.996], precision 0.0039px).
FP_SCALE = 256.0
ROT_SCALE = 64.0  # 1/64 degree for elliptical arc x-axis rotation.

# Bytecode opcodes (must stay in sync with src/icon_decoder.cpp)
OP_MOVE_TO = 0x01
OP_LINE_TO = 0x02
OP_HLINE_TO = 0x03
OP_VLINE_TO = 0x04
OP_QUAD_TO = 0x05
OP_CUBIC_TO = 0x06
OP_ARC_TO = 0x07
OP_CLOSE = 0x08
OP_LINE = 0x09
OP_RECT = 0x0A
OP_ROUND_RECT = 0x0B
OP_ELLIPTICAL_ROUND_RECT = 0x0C
OP_CIRCLE = 0x0D
OP_FILLED_CIRCLE = 0x0E
OP_ELLIPSE = 0x0F

# C++20/23 keywords & reserved identifiers that cannot be bare C++ variable names.
CPP_KEYWORDS = {
    "alignas", "alignof", "and", "and_eq", "asm", "atomic_cancel", "atomic_commit",
    "atomic_noexcept", "auto", "bitand", "bitor", "bool", "break", "case", "catch",
    "char", "char8_t", "char16_t", "char32_t", "class", "compl", "concept", "const",
    "consteval", "constexpr", "constinit", "const_cast", "continue", "co_await",
    "co_return", "co_yield", "decltype", "default", "delete", "do", "double",
    "dynamic_cast", "else", "enum", "explicit", "export", "extern", "false", "float",
    "for", "friend", "goto", "if", "import", "inline", "int", "long", "module",
    "mutable", "namespace", "new", "noexcept", "not", "not_eq", "nullptr", "operator",
    "or", "or_eq", "private", "protected", "public", "reflexpr", "register",
    "reinterpret_cast", "requires", "return", "short", "signed", "sizeof", "static",
    "static_assert", "static_cast", "struct", "switch", "synchronized", "template",
    "this", "thread_local", "throw", "true", "try", "typedef", "typeid", "typename",
    "union", "unsigned", "using", "virtual", "void", "volatile", "wchar_t", "while",
    "xor", "xor_eq",
    # Common POSIX / C / platform macro names in lowercase just in case.
    "linux", "unix", "small", "near", "far", "interface",
}

NUM_RE = re.compile(r"[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?")
CMD_RE = re.compile(r"[MmZzLlHhVvCcSsQqTtAa]")


def q16(value: float) -> int:
    scaled = int(round(value * FP_SCALE))
    if scaled < -32768 or scaled > 32767:
        raise ValueError(f"Coordinate {value} out of Q8.8 fixed-point range")
    return scaled


def q16_rot(degrees: float) -> int:
    # Normalize angle to (-180, 180]
    norm = ((degrees + 180.0) % 360.0) - 180.0
    scaled = int(round(norm * ROT_SCALE))
    return max(-32768, min(32767, scaled))


def pack_i16(*values: float) -> bytes:
    return struct.pack("<" + "h" * len(values), *(q16(v) for v in values))


def to_cpp_identifier(kebab_name: str) -> str:
    ident = re.sub(r"[^a-zA-Z0-9]+", "_", kebab_name).strip("_").lower()
    if not ident:
        raise ValueError(f"Cannot convert icon name {kebab_name!r} to C++ identifier")
    if ident[0].isdigit():
        ident = "icon_" + ident
    if ident in CPP_KEYWORDS:
        ident = ident + "_"
    return ident


def parse_svg_path_d(d: str, out: bytearray) -> None:
    """Parse an SVG path 'd' attribute per W3C grammar (including packed arc flags)."""
    pos = 0
    length = len(d)
    cmd = ""

    cx, cy = 0.0, 0.0  # current point
    sx, sy = 0.0, 0.0  # subpath start
    last_ctrl_x, last_ctrl_y = 0.0, 0.0
    last_cmd = ""

    def skip_ws_comma() -> None:
        nonlocal pos
        while pos < length and d[pos] in " \t\r\n,":
            pos += 1

    def read_number() -> float:
        nonlocal pos
        skip_ws_comma()
        m = NUM_RE.match(d, pos)
        if not m:
            raise ValueError(f"Expected number at pos {pos} in path: {d!r}")
        pos = m.end()
        return float(m.group(0))

    def read_flag() -> int:
        nonlocal pos
        skip_ws_comma()
        if pos >= length or d[pos] not in ("0", "1"):
            raise ValueError(f"Expected arc flag (0/1) at pos {pos} in path: {d!r}")
        flag = 1 if d[pos] == "1" else 0
        pos += 1
        return flag

    def has_more_args() -> bool:
        skip_ws_comma()
        if pos >= length:
            return False
        ch = d[pos]
        return ch in "+-.0123456789"

    while True:
        skip_ws_comma()
        if pos >= length:
            break
        if CMD_RE.match(d, pos):
            cmd = d[pos]
            pos += 1
        elif not cmd:
            raise ValueError(f"Path does not start with a command: {d!r}")

        if cmd in ("Z", "z"):
            out.append(OP_CLOSE)
            cx, cy = sx, sy
            last_cmd = cmd
            cmd = ""
            continue

        first_pair = True
        while first_pair or has_more_args():
            first_pair = False
            if cmd in ("M", "m"):
                x = read_number()
                y = read_number()
                if cmd == "m":
                    x += cx
                    y += cy
                out.append(OP_MOVE_TO)
                out.extend(pack_i16(x, y))
                cx, cy = x, y
                sx, sy = x, y
                last_cmd = cmd
                # Subsequent coordinate pairs after M/m are implicit L/l.
                cmd = "L" if cmd == "M" else "l"
            elif cmd in ("L", "l"):
                x = read_number()
                y = read_number()
                if cmd == "l":
                    x += cx
                    y += cy
                out.append(OP_LINE_TO)
                out.extend(pack_i16(x, y))
                cx, cy = x, y
                last_cmd = cmd
            elif cmd in ("H", "h"):
                x = read_number()
                if cmd == "h":
                    x += cx
                out.append(OP_HLINE_TO)
                out.extend(pack_i16(x))
                cx = x
                last_cmd = cmd
            elif cmd in ("V", "v"):
                y = read_number()
                if cmd == "v":
                    y += cy
                out.append(OP_VLINE_TO)
                out.extend(pack_i16(y))
                cy = y
                last_cmd = cmd
            elif cmd in ("C", "c"):
                x1, y1 = read_number(), read_number()
                x2, y2 = read_number(), read_number()
                x, y = read_number(), read_number()
                if cmd == "c":
                    x1 += cx
                    y1 += cy
                    x2 += cx
                    y2 += cy
                    x += cx
                    y += cy
                out.append(OP_CUBIC_TO)
                out.extend(pack_i16(x1, y1, x2, y2, x, y))
                last_ctrl_x, last_ctrl_y = x2, y2
                cx, cy = x, y
                last_cmd = cmd
            elif cmd in ("S", "s"):
                x2, y2 = read_number(), read_number()
                x, y = read_number(), read_number()
                if cmd == "s":
                    x2 += cx
                    y2 += cy
                    x += cx
                    y += cy
                if last_cmd in ("C", "c", "S", "s"):
                    x1 = 2.0 * cx - last_ctrl_x
                    y1 = 2.0 * cy - last_ctrl_y
                else:
                    x1, y1 = cx, cy
                out.append(OP_CUBIC_TO)
                out.extend(pack_i16(x1, y1, x2, y2, x, y))
                last_ctrl_x, last_ctrl_y = x2, y2
                cx, cy = x, y
                last_cmd = cmd
            elif cmd in ("Q", "q"):
                x1, y1 = read_number(), read_number()
                x, y = read_number(), read_number()
                if cmd == "q":
                    x1 += cx
                    y1 += cy
                    x += cx
                    y += cy
                out.append(OP_QUAD_TO)
                out.extend(pack_i16(x1, y1, x, y))
                last_ctrl_x, last_ctrl_y = x1, y1
                cx, cy = x, y
                last_cmd = cmd
            elif cmd in ("T", "t"):
                x, y = read_number(), read_number()
                if cmd == "t":
                    x += cx
                    y += cy
                if last_cmd in ("Q", "q", "T", "t"):
                    x1 = 2.0 * cx - last_ctrl_x
                    y1 = 2.0 * cy - last_ctrl_y
                else:
                    x1, y1 = cx, cy
                out.append(OP_QUAD_TO)
                out.extend(pack_i16(x1, y1, x, y))
                last_ctrl_x, last_ctrl_y = x1, y1
                cx, cy = x, y
                last_cmd = cmd
            elif cmd in ("A", "a"):
                rx = abs(read_number())
                ry = abs(read_number())
                rot = read_number()
                large_arc = read_flag()
                sweep = read_flag()
                x = read_number()
                y = read_number()
                if cmd == "a":
                    x += cx
                    y += cy
                flags = (large_arc & 1) | ((sweep & 1) << 1)
                out.append(OP_ARC_TO)
                out.extend(struct.pack("<hhhBhh", q16(rx), q16(ry), q16_rot(rot), flags, q16(x), q16(y)))
                cx, cy = x, y
                last_cmd = cmd
            else:
                raise ValueError(f"Unsupported SVG path command {cmd!r} in {d!r}")


def parse_points(points_str: str) -> list[tuple[float, float]]:
    nums = [float(m.group(0)) for m in NUM_RE.finditer(points_str)]
    if len(nums) % 2 != 0:
        raise ValueError(f"Odd coordinate count in points: {points_str!r}")
    return [(nums[i], nums[i + 1]) for i in range(0, len(nums), 2)]


def encode_svg_file(svg_path: Path) -> bytes:
    root = ET.parse(svg_path).getroot()
    out = bytearray()

    for elem in root:
        tag = elem.tag.split("}")[-1]
        if tag == "path":
            d = elem.attrib.get("d", "")
            if d:
                parse_svg_path_d(d, out)
        elif tag == "line":
            x1 = float(elem.attrib.get("x1", "0"))
            y1 = float(elem.attrib.get("y1", "0"))
            x2 = float(elem.attrib.get("x2", "0"))
            y2 = float(elem.attrib.get("y2", "0"))
            out.append(OP_LINE)
            out.extend(pack_i16(x1, y1, x2, y2))
        elif tag == "rect":
            x = float(elem.attrib.get("x", "0"))
            y = float(elem.attrib.get("y", "0"))
            w = float(elem.attrib.get("width", "0"))
            h = float(elem.attrib.get("height", "0"))
            rx_attr = elem.attrib.get("rx")
            ry_attr = elem.attrib.get("ry")
            rx = float(rx_attr) if rx_attr is not None else (float(ry_attr) if ry_attr is not None else 0.0)
            ry = float(ry_attr) if ry_attr is not None else rx
            if rx == 0.0 and ry == 0.0:
                out.append(OP_RECT)
                out.extend(pack_i16(x, y, w, h))
            elif math.isclose(rx, ry, abs_tol=1e-4):
                out.append(OP_ROUND_RECT)
                out.extend(pack_i16(x, y, w, h, rx))
            else:
                out.append(OP_ELLIPTICAL_ROUND_RECT)
                out.extend(pack_i16(x, y, w, h, rx, ry))
        elif tag == "circle":
            cx = float(elem.attrib.get("cx", "0"))
            cy = float(elem.attrib.get("cy", "0"))
            r = float(elem.attrib.get("r", "0"))
            fill = elem.attrib.get("fill", "none")
            is_filled = fill not in ("", "none", "transparent")
            out.append(OP_FILLED_CIRCLE if is_filled else OP_CIRCLE)
            out.extend(pack_i16(cx, cy, r))
        elif tag == "ellipse":
            cx = float(elem.attrib.get("cx", "0"))
            cy = float(elem.attrib.get("cy", "0"))
            rx = float(elem.attrib.get("rx", "0"))
            ry = float(elem.attrib.get("ry", "0"))
            out.append(OP_ELLIPSE)
            out.extend(pack_i16(cx, cy, rx, ry))
        elif tag in ("polyline", "polygon"):
            pts = parse_points(elem.attrib.get("points", ""))
            if pts:
                out.append(OP_MOVE_TO)
                out.extend(pack_i16(pts[0][0], pts[0][1]))
                for px, py in pts[1:]:
                    out.append(OP_LINE_TO)
                    out.extend(pack_i16(px, py))
                if tag == "polygon":
                    out.append(OP_CLOSE)
        else:
            raise ValueError(f"Unsupported SVG tag <{tag}> in {svg_path.name}")

    if not out:
        raise ValueError(f"SVG produced empty bytecode: {svg_path.name}")
    if len(out) > 65535:
        raise ValueError(f"SVG bytecode exceeds uint16_t max size: {svg_path.name}")
    return bytes(out)


def format_byte_array(data: bytes) -> str:
    return ", ".join(f"0x{b:02x}" for b in data)


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate HuxerUI::Icons C++ files from Lucide SVGs.")
    parser.add_argument("--lucide-dir", required=True, type=Path, help="Path to lucide repository root (containing icons/)")
    parser.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parent.parent, help="Path to Lib-Icons root")
    parser.add_argument("--version", default="unknown", help="Upstream Lucide version string")
    args = parser.parse_args()

    icons_dir = args.lucide_dir / "icons"
    if not icons_dir.is_dir():
        print(f"Error: {icons_dir} does not exist", file=sys.stderr)
        return 1

    svg_files = sorted(icons_dir.glob("*.svg"), key=lambda p: p.stem)
    if not svg_files:
        print(f"Error: no SVG files found in {icons_dir}", file=sys.stderr)
        return 1

    entries: list[tuple[str, str, bytes]] = []
    seen_idents: dict[str, str] = {}
    escaped_idents: list[tuple[str, str]] = []

    for svg_file in svg_files:
        kebab_name = svg_file.stem
        cpp_ident = to_cpp_identifier(kebab_name)
        if cpp_ident in seen_idents:
            raise ValueError(f"Identifier collision: {kebab_name} and {seen_idents[cpp_ident]} both map to {cpp_ident}")
        seen_idents[cpp_ident] = kebab_name
        if cpp_ident != kebab_name.replace("-", "_"):
            escaped_idents.append((kebab_name, cpp_ident))

        bytecode = encode_svg_file(svg_file)
        entries.append((kebab_name, cpp_ident, bytecode))

    # 1. Generate include/huxerui/icons/lucide.h
    include_dir = args.repo_root / "include" / "huxerui" / "icons"
    include_dir.mkdir(parents=True, exist_ok=True)
    lucide_header = include_dir / "lucide.h"

    header_lines = [
        "#pragma once",
        "",
        "/// @file",
        f"/// @brief Generated Lucide v{args.version} icon identifier declarations ({len(entries)} icons).",
        "///",
        "/// Generated by tools/generate_icons.py. Do not edit by hand.",
        "/// Every symbol is declared as an independent `extern const IconData` so unreferenced icons",
        "/// are discarded during link-time dead-stripping.",
        "",
        "#include <huxerui/icons/core.h>",
        "",
        "namespace huxerui::icons {",
        "",
        f"/// Upstream Lucide release version bundled by this library.",
        f'inline constexpr std::string_view kLucideVersion = "{args.version}";',
        f"/// Total number of bundled Lucide icon descriptors.",
        f"inline constexpr std::size_t kLucideIconCount = {len(entries)};",
        "",
    ]
    for _kebab, ident, _bc in entries:
        header_lines.append(f"extern const IconData {ident};")
    header_lines.extend(["", "} // namespace huxerui::icons", ""])
    lucide_header.write_text("\n".join(header_lines), encoding="utf-8", newline="\n")

    # 2. Generate sharded bytecode definitions under src/generated/lucide_<bucket>.cpp
    gen_dir = args.repo_root / "src" / "generated"
    gen_dir.mkdir(parents=True, exist_ok=True)
    for stale in gen_dir.glob("lucide_*.cpp"):
        stale.unlink()

    buckets: dict[str, list[tuple[str, str, bytes]]] = defaultdict(list)
    for item in entries:
        first = item[1][0]
        bucket = first if "a" <= first <= "z" else "misc"
        buckets[bucket].append(item)

    total_bytes = 0
    max_bytes = 0
    max_icon = ""

    for bucket, bucket_entries in sorted(buckets.items()):
        shard_path = gen_dir / f"lucide_{bucket}.cpp"
        lines = [
            f"// GENERATED by tools/generate_icons.py from Lucide v{args.version} (shard '{bucket}', {len(bucket_entries)} icons).",
            "// Do not edit by hand.",
            "",
            "#include <huxerui/icons/core.h>",
            "",
            "namespace huxerui::icons {",
            "",
        ]
        for kebab, ident, bc in bucket_entries:
            total_bytes += len(bc)
            if len(bc) > max_bytes:
                max_bytes = len(bc)
                max_icon = kebab
            lines.append(f"static constexpr std::uint8_t kData_{ident}[] = {{{format_byte_array(bc)}}};")
            lines.append(
                f'extern const IconData {ident}{{"{kebab}", kData_{ident}, static_cast<std::uint16_t>(sizeof(kData_{ident})), 24, 0}};'
            )
        lines.extend(["", "} // namespace huxerui::icons", ""])
        shard_path.write_text("\n".join(lines), encoding="utf-8", newline="\n")

    # 3. Generate registry table header included ONLY by src/icon_registry.cpp
    registry_inc = gen_dir / "lucide_registry_table.inc"
    reg_lines = [
        f"// GENERATED by tools/generate_icons.py from Lucide v{args.version} ({len(entries)} icons).",
        "// Included exclusively by src/icon_registry.cpp so unreferenced builds never link all icons.",
        "// Entries are sorted lexicographically by IconData::name for binary search.",
        "",
    ]
    for _kebab, ident, _bc in sorted(entries, key=lambda e: e[0]):
        reg_lines.append(f"&huxerui::icons::{ident},")
    reg_lines.append("")
    registry_inc.write_text("\n".join(reg_lines), encoding="utf-8", newline="\n")

    # 4. Generate modules/icons.cppm matching huxerui.rules C++23 module format
    modules_dir = args.repo_root / "modules"
    modules_dir.mkdir(parents=True, exist_ok=True)
    module_file = modules_dir / "icons.cppm"
    core_exports = [
        "AllIcons",
        "ClearAssetCache",
        "FindByName",
        "Icon",
        "IconData",
        "IconSize",
        "IconStyle",
        "IconTone",
        "ResolveIconSize",
        "ResolveIconTone",
        "ToVectorAsset",
        "VectorOptions",
        "kLucideIconCount",
        "kLucideVersion",
    ]
    mod_lines = [
        "// GENERATED by huxerui.rules / tools/generate_icons.py from the public headers -- do not edit by hand.",
        "//",
        "// `import huxerui.icons;` and including the headers below reach the same entities. The mcpp",
        "// build rewrites this file when the headers change; to write it yourself, set",
        "// `cpp_modules_gen = false` under [package.metadata.huxerui].",
        "",
        "module;",
        "",
        "#include <typeinfo>",
        "#include <huxerui/icons.h>",
        "#include <huxerui/icons/registry.h>",
        "",
        "export module huxerui.icons;",
        "",
        "export import huxerui;",
        "",
        "export namespace huxerui::icons {",
    ]
    for sym in sorted(core_exports + [ident for _kebab, ident, _bc in entries]):
        mod_lines.append(f"    using huxerui::icons::{sym};")
    mod_lines.extend(["}", ""])
    module_file.write_text("\n".join(mod_lines), encoding="utf-8", newline="\n")

    # 5. Write THIRD_PARTY_LICENSES.md if upstream LICENSE is present
    upstream_license = args.lucide_dir / "LICENSE"
    if upstream_license.is_file():
        license_text = upstream_license.read_text(encoding="utf-8").strip()
        third_party = args.repo_root / "THIRD_PARTY_LICENSES.md"
        third_party.write_text(
            f"# Third-Party Licenses\n\n"
            f"## Lucide Icons (v{args.version})\n\n"
            f"Source: https://github.com/lucide-icons/lucide\n\n"
            f"```text\n{license_text}\n```\n",
            encoding="utf-8",
            newline="\n",
        )

    avg = total_bytes / len(entries)
    print(f"Generated {len(entries)} icons across {len(buckets)} shards (Lucide v{args.version}).")
    print(f"Total bytecode: {total_bytes:,} bytes ({total_bytes / 1024:.1f} KiB), avg {avg:.1f} B/icon, max {max_bytes} B ({max_icon}).")
    if escaped_idents:
        print(f"Escaped {len(escaped_idents)} C++ identifiers: {escaped_idents[:15]}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
