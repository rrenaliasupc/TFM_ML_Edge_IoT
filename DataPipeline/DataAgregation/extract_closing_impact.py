"""Extract rows with impact labels IMPACT or CLOSING from aggregated CSV files.

The script keeps the original CSV metadata block and writes a filtered version
of each file to a destination folder preserving the input directory structure.

When --split-by-impact is used, the output folder is treated as a base
directory and files are routed to {output_folder}/with_impact/ or
{output_folder}/without_impact/ depending on whether the filtered data
contains at least one IMPACT row.
"""

from __future__ import annotations

import argparse
from pathlib import Path
from typing import Iterable

import pandas as pd

from aggregate_door_data import preview_aggregation, read_recorded_csv, write_aggregated_csv


def _output_path(input_file: Path, input_root: Path, output_root: Path) -> Path:
    relative = input_file.relative_to(input_root)
    return output_root / relative


def _output_path_split(
    input_file: Path,
    input_root: Path,
    output_root: Path,
    has_impact: bool,
) -> Path:
    """Route file to with_impact/ or without_impact/ subfolder based on IMPACT presence."""
    relative = input_file.relative_to(input_root)
    subfolder = "with_impact" if has_impact else "without_impact"
    return output_root / subfolder / relative


MAX_IMPACT_SAMPLES = 90  # cap IMPACT zone to this many samples after first contact.
# Rationale: the model window is 100 samples (1 s). Limiting IMPACT to 90 samples
# ensures the latest positive window still has 10 CLOSING samples (100 ms of
# approach context), avoiding training on fully-static door-pressed-against-frame
# signal which carries no useful information for early-warning detection.


def _filter_impact_rows(data: pd.DataFrame, max_impact_samples: int = MAX_IMPACT_SAMPLES) -> pd.DataFrame:
    if "impact" not in data.columns:
        raise ValueError("The input CSV does not contain an 'impact' column.")

    impact_mask = data["impact"].eq("IMPACT")
    closing_mask = data["impact"].eq("CLOSING")

    if impact_mask.any():
        first_impact_index = impact_mask.idxmax()
        closing_mask &= data.index < first_impact_index

        # Cap the IMPACT zone: keep only the first max_impact_samples IMPACT rows.
        impact_indices = data.index[impact_mask]
        if len(impact_indices) > max_impact_samples:
            keep_impact_indices = impact_indices[:max_impact_samples]
            impact_mask = data.index.isin(keep_impact_indices)

    filtered = data[impact_mask | closing_mask].copy()
    return filtered.sort_index().reset_index(drop=True)


def process_single_file(
    input_file: Path,
    output_root: Path,
    input_root: Path,
    *,
    overwrite: bool = False,
    preview_rows: int = 0,
    split_by_impact: bool = False,
) -> Path:
    csv_df, _, metadata_lines = read_recorded_csv(input_file)
    filtered = _filter_impact_rows(csv_df)

    if preview_rows > 0:
        print(f"\nPreview for {input_file.name}")
        preview_aggregation(filtered, preview_rows)

    has_impact = filtered["impact"].eq("IMPACT").any() if "impact" in filtered.columns else False
    if split_by_impact:
        output_file = _output_path_split(
            input_file, input_root=input_root, output_root=output_root, has_impact=has_impact
        )
    else:
        output_file = _output_path(input_file, input_root=input_root, output_root=output_root)

    if output_file.exists() and not overwrite:
        raise FileExistsError(f"Output file already exists: {output_file}")

    write_aggregated_csv(metadata_lines, filtered, output_file)
    return output_file


def process_folder(
    input_root: Path,
    output_root: Path,
    *,
    overwrite: bool = False,
    preview_rows: int = 0,
    split_by_impact: bool = False,
) -> list[Path]:
    output_files: list[Path] = []
    for csv_file in sorted(input_root.rglob("*.csv")):
        if output_root in csv_file.parents:
            continue
        output_file = process_single_file(
            csv_file,
            output_root,
            input_root,
            overwrite=overwrite,
            preview_rows=preview_rows,
            split_by_impact=split_by_impact,
        )
        output_files.append(output_file)
        print(f"Written: {output_file}")

    return output_files


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Extract rows with IMPACT or CLOSING impact labels from aggregated CSV files."
    )
    parser.add_argument("--input-folder", type=Path, required=True, help="Folder that contains the input CSV files.")
    parser.add_argument(
        "--output-folder",
        type=Path,
        required=True,
        help=(
            "Folder where filtered CSV files will be written. "
            "When --split-by-impact is set, files are routed to "
            "{output-folder}/with_impact/ or {output-folder}/without_impact/ automatically."
        ),
    )
    parser.add_argument("--preview-rows", type=int, default=0, help="Print a preview of the filtered output before writing it.")
    parser.add_argument("--overwrite", action="store_true", help="Overwrite output files if they already exist.")
    parser.add_argument(
        "--split-by-impact",
        action="store_true",
        help=(
            "Automatically route each output file to a with_impact/ or without_impact/ "
            "subfolder inside --output-folder based on whether the file contains IMPACT rows."
        ),
    )
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)

    process_folder(
        input_root=args.input_folder,
        output_root=args.output_folder,
        overwrite=args.overwrite,
        preview_rows=args.preview_rows,
        split_by_impact=args.split_by_impact,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())