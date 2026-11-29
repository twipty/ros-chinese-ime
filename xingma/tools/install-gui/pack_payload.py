#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Build deterministic RCDATA payloads for the self-contained GUI installer.

The four payloads (rosxingma.ime, install-rosxingma.exe, roxingma-table.exe,
rosxingma-config.exe) are deflate-compressed with a fixed level and emitted as
text-escaped bytes, so no binary artefact is committed and two builds produce
identical bytes.

Usage:
  pack_payload.py --ime build/rosxingma.ime \
      --cli build/install-rosxingma.exe \
      --table-cli build/rosxingma-table.exe \
      --config build/rosxingma-config.exe \
      --out build/gui_payload
"""

import argparse
import hashlib
import zlib
from pathlib import Path


def rc_byte_macro(lines, macro, data):
    """windres-safe RCDATA string: one \\xHH escape per byte, NUL-safe."""
    lines.append(f"#define {macro} \\")
    for start in range(0, len(data), 16):
        chunk = data[start:start + 16]
        text = "".join(f"\\x{b:02X}" for b in chunk)
        suffix = " \\" if start + 16 < len(data) else ""
        lines.append(f'    "{text}"{suffix}')
    lines.append("")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ime", type=Path, required=True)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--table-cli", type=Path, required=True)
    parser.add_argument("--config", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()

    specs = [
        ("IME", "Ime", 101, args.ime),
        ("CLI", "Cli", 102, args.cli),
        ("TABLECLI", "TableCli", 103, args.table_cli),
        ("CONFIG", "Config", 104, args.config),
    ]
    payloads = []
    for label, cpp_name, resource_id, path in specs:
        raw = path.read_bytes()
        compressed = zlib.compress(raw, 9)
        if zlib.decompress(compressed) != raw:
            raise RuntimeError(f"{label}: compression round-trip failed")
        payloads.append({
            "label": label,
            "cpp": cpp_name,
            "id": resource_id,
            "raw_size": len(raw),
            "compressed": compressed,
            "crc": zlib.crc32(raw) & 0xFFFFFFFF,
            "sha": hashlib.sha256(raw).hexdigest(),
        })

    header = [
        "// RosXingMa - shape-code IME for ReactOS",
        "// SPDX-License-Identifier: MIT",
        "// GENERATED FILE - do not edit by hand.",
        "// Regenerate with: tools/install-gui/pack_payload.py",
        "",
        "#ifndef ROSXINGMA_INSTALLER_PAYLOAD_DATA_HPP",
        "#define ROSXINGMA_INSTALLER_PAYLOAD_DATA_HPP",
        "",
    ]
    for p in payloads:
        header.append(f"#define ROSXINGMA_IDR_{p['label']}_PAYLOAD {p['id']}")
    header.append("")
    header.append("#ifdef ROSXINGMA_RC_PAYLOAD_ONLY")
    header.append("")
    for p in payloads:
        rc_byte_macro(
            header, f"ROSXINGMA_{p['label']}_PAYLOAD_RC_BYTES",
            p["compressed"])
    header.append("#else  // ROSXINGMA_RC_PAYLOAD_ONLY")
    header.append("")
    header.append("#include <cstddef>")
    header.append("#include <cstdint>")
    header.append("")
    header.append("namespace roxingma {")
    header.append("namespace installer {")
    header.append("namespace payload {")
    header.append("")
    for p in payloads:
        name = p["cpp"]
        header.extend([
            f"// source SHA-256: {p['sha']}",
            f"inline constexpr std::size_t k{name}CompressedSize = "
            f"{len(p['compressed'])};",
            f"inline constexpr std::size_t k{name}UncompressedSize = "
            f"{p['raw_size']};",
            f"inline constexpr std::uint32_t k{name}Crc32 = "
            f"0x{p['crc']:08X}u;",
            "",
        ])
    header.extend([
        "}  // namespace payload",
        "}  // namespace installer",
        "}  // namespace roxingma",
        "",
        "#endif  // ROSXINGMA_RC_PAYLOAD_ONLY",
        "",
        "#endif  // ROSXINGMA_INSTALLER_PAYLOAD_DATA_HPP",
        "",
    ])

    resource = [
        "// GENERATED FILE - do not edit by hand.",
        "#define ROSXINGMA_RC_PAYLOAD_ONLY",
        '#include "payload_blob.hpp"',
        "",
    ]
    for p in payloads:
        resource.append(
            f"{p['id']} RCDATA {{ ROSXINGMA_{p['label']}_PAYLOAD_RC_BYTES }}")
    resource.append("")

    args.out.mkdir(parents=True, exist_ok=True)
    (args.out / "payload_blob.hpp").write_text(
        "\n".join(header), encoding="utf-8", newline="\n")
    (args.out / "gui_res.rc").write_text(
        "\n".join(resource), encoding="utf-8", newline="\n")
    for p in payloads:
        print(f"{p['label']}: {p['raw_size']} -> "
              f"{len(p['compressed'])} bytes (crc32={p['crc']:08X})")
    print(f"wrote {args.out}")


if __name__ == "__main__":
    main()
