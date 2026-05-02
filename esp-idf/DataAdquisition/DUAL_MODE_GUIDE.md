# 🔄 Mode d'Operació Dual

El sistema té **2 modes seleccionables** via menuconfig:

## 📋 Modes Disponibles

### 🔧 CALIBRATION MODE (Mode Calibració)
**Ús:** Testing i calibració de sensors

**Funcions:**
- ✅ Test d'inicialització IMU i HX711
- ✅ Self-test del QMI8658C
- ✅ Lectura de temperatura
- ✅ Procediment de tare automàtic
- ✅ Calibració amb pes conegut (opcional)
- ✅ Captura contínua per verificació
- ✅ Mostra valors de calibració per copiar

**Quan usar-lo:**
- Primera vegada que connectes una galga nova
- Verificar que els sensors funcionen correctament
- Recalibrar després de canvis mecànics
- Debugging de problemes de sensors

### 🚀 PRODUCTION MODE (Mode Producció)
**Ús:** Captura de dades completa per al TFM

**Funcions:**
- ✅ Captura sincronitzada multi-sensor (IMU 100Hz, HX711 10Hz)
- ✅ Tasks FreeRTOS concurrents
- ✅ Guardat a targeta SD (CSV/JSON)
- ✅ Streaming sèrie en temps real
- ✅ Upload WiFi a Edge Impulse
- ✅ Detecció automàtica fi de maniobra

**Quan usar-lo:**
- Captura de datasets per entrenar models
- Monitorització en temps real de la porta
- Proves de detecció d'impactes i maniobres

## ⚙️ Com Canviar de Mode

### Opció A: Via menuconfig (RECOMANAT)

```bash
cd implementation/esp-idf/DataAdquisition
idf.py menuconfig
```

Navega a:
```
Garage Door Acquisition Configuration
  → Application Mode
    [X] Production Mode (Data Capture)  ← Selecciona amb ESPAI
    [ ] Calibration Mode (Test & Calibrate)
```

Prem `S` per guardar, `Enter` per confirmar, `Q` per sortir.

Recompila:
```bash
idf.py build
idf.py -p COM3 flash monitor
```

### Opció B: Via sdkconfig.defaults

Edita `sdkconfig.defaults` i afegeix:

```ini
# Per mode calibració
CONFIG_CALIBRATION_MODE=y
CONFIG_PRODUCTION_MODE=n

# O per mode producció
# CONFIG_CALIBRATION_MODE=n
# CONFIG_PRODUCTION_MODE=y
```

Després:
```bash
idf.py fullclean
idf.py build
idf.py -p COM3 flash monitor
```

## 📊 Comparació de Modes

| Característica | Calibration | Production |
|---|---|---|
| **Inicialització sensors** | ✅ | ✅ |
| **Self-test IMU** | ✅ | ❌ |
| **Calibració HX711** | ✅ | ❌ |
| **FreeRTOS tasks** | ❌ | ✅ |
| **Cues de dades** | ❌ | ✅ |
| **SD card** | ❌ | ✅ |
| **WiFi upload** | ❌ | ✅ |
| **Detecció maniobres** | ❌ | ✅ |
| **Durada execució** | Continu | Per maniobra |
| **Sortida** | CSV a serial | CSV+JSON a SD+serial |

## 🔄 Workflow Típic

### 1️⃣ Primera vegada amb una galga nova

```bash
# Canvia a mode calibració
idf.py menuconfig → Calibration Mode
idf.py build flash monitor

# Segueix el procediment:
# - Treu tot el pes (TARE automàtic)
# - Opcionalcopia els valors mostrats
# - Actualitza main.c i Kconfig.projbuild
```

### 2️⃣ Captura de datasets

```bash
# Canvia a mode producció
idf.py menuconfig → Production Mode
idf.py build flash monitor

# El sistema:
# - Espera activitat del sensor
# - Captura dades automàticament
# - Detecta fi de maniobra
# - Guarda a SD i fa upload
```

### 3️⃣ Debugging o verificació

```bash
# Torna a mode calibració per testejar sensors
idf.py menuconfig → Calibration Mode
idf.py build flash monitor
```

## 💡 Tips

**No perdis temps recompilant tot:**
- Usa `idf.py build` (no `fullclean`) quan només canviïs de mode
- El codi de calibració sempre està al binari, només s'activa condicionalment

**Verifica el mode actiu:**
Al iniciar, mira el log:
```
I (305) GARAGE_DOOR: CALIBRATION MODE - Sensor Test & Setup
```
o
```
I (305) GARAGE_DOOR: PRODUCTION MODE - Data Acquisition
```

**Si veus errors de compilació:**
```bash
idf.py fullclean
idf.py menuconfig  # Verifica el mode
idf.py build
```

## 📚 Documentació Relacionada

- [CALIBRATION_PROCEDURE.md](CALIBRATION_PROCEDURE.md) - Procediment detallat de calibració
- [TEST_INSTRUCTIONS.md](TEST_INSTRUCTIONS.md) - Instruccions de test generals
- [README.md](README.md) - Documentació principal del projecte
