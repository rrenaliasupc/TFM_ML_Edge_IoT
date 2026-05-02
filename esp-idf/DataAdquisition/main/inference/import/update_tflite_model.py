#!/usr/bin/env python3
"""
update_tflite_model.py
Patch the model constants and normalisation stats in tflite_model.cc.

The stats (mean, std) must match exactly those used during training.
They can be obtained from the training notebook or from a JSON file
exported alongside the model.

Usage:
    python update_tflite_model.py --stats <stats.json> [options]
    python update_tflite_model.py --mean 0.2 10.2 0.6 1.9 1.1 -0.2 \
                                   --std  0.2  0.6 0.3 5.6 0.3  0.5

Options:
    --stats         JSON file with keys: mean, std, window_samples,
                    n_channels, threshold, arena_kb  (all optional except
                    mean and std)
    --mean          6 float values for accel_x/y/z gyro_x/y/z
    --std           6 float values for accel_x/y/z gyro_x/y/z
    --threshold     Sigmoid decision threshold (default: keep existing)
    --window        Window size in samples (default: keep existing)
    --arena-kb      Tensor arena size in KB (default: keep existing)
    --cc            Path to tflite_model.cc (default: ../tflite_model.cc)
    --dry-run       Print the patched file without writing it

Stats JSON format:
    {
        "mean": [0.20542, 10.25769, 0.59965, 1.95774, 1.11908, -0.21801],
        "std":  [0.23852,  0.60275,  0.29431, 5.63223,  0.29852,  0.54639],
        "threshold": 0.11,
        "window_samples": 100,
        "n_channels": 6,
        "arena_kb": 80
    }
"""

import argparse
import json
import pathlib
import re
import sys


N_CHANNELS = 6
CHANNEL_LABELS = ["accel_x", "accel_y", "accel_z", "gyro_x", "gyro_y", "gyro_z"]


def fmt_float(v: float) -> str:
    """Format a float as C literal with 5 decimal places."""
    return f"{v:.5f}f"


def fmt_array(values: list[float]) -> str:
    """Format 6 values as a 2-row C array body (3 values per row)."""
    a = [fmt_float(v) for v in values]
    row0 = f"{a[0]:>12}, {a[1]:>12}, {a[2]:>12},"
    row1 = f"{a[3]:>12}, {a[4]:>12}, {a[5]:>12}"
    return f"\n{row0}\n{row1}\n"


def patch_define(text: str, name: str, value: str) -> str:
    """Replace a #define <name> <value> line."""
    pattern = rf"(#define\s+{re.escape(name)}\s+)\S+"
    replacement = rf"\g<1>{value}"
    new_text, count = re.subn(pattern, replacement, text)
    if count == 0:
        print(f"WARNING: #define {name} not found in file", file=sys.stderr)
    return new_text


def patch_float_array(text: str, var_name: str, values: list[float]) -> str:
    """Replace the body of a static const float array."""
    body = fmt_array(values)
    pattern = rf"(static const float {re.escape(var_name)}\[TCN_N_CHANNELS\]\s*=\s*\{{)[^}}]+(}})"
    replacement = rf"\g<1>{body}\g<2>"
    new_text, count = re.subn(pattern, replacement, text, flags=re.DOTALL)
    if count == 0:
        print(f"WARNING: array {var_name} not found in file", file=sys.stderr)
    return new_text


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Patch tflite_model.cc with new model constants and normalisation stats"
    )
    parser.add_argument("--stats", help="JSON file with stats")
    parser.add_argument("--mean", nargs=N_CHANNELS, type=float, metavar="F",
                        help=f"{N_CHANNELS} mean values ({', '.join(CHANNEL_LABELS)})")
    parser.add_argument("--std",  nargs=N_CHANNELS, type=float, metavar="F",
                        help=f"{N_CHANNELS} std values  ({', '.join(CHANNEL_LABELS)})")
    parser.add_argument("--threshold", type=float, help="Sigmoid threshold")
    parser.add_argument("--window",    type=int,   help="Window size in samples")
    parser.add_argument("--arena-kb",  type=int,   help="Tensor arena size in KB")
    parser.add_argument("--cc", default=None,
                        help="Path to tflite_model.cc (default: ../tflite_model.cc)")
    parser.add_argument("--dry-run", action="store_true",
                        help="Print patched content without writing")
    args = parser.parse_args()

    # Load JSON stats if provided
    json_data: dict = {}
    if args.stats:
        json_path = pathlib.Path(args.stats).resolve()
        if not json_path.exists():
            print(f"ERROR: stats file not found: {json_path}", file=sys.stderr)
            sys.exit(1)
        json_data = json.loads(json_path.read_text())

    # Resolve values (CLI overrides JSON)
    mean      = args.mean      or json_data.get("mean")
    std       = args.std       or json_data.get("std")
    threshold = args.threshold or json_data.get("threshold")
    window    = args.window    or json_data.get("window_samples")
    arena_kb  = args.arena_kb  or json_data.get("arena_kb")

    if mean is None or std is None:
        parser.error("--mean and --std (or --stats JSON with 'mean'/'std') are required")

    if len(mean) != N_CHANNELS or len(std) != N_CHANNELS:
        parser.error(f"mean and std must each have exactly {N_CHANNELS} values")

    # Resolve target file
    cc_path = (
        pathlib.Path(args.cc).resolve()
        if args.cc
        else pathlib.Path(__file__).parent.parent / "tflite_model.cc"
    )
    if not cc_path.exists():
        print(f"ERROR: tflite_model.cc not found: {cc_path}", file=sys.stderr)
        sys.exit(1)

    text = cc_path.read_text(encoding="utf-8")

    # Apply patches
    if window is not None:
        text = patch_define(text, "TCN_WINDOW_SAMPLES", str(int(window)))

    if threshold is not None:
        text = patch_define(text, "TCN_IMPACT_THRESHOLD", f"{threshold:.5f}f")

    if arena_kb is not None:
        text = patch_define(text, "TCN_TENSOR_ARENA_KB", str(int(arena_kb)))

    text = patch_float_array(text, "k_mean", mean)
    text = patch_float_array(text, "k_std",  std)

    # Output
    if args.dry_run:
        print(text)
    else:
        cc_path.write_text(text, encoding="utf-8")
        print(f"OK: patched {cc_path}")
        print(f"    mean      = {[round(v,5) for v in mean]}")
        print(f"    std       = {[round(v,5) for v in std]}")
        if threshold is not None:
            print(f"    threshold = {threshold}")
        if window is not None:
            print(f"    window    = {window}")
        if arena_kb is not None:
            print(f"    arena_kb  = {arena_kb}")


if __name__ == "__main__":
    main()
