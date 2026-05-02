# Data Aggregation

This folder contains the scripts used to build the garage door dataset from the
original sensor recordings.

The workflow now has two steps:

1. `aggregate_door_data.py` joins the raw sensor CSV files with the VersusLog
   file and produces the processed dataset.
2. `extract_closing_impact.py` filters the processed dataset to keep only the
   closing sequences with `CLOSING` and `IMPACT`, which are the derived cases
   used for the final experiments.

## Script 1: aggregate raw data

The main entry point is `aggregate_door_data.py`.

What it does:

- Keeps the original CSV metadata block.
- Adds `door_state` using a last-known match against VersusLog.
- Adds `door_percent_open` using either last-known matching or optional linear interpolation.
- Preserves the input folder structure in the output folder.
- Uses the VersusLog timestamps converted from `Europe/Madrid` to UTC.

Useful options:

- `--time-offset-ms`: shift the VersusLog timeline before matching.
- `--interpolate-percent`: enable linear interpolation for `door_percent_open`.
- `--state-tolerance-ms`: restrict the state match window if needed.
- `--percent-tolerance-ms`: restrict the percent match window if needed.
- `--debug-folder`: generate temporary inspection CSV files for the input timeline and the VersusLog timeline.
- `--overwrite`: overwrite existing output files.

## Script 2: extract derived closing-impact data

The main entry point is `extract_closing_impact.py`.

What it does:

- Reads the processed CSV files.
- Keeps only rows where `impact` is `IMPACT` or `CLOSING`.
- Removes any `CLOSING` rows that appear after the first `IMPACT`.
- Preserves the input folder structure in the output folder.

Useful options:

- `--split-by-impact`: automatically routes each file to a `with_impact/` or `without_impact/` subfolder inside `--output-folder` based on whether the filtered data contains at least one `IMPACT` row. Use this flag to avoid files without impact events being placed in the `with_impact/` folder.
- `--overwrite`: overwrite existing output files.

## Preview notebook

For a quick visual inspection of the aggregated data, open
`DataAgregatedExplore.ipynb` in this same folder. The notebook plots the
aligned sensor data for each generated CSV file so you can review the door
states and the impact windows before using the dataset for ML experiments.

## Dataset generation commands

Run these commands from `DataPipeline\DataAgregation`.

### 1. Enrotllable1: aggregate raw data

```powershell
python aggregate_door_data.py `
  --input-folder ..\..\DataSet\raw\enrotllable1 `
  --versus-log <path\to\YYYYMMDD_HHMMSS_VersusLog.txt> `
  --output-folder ..\..\DataSet\processed\enrotllable1 `
  --time-offset-ms -5400 `
  --preview-rows 5 `
  --overwrite
```

### 2. Batent: aggregate raw data

```powershell
python aggregate_door_data.py `
  --input-folder ..\..\DataSet\raw\batent `
  --versus-log <path\to\YYYYMMDD_HHMMSS_VersusLog.txt> `
  --output-folder ..\..\DataSet\processed\batent `
  --time-offset-ms -10500 `
  --preview-rows 5 `
  --overwrite
```

### 3. Enrotllable_Prof: aggregate raw data

```powershell
python aggregate_door_data.py `
  --input-folder ..\..\DataSet\raw\enrotllable_prof `
  --versus-log <path\to\YYYYMMDD_HHMMSS_VersusLog.txt> `
  --output-folder ..\..\DataSet\processed\enrotllable_prof `
  --time-offset-ms -3500 `
  --preview-rows 5 `
  --overwrite
```

### 4. Enrotllable1: extract closing-impact subset

```powershell
python extract_closing_impact.py `
  --input-folder ..\..\DataSet\processed\enrotllable1 `
  --output-folder ..\..\DataSet\derived\closing_impact\enrotllable1 `
  --split-by-impact `
  --preview-rows 5 `
  --overwrite
```

This routes each file to `derived/closing_impact/enrotllable1/with_impact/` or
`derived/closing_impact/enrotllable1/without_impact/` based on IMPACT presence.

### 5. Batent: extract closing-impact subset

```powershell
python extract_closing_impact.py `
  --input-folder ..\..\DataSet\processed\batent `
  --output-folder ..\..\DataSet\derived\closing_impact\batent `
  --split-by-impact `
  --preview-rows 5 `
  --overwrite
```

### 6. Enrotllable_Prof: extract closing-impact subset

```powershell
python extract_closing_impact.py `
  --input-folder ..\..\DataSet\processed\enrotllable_prof `
  --output-folder ..\..\DataSet\derived\closing_impact\enrotllable_prof `
  --split-by-impact `
  --preview-rows 5 `
  --overwrite
```

## Dependencies

The implementation uses:

- `pandas`

Optional for future visual previews:

- `matplotlib`