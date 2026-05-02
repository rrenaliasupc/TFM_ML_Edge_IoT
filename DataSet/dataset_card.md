# Dataset Card

## Goal

Build a reusable dataset for machine learning studies on garage door behavior.

## Contents

- Raw sensor recordings.
- Aggregated recordings with aligned door labels.
- Derived subsets for specific experiments, such as closing with and without impact.

## Notes

- Preserve raw files unchanged.
- Store door-level metadata in `metadata/doors/`.
- Store session-level metadata in `metadata/sessions/`.
- Use `manifests/` and `splits/` to support training and evaluation.
