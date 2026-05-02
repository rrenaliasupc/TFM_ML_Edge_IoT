"""
export_for_report.py
--------------------
Copies all figures from the notebooks' results/ folders to
report_latex/photos/Results/, preserving the T1/T2/T3/<model>/ hierarchy.

Usage:
    python export_for_report.py [--dry-run]

Source:  implementation/ModelTraining/T{x}/results/<model>/<prefix>_*.png
Dest:    report_latex/photos/Results/T{x}/<model>/<prefix>_*.png
"""

import argparse
import shutil
from pathlib import Path

# ── Paths ─────────────────────────────────────────────────────────────────────
SCRIPT_DIR  = Path(__file__).parent                          # .../ModelTraining/
REPORT_ROOT = SCRIPT_DIR.parents[1] / 'report_latex' / 'photos' / 'Results'

MODELS = {
    'T1': ['tcn', 'conv1d', 'ffnn', 'lstm'],
    'T2': ['tcn', 'conv1d', 'ffnn', 'lstm'],
    'T3': ['ffnn_ae'],
}


def export(dry_run: bool = False) -> None:
    copied = 0
    skipped = 0

    for task, models in MODELS.items():
        for model in models:
            src_dir  = SCRIPT_DIR / task / 'results' / model
            dest_dir = REPORT_ROOT / task / model

            if not src_dir.exists():
                print(f'[SKIP] Source not found: {src_dir}')
                skipped += 1
                continue

            png_files = sorted(src_dir.glob('*.png'))
            if not png_files:
                print(f'[SKIP] No PNG files in: {src_dir}')
                skipped += 1
                continue

            if not dry_run:
                dest_dir.mkdir(parents=True, exist_ok=True)

            for src_file in png_files:
                dest_file = dest_dir / src_file.name
                if dry_run:
                    print(f'[DRY]  {src_file.relative_to(SCRIPT_DIR)}  ->  {dest_file.relative_to(REPORT_ROOT.parent.parent)}')
                else:
                    shutil.copy2(src_file, dest_file)
                    print(f'[COPY] {src_file.name}  ->  {dest_file.relative_to(REPORT_ROOT.parent.parent)}')
                copied += 1

    print(f'\nDone. {"Would copy" if dry_run else "Copied"} {copied} files. Skipped {skipped} dirs.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Export notebook figures to report_latex/photos/Results/')
    parser.add_argument('--dry-run', action='store_true',
                        help='Print actions without copying files')
    args = parser.parse_args()
    export(dry_run=args.dry_run)
