# DataSet

Garage door dataset organized for machine learning experiments.

## Structure

- `raw/`: sensor data as originally captured.
- `processed/`: aligned and aggregated files with door labels and numeric features.
- `derived/`: task-specific subsets, such as closing sequences with and without impact.
- `metadata/`: dataset, door, and session metadata.
- `manifests/`: file lists and dataset indexes for ML pipelines.
- `splits/`: train, validation, and test definitions.

## Door

- `enrotllable1`
- `batent`
- `enrotllable_prof`

## Recommended use

Keep raw data immutable, derive processed and task-specific subsets from it, and use manifests/splits to build reproducible ML datasets.
