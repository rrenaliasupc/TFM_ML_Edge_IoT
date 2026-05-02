# Manifests

This folder contains tabular indexes that make the dataset easier to consume in
machine learning pipelines.

Current files:

- `files.csv`: complete inventory of the raw, processed, and derived CSV files.
- `summary.csv`: compact count summary by subset and door type.

## Keeping manifests up to date

Regenerate both files whenever the dataset changes (new door types, new sessions,
relabeling, or folder restructuring):

```bash
python implementation/DataSet/manifests/update_manifests.py
```

The script scans the actual files on disk and rewrites both CSVs automatically.
No manual editing needed.
