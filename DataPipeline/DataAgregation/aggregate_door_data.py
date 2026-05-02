"""Aggregate recorded CSV files with VersusLog door state data.

The script keeps the original CSV metadata block, adds derived columns to each
data row, and writes the result to a destination folder preserving the input
directory structure.
"""

from __future__ import annotations

import argparse
from datetime import UTC, datetime
import re
from pathlib import Path
from typing import Iterable, Literal

import pandas as pd


STATE_PATTERNS: tuple[tuple[str, re.Pattern[str]], ...] = (
    ("OPENING", re.compile(r"E01_OPENING_ID", re.IGNORECASE)),
    ("OPENED", re.compile(r"E02_OPENED_ID", re.IGNORECASE)),
    ("CLOSING", re.compile(r"E03_CLOSING_ID", re.IGNORECASE)),
    ("CLOSED", re.compile(r"E04_CLOSED_ID", re.IGNORECASE)),
    ("STOPPED", re.compile(r"STOP", re.IGNORECASE)),
)

TIMESTAMP_PATTERN = re.compile(
    r"^(?P<timestamp>\d{2}/\d{2}/\d{4}\s+\d{2}:\d{2}:\d{2}\.\d{3})"
)

# Pressure threshold (kg) used to derive the IMPACT label directly from the
# load-cell signal. Set to 0.3 kg to capture the first rubber contact — well
# below the 750 N (~76 kg) safety limit in the normative — enabling early
# detection from IMU patterns before significant force builds up.
# The ESP32 hardware threshold is 1.0 kg (hx711_pressure.c), but offline
# labelling can use a lower value to capture the full contact onset.
PRESSURE_THRESHOLD_KG = 0.3


def _last_non_null(series: pd.Series):
    for value in reversed(series.tolist()):
        if pd.notna(value):
            return value
    return pd.NA


def _parse_float_token(token: str):
    cleaned = token.strip().replace(",", ".")
    if not cleaned:
        return pd.NA
    if not re.fullmatch(r"[+-]?\d+(?:\.\d+)?", cleaned):
        return pd.NA
    try:
        return float(cleaned)
    except ValueError:
        return pd.NA


def _extract_percent(first_field: str, other_fields: list[str]):
    timestamp_match = TIMESTAMP_PATTERN.match(first_field)
    if timestamp_match:
        tail = first_field[timestamp_match.end() :]
        tail_match = re.search(r"([+-]?\d+(?:[.,]\d+)?)\s*$", tail)
        if tail_match:
            candidate = _parse_float_token(tail_match.group(1))
            if pd.notna(candidate):
                return candidate

    for token in other_fields[:3]:
        candidate = _parse_float_token(token)
        if pd.notna(candidate):
            return candidate
    return pd.NA


def _extract_state(line: str):
    for state_name, pattern in STATE_PATTERNS:
        if pattern.search(line):
            return state_name
    return pd.NA


def _read_metadata_block(file_path: Path) -> tuple[list[str], dict[str, str], pd.DataFrame]:
    metadata_lines: list[str] = []
    metadata: dict[str, str] = {}

    with file_path.open("r", encoding="utf-8", errors="replace", newline="") as handle:
        while True:
            position = handle.tell()
            line = handle.readline()
            if not line:
                break
            if line.startswith("#") or not line.strip():
                metadata_lines.append(line)
                stripped = line.lstrip("#").strip()
                if ":" in stripped:
                    key, value = stripped.split(":", 1)
                    metadata[key.strip()] = value.strip()
                continue
            handle.seek(position)
            break

        data = pd.read_csv(handle)

    return metadata_lines, metadata, data


def _build_absolute_timestamps(data: pd.DataFrame, metadata: dict[str, str]) -> pd.Series:
    if "timestamp_ms" in data.columns:
        timestamps: pd.Series = pd.Series(pd.to_numeric(data["timestamp_ms"], errors="coerce"))
        if timestamps.notna().any() and "UTC_START_EPOCH" in metadata:
            start_epoch_ms = int(float(metadata["UTC_START_EPOCH"])) * 1000
            # If a TIMER_REF_US is provided, timestamps are milliseconds since
            # MCU boot and must be normalized using the microsecond timer
            # reference recorded together with UTC_START_EPOCH. Formula:
            #   UTC_START_EPOCH*1000 + (timestamp_ms - TIMER_REF_US/1000)
            if "TIMER_REF_US" in metadata:
                timer_ref_us = float(metadata["TIMER_REF_US"])
                return start_epoch_ms + (timestamps - (timer_ref_us / 1000.0))
            # Fallback heuristic: if values are small (not full epoch ms), treat
            # them as offsets in ms from start_epoch_ms.
            if timestamps.max(skipna=True) < 1e11:
                return start_epoch_ms + timestamps
        return timestamps

    if "timestamp_us" in data.columns and "UTC_START_EPOCH" in metadata and "TIMER_REF_US" in metadata:
        timestamps_us: pd.Series = pd.Series(pd.to_numeric(data["timestamp_us"], errors="coerce"))
        start_epoch_ms = int(float(metadata["UTC_START_EPOCH"])) * 1000
        timer_ref_us = float(metadata["TIMER_REF_US"])
        return start_epoch_ms + ((timestamps_us - timer_ref_us) / 1000.0)

    raise ValueError("The CSV file does not contain a supported timestamp column.")


def _timestamp_ms_to_utc_text(timestamp_ms: pd.Series) -> pd.Series:
    numeric_timestamp = pd.Series(pd.to_numeric(timestamp_ms, errors="coerce"))
    return numeric_timestamp.apply(
        lambda value: datetime.fromtimestamp(value / 1000.0, tz=UTC).strftime("%Y-%m-%d %H:%M:%S.%f")[:-3]
        if pd.notna(value)
        else pd.NA
    )


def read_recorded_csv(file_path: Path) -> tuple[pd.DataFrame, dict[str, str], list[str]]:
    metadata_lines, metadata, data = _read_metadata_block(file_path)
    data = data.copy()
    data["__absolute_timestamp_ms"] = _build_absolute_timestamps(data, metadata)
    return data, metadata, metadata_lines


def _parse_timestamp_to_ms(timestamp_text: str) -> int:
    parsed = pd.to_datetime(timestamp_text, format="%d/%m/%Y %H:%M:%S.%f", errors="raise")
    if parsed.tzinfo is None:
        parsed = parsed.tz_localize("Europe/Madrid")
    utc_parsed = parsed.tz_convert("UTC")
    return int(utc_parsed.value // 1_000_000)


def read_versus_log(file_path: Path) -> pd.DataFrame:
    rows: list[dict[str, object]] = []

    with file_path.open("r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if "MEPrinc:" not in line and "MEPRINC" not in line:
                continue

            match = TIMESTAMP_PATTERN.match(line)
            if not match:
                continue

            fields = line.rstrip("\n").split("\t")
            percent = _extract_percent(fields[0], fields[1:]) if fields else pd.NA
            state = _extract_state(line)

            if pd.isna(percent) and pd.isna(state):
                continue

            rows.append(
                {
                    "timestamp_ms": _parse_timestamp_to_ms(match.group("timestamp")),
                    "door_percent_open": percent,
                    "door_state": state,
                }
            )

    if not rows:
        return pd.DataFrame(columns=["timestamp_ms", "door_percent_open", "door_state"])

    log_df = pd.DataFrame(rows)
    log_df = (
        log_df.sort_values("timestamp_ms")
        .groupby("timestamp_ms", as_index=False)
        .agg(
            door_percent_open=("door_percent_open", _last_non_null),
            door_state=("door_state", _last_non_null),
        )
    )

    return log_df


def build_debug_frames(csv_df: pd.DataFrame, log_df: pd.DataFrame) -> tuple[pd.DataFrame, pd.DataFrame]:
    csv_debug = csv_df.copy()
    if "__absolute_timestamp_ms" in csv_debug.columns:
        csv_debug = csv_debug.copy()
        if "timestamp_ms" in csv_debug.columns:
            csv_debug = csv_debug.drop(columns=["timestamp_ms"])
        csv_debug.insert(
            0,
            "timestamp_utc",
            _timestamp_ms_to_utc_text(csv_debug["__absolute_timestamp_ms"]),
        )
        csv_debug = csv_debug.drop(columns=["__absolute_timestamp_ms"])

    log_debug = log_df.copy()
    if not log_debug.empty:
        log_debug = log_debug.copy()
        log_debug.insert(1, "timestamp_utc", _timestamp_ms_to_utc_text(log_debug["timestamp_ms"]))
        log_debug = log_debug[["timestamp_ms", "timestamp_utc", "door_state", "door_percent_open"]]

    return csv_debug, log_debug


def build_alignment_debug_frame(csv_df: pd.DataFrame, aligned_df: pd.DataFrame) -> pd.DataFrame:
    debug_frame = aligned_df.copy()
    if "__absolute_timestamp_ms" in csv_df.columns:
        debug_frame.insert(
            0,
            "timestamp_utc",
            _timestamp_ms_to_utc_text(csv_df["__absolute_timestamp_ms"]),
        )

    if "__matched_door_state_timestamp_ms" in debug_frame.columns:
        door_state_insert_at = list(debug_frame.columns).index("door_state") + 1
        debug_frame.insert(
            door_state_insert_at,
            "matched_door_state_timestamp_utc",
            _timestamp_ms_to_utc_text(debug_frame["__matched_door_state_timestamp_ms"]),
        )

    if "__matched_door_percent_open_timestamp_ms" in debug_frame.columns:
        percent_insert_at = list(debug_frame.columns).index("door_percent_open") + 1
        debug_frame.insert(
            percent_insert_at,
            "matched_door_percent_open_timestamp_utc",
            _timestamp_ms_to_utc_text(debug_frame["__matched_door_percent_open_timestamp_ms"]),
        )

    return debug_frame


def _derive_door_state_extra(aligned_df: pd.DataFrame) -> pd.Series:
    if aligned_df.empty or "door_state" not in aligned_df.columns:
        return pd.Series(dtype="object", index=aligned_df.index)

    working = aligned_df.reset_index(drop=False).rename(columns={"index": "__original_index"})
    timestamp_source = working["timestamp_ms"] if "timestamp_ms" in working.columns else pd.Series(dtype="float64")
    working["__timestamp_ms"] = pd.Series(pd.to_numeric(timestamp_source, errors="coerce"))
    if "impact_detected" in working.columns:
        impact_source = working["impact_detected"]
    else:
        impact_source = pd.Series(0, index=working.index)
    impact_numeric = pd.Series(pd.to_numeric(impact_source, errors="coerce"), index=working.index).fillna(0)
    working["__impact_detected"] = impact_numeric.astype(int)
    working = (
        working[["__original_index", "__timestamp_ms", "door_state", "__impact_detected"]]
        .sort_values(by=["__timestamp_ms", "__original_index"], kind="mergesort")
        .reset_index(drop=True)
    )

    default_labels = {
        "OPENED": "STOPPED",
        "STOPPED": "STOPPED",
        "CLOSED": "STOPPED",
        "OPENING": "MOVING",
        "CLOSING": "MOVING",
    }

    def transition_label(previous_state: str, current_state: str) -> str | None:
        if previous_state in {"STOPPED", "OPENED"} and current_state == "CLOSING":
            return "START_CLOSING"
        if previous_state == "CLOSING" and current_state in {"STOPPED", "CLOSED"}:
            return "STOP_CLOSING"
        if previous_state in {"STOPPED", "CLOSED"} and current_state == "OPENING":
            return "START_OPENING"
        if previous_state == "OPENING" and current_state in {"STOPPED", "OPENED"}:
            return "STOP_OPENING"
        return None

    impact_runs: list[tuple[float, float]] = []
    run_start_timestamp: float | None = None
    for timestamp_value, impact_value in working[["__timestamp_ms", "__impact_detected"]].itertuples(index=False, name=None):
        if pd.isna(timestamp_value):
            continue
        if bool(impact_value):
            if run_start_timestamp is None:
                run_start_timestamp = float(timestamp_value)
        elif run_start_timestamp is not None:
            impact_runs.append((run_start_timestamp, float(timestamp_value)))
            run_start_timestamp = None
    if run_start_timestamp is not None and not working.empty:
        last_timestamp = working["__timestamp_ms"].iloc[-1]
        if pd.notna(last_timestamp):
            impact_runs.append((run_start_timestamp, float(last_timestamp)))

    transition_events: list[tuple[float, str]] = []
    previous_state: str | None = None
    for timestamp_value, door_state in working[["__timestamp_ms", "door_state"]].itertuples(index=False, name=None):
        current_state = door_state if pd.notna(door_state) else "UNKNOWN"
        if previous_state is not None and current_state != previous_state and pd.notna(timestamp_value):
            label = transition_label(previous_state, current_state)
            if label is not None:
                transition_events.append((float(timestamp_value), label))
        previous_state = current_state

    labels: list[object] = []
    for original_index, current_timestamp, door_state, impact_value in working.itertuples(index=False, name=None):
        current_state = door_state if pd.notna(door_state) else "UNKNOWN"

        if pd.isna(current_timestamp):
            labels.append(pd.NA)
            continue

        extra_state: object = default_labels.get(current_state, current_state)

        timestamp_ms = float(current_timestamp)

        impact_label: str | None = None
        for impact_start_ms, impact_end_ms in impact_runs:
            if impact_start_ms - 1000 <= timestamp_ms < impact_start_ms:
                impact_label = "PREIMPACT"
                break
            if impact_start_ms <= timestamp_ms <= impact_start_ms + 1000:
                impact_label = "IMPACT"
                break
            if impact_start_ms + 1000 < timestamp_ms <= impact_end_ms:
                impact_label = "POSTIMPACT"
                break

        transition_label_value: str | None = None
        for transition_timestamp_ms, label in transition_events:
            if abs(timestamp_ms - transition_timestamp_ms) <= 500:
                transition_label_value = label
                break

        if current_state == "CLOSING" and impact_label is not None:
            extra_state = impact_label
        elif transition_label_value is not None:
            extra_state = transition_label_value

        labels.append(extra_state)

    result = pd.Series(labels, index=working["__original_index"], dtype="object")
    return result.reindex(aligned_df.index)


def _derive_impact_label(aligned_df: pd.DataFrame) -> pd.Series:
    """Derive IMPACT / CLOSING labels from pressure_kg.

    A sample is labelled IMPACT if:
      - (door_state == 'CLOSING' OR door_state == 'STOPPED'), AND
      - pressure_kg > PRESSURE_THRESHOLD_KG.

    STOPPED rows are included because the door motor stops on contact
    (VersusLog fires STOPPED) while physical pressure is still above the
    threshold.  Only STOPPED rows that immediately follow an IMPACT row are
    extended, preventing false positives from unrelated stationary states.

    Using pressure_kg directly (instead of impact_detected + ±750 ms window)
    avoids dependence on the hardware debounce logic and gives a label whose
    duration reflects actual physical contact.
    """
    if aligned_df.empty or "pressure_kg" not in aligned_df.columns:
        return pd.Series(dtype="object", index=aligned_df.index)

    working = aligned_df.reset_index(drop=False).rename(columns={"index": "__original_index"})

    pressure_numeric = pd.Series(
        pd.to_numeric(working["pressure_kg"], errors="coerce"),
        index=working.index,
    ).fillna(0.0)

    labels = working["door_state"].fillna("OTHER").astype(str)
    labels = labels.where(labels == "CLOSING", "OTHER")

    impact_mask = (labels == "CLOSING") & (pressure_numeric > PRESSURE_THRESHOLD_KG)
    labels.loc[impact_mask] = "IMPACT"

    # Extend IMPACT into consecutive STOPPED rows with pressure > threshold
    # that immediately follow an existing IMPACT row.  This handles sessions
    # where the motor stops on first contact (STOPPED fires early) but the
    # door is still physically pressing against the frame.
    stopped_with_pressure = (
        working["door_state"].fillna("OTHER").astype(str).eq("STOPPED")
        & (pressure_numeric > PRESSURE_THRESHOLD_KG)
    )
    while True:
        prev_is_impact = labels.shift(1, fill_value="OTHER") == "IMPACT"
        to_extend = stopped_with_pressure & prev_is_impact & (labels != "IMPACT")
        if not to_extend.any():
            break
        labels.loc[to_extend] = "IMPACT"

    result = pd.Series(labels.to_list(), index=working["__original_index"], dtype="object")
    return result.reindex(aligned_df.index)


def _prepare_lookup(log_df: pd.DataFrame, time_offset_ms: int, keep_state: bool) -> pd.DataFrame:
    lookup = log_df.copy()
    lookup["timestamp_ms"] = pd.to_numeric(lookup["timestamp_ms"], errors="coerce")
    lookup = lookup.dropna(subset=["timestamp_ms"])
    lookup["timestamp_ms"] = lookup["timestamp_ms"].astype("int64") + int(time_offset_ms)
    if keep_state:
        lookup = lookup.dropna(subset=["door_state"])[["timestamp_ms", "door_state"]].sort_values(
            by="timestamp_ms"
        )
    else:
        lookup = lookup.dropna(subset=["door_percent_open"])[["timestamp_ms", "door_percent_open"]].sort_values(
            by="timestamp_ms"
        )
    return lookup.reset_index(drop=True)


def _asof_merge(
    base: pd.DataFrame,
    lookup: pd.DataFrame,
    value_column: str,
    direction: Literal["backward", "forward", "nearest"],
    tolerance_ms: int | None,
) -> pd.DataFrame:
    merged = pd.merge_asof(
        base,
        lookup,
        left_on="__absolute_timestamp_ms",
        right_on="timestamp_ms",
        direction=direction,
        tolerance=tolerance_ms,
    )
    renamed = merged.rename(columns={"timestamp_ms": f"__matched_{value_column}_timestamp_ms"})
    return renamed


def _interpolate_percent(
    base: pd.DataFrame,
    percent_lookup: pd.DataFrame,
    tolerance_ms: int | None,
) -> pd.Series:
    backward_lookup = percent_lookup.rename(columns={"timestamp_ms": "__log_timestamp_ms"})
    forward_lookup = backward_lookup.copy()

    prev_match = pd.merge_asof(
        base,
        backward_lookup,
        left_on="__absolute_timestamp_ms",
        right_on="__log_timestamp_ms",
        direction="backward",
        tolerance=tolerance_ms,
    )
    next_match = pd.merge_asof(
        base,
        forward_lookup,
        left_on="__absolute_timestamp_ms",
        right_on="__log_timestamp_ms",
        direction="forward",
        tolerance=tolerance_ms,
    )

    prev_ts: pd.Series = pd.Series(pd.to_numeric(prev_match["__log_timestamp_ms"], errors="coerce"))
    next_ts: pd.Series = pd.Series(pd.to_numeric(next_match["__log_timestamp_ms"], errors="coerce"))
    prev_val: pd.Series = pd.Series(pd.to_numeric(prev_match["door_percent_open"], errors="coerce"))
    next_val: pd.Series = pd.Series(pd.to_numeric(next_match["door_percent_open"], errors="coerce"))
    target: pd.Series = pd.Series(pd.to_numeric(base["__absolute_timestamp_ms"], errors="coerce"))

    interpolated = pd.Series([float("nan")] * len(base), index=base.index, dtype="float64")

    exact_match = prev_ts.notna() & next_ts.notna() & (prev_ts == next_ts) & prev_val.notna()
    interpolated.loc[exact_match] = prev_val.loc[exact_match]

    valid = prev_ts.notna() & next_ts.notna() & prev_val.notna() & next_val.notna() & (next_ts > prev_ts)
    if tolerance_ms is not None:
        valid &= (next_ts - prev_ts) <= tolerance_ms

    variable_gap = valid & ~exact_match
    if variable_gap.any():
        numerator = target.loc[variable_gap] - prev_ts.loc[variable_gap]
        denominator = next_ts.loc[variable_gap] - prev_ts.loc[variable_gap]
        interpolated.loc[variable_gap] = prev_val.loc[variable_gap] + (
            (next_val.loc[variable_gap] - prev_val.loc[variable_gap]) * (numerator / denominator)
        )

    return interpolated


def align_data(
    csv_df: pd.DataFrame,
    log_df: pd.DataFrame,
    *,
    time_offset_ms: int = 0,
    interpolate_percent: bool = False,
    state_tolerance_ms: int | None = None,
    percent_tolerance_ms: int | None = None,
) -> pd.DataFrame:
    base = csv_df.copy()
    if "timestamp_ms" in base.columns:
        base = base.rename(columns={"timestamp_ms": "__source_timestamp_ms"})
    base = base.reset_index(drop=False).rename(columns={"index": "__row_order"})
    base["__absolute_timestamp_ms"] = pd.to_numeric(base["__absolute_timestamp_ms"], errors="coerce")
    base = base.dropna(subset=["__absolute_timestamp_ms"])
    base["__absolute_timestamp_ms"] = base["__absolute_timestamp_ms"].astype("int64")
    base = base.sort_values("__absolute_timestamp_ms").reset_index(drop=True)

    state_lookup = _prepare_lookup(log_df, time_offset_ms=time_offset_ms, keep_state=True)
    percent_lookup = _prepare_lookup(log_df, time_offset_ms=time_offset_ms, keep_state=False)

    state_merged = _asof_merge(base, state_lookup, "door_state", "backward", state_tolerance_ms)
    if interpolate_percent:
        percent_values = _interpolate_percent(base, percent_lookup, percent_tolerance_ms)
        percent_matched = pd.Series([float("nan")] * len(base), index=base.index, dtype="float64")
    else:
        percent_merged = _asof_merge(base, percent_lookup, "door_percent_open", "backward", percent_tolerance_ms)
        percent_values = pd.to_numeric(percent_merged["door_percent_open"], errors="coerce")
        percent_matched = pd.to_numeric(percent_merged["__matched_door_percent_open_timestamp_ms"], errors="coerce")

    result = state_merged.copy()
    result["door_state"] = result["door_state"].fillna("UNKNOWN")
    result["door_percent_open"] = percent_values
    result["__matched_door_percent_open_timestamp_ms"] = percent_matched

    if "__source_timestamp_ms" in result.columns:
        result = result.rename(columns={"__source_timestamp_ms": "timestamp_ms"})

    result["door_state_extra"] = _derive_door_state_extra(result)
    result["impact"] = _derive_impact_label(result)

    result = result.sort_values("__row_order").drop(
        columns=[
            "__row_order",
            "__absolute_timestamp_ms",
        ]
    )
    return result.reset_index(drop=True)


def preview_aggregation(aggregated_df: pd.DataFrame, n_rows: int = 10) -> None:
    preview_columns = [
        column
        for column in ["door_state", "door_state_extra", "impact", "door_percent_open"]
        if column in aggregated_df.columns
    ]
    if preview_columns:
        print(aggregated_df.head(n_rows)[preview_columns].to_string(index=False))
    else:
        print(aggregated_df.head(n_rows).to_string(index=False))

    if "door_state" in aggregated_df.columns:
        print("\nDoor state distribution:")
        print(aggregated_df["door_state"].value_counts(dropna=False).to_string())

    if "door_percent_open" in aggregated_df.columns:
        valid_percent = aggregated_df["door_percent_open"].notna().sum()
        print(f"\nRows with door_percent_open: {valid_percent}/{len(aggregated_df)}")


def _output_path(input_file: Path, input_root: Path, output_root: Path) -> Path:
    relative = input_file.relative_to(input_root)
    return output_root / relative.with_name(f"{input_file.stem}_with_door{input_file.suffix}")


def _debug_paths(input_file: Path, debug_root: Path) -> tuple[Path, Path]:
    csv_debug = debug_root / f"{input_file.stem}_csv_debug.csv"
    log_debug = debug_root / f"{input_file.stem}_versuslog_debug.csv"
    return csv_debug, log_debug


def _alignment_debug_path(input_file: Path, debug_root: Path) -> Path:
    return debug_root / f"{input_file.stem}_alignment_debug.csv"


def write_debug_csv(file_path: Path, data: pd.DataFrame) -> None:
    file_path.parent.mkdir(parents=True, exist_ok=True)
    data.to_csv(file_path, index=False)


def write_aggregated_csv(metadata_lines: Iterable[str], data: pd.DataFrame, output_file: Path) -> None:
    output_file.parent.mkdir(parents=True, exist_ok=True)
    with output_file.open("w", encoding="utf-8", newline="") as handle:
        for line in metadata_lines:
            handle.write(line if line.endswith("\n") else f"{line}\n")
        data.to_csv(handle, index=False)


def process_single_file(
    input_file: Path,
    log_df: pd.DataFrame,
    output_root: Path,
    input_root: Path,
    *,
    time_offset_ms: int = 0,
    interpolate_percent: bool = False,
    state_tolerance_ms: int | None = None,
    percent_tolerance_ms: int | None = None,
    overwrite: bool = False,
    preview_rows: int = 0,
    debug_root: Path | None = None,
) -> Path:
    csv_df, _, metadata_lines = read_recorded_csv(input_file)
    aggregated = align_data(
        csv_df,
        log_df,
        time_offset_ms=time_offset_ms,
        interpolate_percent=interpolate_percent,
        state_tolerance_ms=state_tolerance_ms,
        percent_tolerance_ms=percent_tolerance_ms,
    )

    if preview_rows > 0:
        print(f"\nPreview for {input_file.name}")
        preview_aggregation(aggregated, preview_rows)

    if debug_root is not None:
        csv_debug_df, log_debug_df = build_debug_frames(csv_df, log_df)
        csv_debug_path, log_debug_path = _debug_paths(input_file, debug_root)
        alignment_debug_path = _alignment_debug_path(input_file, debug_root)
        alignment_debug_df = build_alignment_debug_frame(csv_df, aggregated)
        write_debug_csv(csv_debug_path, csv_debug_df)
        write_debug_csv(log_debug_path, log_debug_df)
        write_debug_csv(alignment_debug_path, alignment_debug_df)
        print(f"Debug CSV written: {csv_debug_path}")
        print(f"Debug log written: {log_debug_path}")
        print(f"Alignment debug written: {alignment_debug_path}")

    final_output = aggregated.drop(
        columns=[
            "__row_order",
            "__matched_door_state_timestamp_ms",
            "__matched_door_percent_open_timestamp_ms",
        ],
        errors="ignore",
    )
    output_file = _output_path(input_file, input_root=input_root, output_root=output_root)
    if output_file.exists() and not overwrite:
        raise FileExistsError(f"Output file already exists: {output_file}")

    write_aggregated_csv(metadata_lines, final_output, output_file)
    return output_file


def process_folder(
    input_root: Path,
    versus_log_path: Path,
    output_root: Path,
    *,
    time_offset_ms: int = 0,
    interpolate_percent: bool = False,
    state_tolerance_ms: int | None = None,
    percent_tolerance_ms: int | None = None,
    overwrite: bool = False,
    preview_rows: int = 0,
    debug_root: Path | None = None,
) -> list[Path]:
    log_df = read_versus_log(versus_log_path)
    if log_df.empty:
        raise ValueError(f"No usable entries were found in {versus_log_path}")

    output_files: list[Path] = []
    for csv_file in sorted(input_root.rglob("*.csv")):
        if output_root in csv_file.parents:
            continue
        output_file = process_single_file(
            csv_file,
            log_df,
            output_root,
            input_root,
            time_offset_ms=time_offset_ms,
            interpolate_percent=interpolate_percent,
            state_tolerance_ms=state_tolerance_ms,
            percent_tolerance_ms=percent_tolerance_ms,
            overwrite=overwrite,
            preview_rows=preview_rows,
            debug_root=debug_root,
        )
        output_files.append(output_file)
        print(f"Written: {output_file}")

    return output_files


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Aggregate recorded CSV files with VersusLog state data.")
    parser.add_argument("--input-folder", type=Path, required=True, help="Folder that contains the input CSV files.")
    parser.add_argument("--versus-log", type=Path, required=True, help="Path to the VersusLog text file.")
    parser.add_argument("--output-folder", type=Path, required=True, help="Folder where aggregated CSV files will be written.")
    parser.add_argument("--time-offset-ms", type=int, default=0, help="Offset applied to VersusLog timestamps before matching.")
    parser.add_argument("--interpolate-percent", action="store_true", help="Enable linear interpolation for door_percent_open.")
    parser.add_argument("--state-tolerance-ms", type=int, default=None, help="Optional asof tolerance for door_state matching.")
    parser.add_argument("--percent-tolerance-ms", type=int, default=None, help="Optional asof tolerance for door_percent_open matching.")
    parser.add_argument("--preview-rows", type=int, default=0, help="Print a preview of the aggregated output before writing it.")
    parser.add_argument("--debug-folder", type=Path, default=None, help="Optional folder for temporary debug CSV exports.")
    parser.add_argument("--overwrite", action="store_true", help="Overwrite output files if they already exist.")
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)

    process_folder(
        input_root=args.input_folder,
        versus_log_path=args.versus_log,
        output_root=args.output_folder,
        time_offset_ms=args.time_offset_ms,
        interpolate_percent=args.interpolate_percent,
        state_tolerance_ms=args.state_tolerance_ms,
        percent_tolerance_ms=args.percent_tolerance_ms,
        overwrite=args.overwrite,
        preview_rows=args.preview_rows,
        debug_root=args.debug_folder,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())