"""Regenerate manifests/files.csv and manifests/summary.csv from the dataset folder.

Run this script whenever the dataset changes:
  - New door types added under raw/, processed/, or derived/
  - New recording sessions added
  - Files moved or relabeled (e.g. between with_impact / without_impact)

Usage (from any directory):
    python implementation/DataSet/update_manifests.py

Or from inside the DataSet folder:
    python update_manifests.py
"""

from __future__ import annotations

import csv
from pathlib import Path


# ---------------------------------------------------------------------------
# Paths
# ---------------------------------------------------------------------------

DATASET_ROOT = Path(__file__).parent.parent
MANIFESTS_DIR = Path(__file__).parent

RAW_ROOT = DATASET_ROOT / "raw"
PROCESSED_ROOT = DATASET_ROOT / "processed"
DERIVED_CLOSING_IMPACT_ROOT = DATASET_ROOT / "derived" / "closing_impact"


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

def _iter_flat_layer(root: Path, layer_name: str) -> list[dict]:
    """Yield file records for raw/ and processed/ layers.

    Structure expected:
        {root}/{door_type}/*.csv
    """
    records: list[dict] = []
    if not root.exists():
        return records
    for door_dir in sorted(root.iterdir()):
        if not door_dir.is_dir():
            continue
        door_type = door_dir.name
        for csv_file in sorted(door_dir.glob("*.csv")):
            rel = csv_file.relative_to(DATASET_ROOT)
            records.append({
                "subset": layer_name,
                "door_type": door_type,
                "relative_path": str(rel),
                "filename": csv_file.name,
                "extension": csv_file.suffix,
            })
    return records


def _iter_derived_closing_impact(root: Path) -> list[dict]:
    """Yield file records for derived/closing_impact/ layer.

    Structure expected:
        {root}/{door_type}/{split}/*.csv
    where split is 'with_impact' or 'without_impact'.
    """
    records: list[dict] = []
    if not root.exists():
        return records
    for door_dir in sorted(root.iterdir()):
        if not door_dir.is_dir():
            continue
        door_type = door_dir.name
        for split_dir in sorted(door_dir.iterdir()):
            if not split_dir.is_dir():
                continue
            subset = f"derived_closing_impact_{split_dir.name}"
            for csv_file in sorted(split_dir.glob("*.csv")):
                rel = csv_file.relative_to(DATASET_ROOT)
                records.append({
                    "subset": subset,
                    "door_type": door_type,
                    "relative_path": str(rel),
                    "filename": csv_file.name,
                    "extension": csv_file.suffix,
                })
    return records


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def build_records() -> list[dict]:
    records: list[dict] = []
    records.extend(_iter_flat_layer(RAW_ROOT, "raw"))
    records.extend(_iter_flat_layer(PROCESSED_ROOT, "processed"))
    records.extend(_iter_derived_closing_impact(DERIVED_CLOSING_IMPACT_ROOT))
    return records


def write_files_csv(records: list[dict]) -> None:
    out = MANIFESTS_DIR / "files.csv"
    fields = ["subset", "door_type", "relative_path", "filename", "extension"]
    with out.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=fields, quoting=csv.QUOTE_ALL)
        writer.writeheader()
        writer.writerows(records)
    print(f"Written: {out}  ({len(records)} files)")


def write_summary_csv(records: list[dict]) -> None:
    # Count files per (subset, door_type)
    counts: dict[tuple[str, str], int] = {}
    for r in records:
        key = (r["subset"], r["door_type"])
        counts[key] = counts.get(key, 0) + 1

    out = MANIFESTS_DIR / "summary.csv"
    fields = ["subset", "door_type", "files"]
    rows = [
        {"subset": subset, "door_type": door_type, "files": str(count)}
        for (subset, door_type), count in sorted(counts.items())
    ]
    with out.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=fields, quoting=csv.QUOTE_ALL)
        writer.writeheader()
        writer.writerows(rows)
    print(f"Written: {out}  ({len(rows)} rows)")


def main() -> None:
    MANIFESTS_DIR.mkdir(parents=True, exist_ok=True)
    records = build_records()
    write_files_csv(records)
    write_summary_csv(records)


if __name__ == "__main__":
    main()
