# Integrating a new TFLite model into the firmware

Two files need to be updated when changing the model:

| File | What it contains |
|---|---|
| `model_data.h` | The `.tflite` binary embedded as a C array |
| `tflite_model.cc` | Window size, threshold, z-score stats, TFLite ops |

The scripts in `import/` automate both steps.

---

## Prerequisites

- Python 3.x (miniconda3 or any environment — no extra packages needed)
- The trained `.tflite` file
- The normalisation stats from the training notebook (mean + std per channel)

---

## Step 1 — Generate `model_data.h`

```bash
cd main/inference/import
python generate_model_data.py path/to/model.tflite
```

Output is written to `../model_data.h` automatically.  
Use `--out <path>` to override the destination.

---

## Step 2 — Patch `tflite_model.cc`

### Option A — JSON file (recommended)

Copy `import/example_stats.json`, fill in the values from the training notebook,
then run:

```bash
python update_tflite_model.py --stats my_stats.json
```

### Option B — Command-line values

```bash
python update_tflite_model.py \
    --mean 0.20542 10.25769 0.59965 1.95774 1.11908 -0.21801 \
    --std  0.23852  0.60275  0.29431 5.63223  0.29852  0.54639 \
    --threshold 0.11
```

### JSON format (`example_stats.json`)

```json
{
    "mean": [accel_x, accel_y, accel_z, gyro_x, gyro_y, gyro_z],
    "std":  [accel_x, accel_y, accel_z, gyro_x, gyro_y, gyro_z],
    "threshold": 0.11,
    "window_samples": 100,
    "n_channels": 6,
    "arena_kb": 80
}
```

`mean` and `std` are mandatory. The rest are optional (current values kept if omitted).

### Things to check manually

- **TFLite ops**: if the new model uses different ops than the current TCN, update
  the `s_resolver.AddXxx()` calls in `edge_impulse_model_init()` inside `tflite_model.cc`.
  Use [Netron](https://netron.app) to inspect the model ops visually.
- **Arena size**: if `AllocateTensors()` fails at runtime, increase `--arena-kb`
  (default 80). The boot log shows actual usage:
  ```
  I (xxx) TFLM_MODEL: TFLite Micro backend ready — arena used XXXXX / 81920 bytes
  ```

---

## Step 3 — Rebuild and flash

```bash
idf.py build
idf.py -p COM4 flash monitor
```

---

## Switching between TFLite and Edge Impulse backends

Via `idf.py menuconfig` → *Garage Door Acquisition Configuration → Edge Impulse
Configuration → Inference Model Backend*:

| Option | Files compiled |
|---|---|
| TensorFlow Lite Micro | `tflite_model.cc` + `esp-tflite-micro` managed component |
| Edge Impulse export | `edge_impulse_model.cpp`, `ei_platform_porting.cpp` + EI SDK sources |

`inference_engine.c` and `main_production.c` are identical for both backends.
