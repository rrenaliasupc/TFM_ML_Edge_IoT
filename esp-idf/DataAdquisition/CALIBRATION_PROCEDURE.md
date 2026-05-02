# 📏 Procediment de Calibració del HX711 / Galga Extensomètrica

Aquest document descriu el procediment per calibrar una nova galga extensomètrica amb l'HX711.

## 🎯 Objectiu

Obtenir els valors d'**OFFSET** i **SCALE FACTOR** específics per cada galga extensomètrica que utilitzis.

## 📋 Material Necessari

- Galga extensomètrica connectada a l'HX711
- Pesos calibrats coneguts (recomanat: 10 kg per defecte, o 5 kg, 20 kg segons rang)
- Connexió sèrie al ESP32-S3 (921600 baud)

## 🔧 Procediment Complet

### Opció A: Calibració Ràpida (només TARE)

Usa aquesta opció si ja coneixes el scale factor de la galga (per exemple, de l'Arduino).

1. **Treu tot el pes** de la galga
2. **Compila i executa** el programa:
   ```bash
   cd implementation/esp-idf/DataAdquisition
   idf.py build
   idf.py -p COM3 flash monitor
   ```
3. **Espera el Test 5** - Calibration
4. Quan aparegui "Remove ALL weight from sensor", **confirma que no hi ha res sobre la galga**
5. **Espera 5 segons** - el sistema farà el TARE automàticament
6. **Copia els valors** que es mostren al final:
   ```
   ╔════════════════════════════════════════════════════════════╗
   ║         📋 CALIBRATION VALUES FOR THIS LOAD CELL           ║
   ╠════════════════════════════════════════════════════════════╣
   ║  OFFSET:       -8234150                                    ║
   ║  SCALE FACTOR:    21.610460                                ║
   ╚════════════════════════════════════════════════════════════╝
   ```

### Opció B: Calibració Completa (TARE + SCALE FACTOR)

Usa aquesta opció per obtenir un scale factor nou per la galga.

1. **Edita `main/main.c`** (aproximadament línia 165):
   
   **DESCOMENTA** aquest bloc:
   ```c
   // Uncomment and modify these lines to calibrate with a known weight:
   /*
   ESP_LOGI(TAG, "   Place 10.000 kg weight and wait...");
   vTaskDelay(pdMS_TO_TICKS(5000));
   ESP_LOGI(TAG, "   Calibrating with 10 samples...");
   ret = hx711_calibrate(10.000f, 10);  // Change weight value as needed
   if (ret == ESP_OK) {
       ESP_LOGI(TAG, "   ✅ Calibration complete!");
   } else {
       ESP_LOGE(TAG, "   ❌ Calibration failed: %s", esp_err_to_name(ret));
   }
   */
   ```
   
   **Canvia a:**
   ```c
   // CALIBRATION ENABLED - Using 10.000 kg known weight
   ESP_LOGI(TAG, "   Place 10.000 kg weight and wait...");
   vTaskDelay(pdMS_TO_TICKS(5000));
   ESP_LOGI(TAG, "   Calibrating with 10 samples...");
   ret = hx711_calibrate(10.000f, 10);  // ← CANVIA EL PES SI CAL
   if (ret == ESP_OK) {
       ESP_LOGI(TAG, "   ✅ Calibration complete!");
   } else {
       ESP_LOGE(TAG, "   ❌ Calibration failed: %s", esp_err_to_name(ret));
   }
   ```

2. **Treu tot el pes** de la galga

3. **Compila i executa**:
   ```bash
   idf.py build
   idf.py -p COM3 flash monitor
   ```

4. **Test 5 - Seqüència:**
   - **Step 1 (TARE)**: Espera 5 segons sense pes → Tare automàtic
   - **Step 2 (CALIBRATION)**: 
     - Col·loca **exactament** el pes que has configurat (per defecte 10.000 kg)
     - Espera 5 segons més
     - El sistema calcularà el scale factor automàticament

5. **Copia els valors finals**:
   ```
   ╔════════════════════════════════════════════════════════════╗
   ║  OFFSET:       -8234150                                    ║
   ║  SCALE FACTOR:    23.456789                                ║
   ╚════════════════════════════════════════════════════════════╝
   ```

## 📝 Aplicar la Calibració

Després d'obtenir els valors, has d'actualitzar **2 fitxers**:

### 1️⃣ Configuració per defecte - `main/Kconfig.projbuild`

Cerca la línia **~145** i canvia el valor per defecte:

```kconfig
config HX711_SCALE_FACTOR
    string "HX711 Scale Factor"
    default "21.61046"  ← CANVIA AQUEST VALOR
    help
        Calibration scale factor for HX711 (raw units to kg conversion).
```

**Exemple després de calibració:**
```kconfig
config HX711_SCALE_FACTOR
    string "HX711 Scale Factor"
    default "23.456789"  ← NOU VALOR
    help
        Calibration scale factor for HX711 (raw units to kg conversion).
```

### 2️⃣ Codi del programa - `main/main.c`

Cerca la línia **~122** i canvia els valors d'inicialització:

```c
hx711_config_t hx711_config = {
    .dout_pin = HX711_DOUT_PIN,
    .sck_pin = HX711_SCK_PIN,
    .gain = HX711_GAIN_128,
    .offset = 0,              ← CANVIA AQUEST VALOR
    .scale = 21.61046f,       ← CANVIA AQUEST VALOR
    .enable_impact_detection = true,
    .impact_threshold_kg = 1.0f,
    .impact_debounce_ms = 100,
};
```

**Exemple després de calibració:**
```c
hx711_config_t hx711_config = {
    .dout_pin = HX711_DOUT_PIN,
    .sck_pin = HX711_SCK_PIN,
    .gain = HX711_GAIN_128,
    .offset = -8234150,       ← NOU OFFSET
    .scale = 23.456789f,      ← NOU SCALE FACTOR
    .enable_impact_detection = true,
    .impact_threshold_kg = 1.0f,
    .impact_debounce_ms = 100,
};
```

### 3️⃣ Recompila amb els nous valors

```bash
idf.py build
idf.py -p COM3 flash monitor
```

Ara el sensor hauria de llegir **0.000 kg** sense pes i el pes correcte amb càrrega.

## ✅ Verificació

Després d'aplicar la calibració, comprova que:

1. **Sense pes**: Lectura entre -0.100 i +0.100 kg
2. **Amb 10 kg**: Lectura entre 9.500 i 10.500 kg (±5% error)
3. **Impactes**: Només detecta quan la força supera 1.0 kg

## 🔬 Calibració Avançada

### Múltiples Punts de Calibració

Per galgas amb rangs grans, pots fer calibració multi-punt:

1. Fes TARE sense pes
2. Col·loca 5 kg → anota lectura raw
3. Col·loca 10 kg → anota lectura raw
4. Col·loca 20 kg → anota lectura raw
5. Calcula el scale factor promig:
   ```
   scale = (raw_value - offset) / known_weight
   ```

### Ajust del Threshold d'Impacte

Segons el teu cas d'ús, ajusta el threshold d'impacte:

```c
.impact_threshold_kg = 1.0f,  // ← Canvia segons necessitat
```

**Recomanacions:**
- Porta de garatge normal: 1.0 - 2.0 kg
- Detecció sensible: 0.5 - 1.0 kg
- Només impactes forts: 2.0 - 5.0 kg

## 📊 Registre de Calibracions

Crea un fitxer de registre per cada galga:

```
GALGA ID: GAL-001
DATA: 2026-02-08
OFFSET: -8234150
SCALE FACTOR: 23.456789
RANG: 0-50 kg
PES CALIBRACIÓ: 10.000 kg
NOTES: Galga instal·lada a porta principal
```

## ❓ Troubleshooting

### El TARE no funciona (valors lluny de 0)

- Comprova que la galga no té cap pes
- Fes un reset i torna a intentar
- Prova amb `num_samples = 20` per més precisió

### El SCALE FACTOR sembla incorrecte

- Verifica que el pes calibrat és exacte (usa balança de precisió)
- Comprova que has fet TARE abans de calibrar
- Prova amb un pes diferent (5 kg o 20 kg)

### Lectures inestables

- Augmenta el temps d'espera entre samples
- Millora el cablejat (cables curts i apantallats)
- Verifica que no hi ha vibracions mecàniques

## 📚 Referències

- Datasheet HX711: https://cdn.sparkfun.com/datasheets/Sensors/ForceFlex/hx711_english.pdf
- Arduino HX711 Library: https://github.com/bogde/HX711
