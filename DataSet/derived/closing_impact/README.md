# Closing Impact Subset

This subset contains closing sequences extracted from the processed data.
Each door type has its own subfolder, and within it the sessions are split into:

- `with_impact/`: closing captures where at least one IMPACT event is present.
- `without_impact/`: closing captures where no IMPACT event was detected.

Folder structure:

```
closing_impact/
├── enrotllable1/
│   ├── with_impact/      # 13 sessions
│   └── without_impact/   # 1 session (183031)
├── batent/
│   ├── with_impact/      # 13 sessions
│   └── without_impact/   # 2 sessions (184548, 190004)
└── enrotllable_prof/
    └── with_impact/      # 10 sessions (all have IMPACT)
```

The split is performed automatically by `extract_closing_impact.py --split-by-impact`.
The `impact` column (post-processed semantic label) is used to determine the split,
not the raw `impact_detected` hardware signal.
