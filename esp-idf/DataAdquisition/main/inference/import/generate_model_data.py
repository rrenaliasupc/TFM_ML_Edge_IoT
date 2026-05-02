#!/usr/bin/env python3
"""
generate_model_data.py
Convert a .tflite model binary into the model_data.h C header used by tflite_model.cc.

Usage:
    python generate_model_data.py <model.tflite> [--out <path/to/model_data.h>]

Default output: ../model_data.h  (i.e. main/inference/model_data.h)
"""

import argparse
import pathlib
import sys


def generate(tflite_path: pathlib.Path, out_path: pathlib.Path) -> None:
    data = tflite_path.read_bytes()
    n = len(data)

    lines = [
        f"/* Auto-generated from {tflite_path.name} - do not edit manually */",
        "#pragma once",
        "#include <stdint.h>",
        "",
        f"#define IMPACT_TCN_MODEL_DATA_LEN {n}U",
        "",
        "alignas(8) static const uint8_t impact_tcn_model_data[] = {",
    ]

    row = []
    for b in data:
        row.append(f"0x{b:02x}")
        if len(row) == 12:
            lines.append("    " + ", ".join(row) + ",")
            row = []
    if row:
        lines.append("    " + ", ".join(row))

    lines += ["};", ""]

    out_path.write_text("\n".join(lines), encoding="ascii")
    print(f"OK: {n} bytes ({n / 1024:.1f} KB) -> {out_path}")


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Convert .tflite model to C header array (model_data.h)"
    )
    parser.add_argument("tflite", help="Path to the .tflite model file")
    parser.add_argument(
        "--out",
        default=None,
        help="Output .h file path (default: ../model_data.h)",
    )
    args = parser.parse_args()

    tflite_path = pathlib.Path(args.tflite).resolve()
    if not tflite_path.exists():
        print(f"ERROR: model file not found: {tflite_path}", file=sys.stderr)
        sys.exit(1)

    out_path = (
        pathlib.Path(args.out).resolve()
        if args.out
        else pathlib.Path(__file__).parent.parent / "model_data.h"
    )

    generate(tflite_path, out_path)


if __name__ == "__main__":
    main()
