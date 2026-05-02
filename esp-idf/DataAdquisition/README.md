# Garage Door Data Acquisition - ESP-IDF Implementation

ESP32-S3 based data acquisition system for garage door supervisor with TinyML capabilities.

## 📋 Project Overview

This project implements a high-frequency sensor data acquisition system for:
- **IMU (QMI8658C)**: 100 Hz, 6-axis (accelerometer + gyroscope)
- **Pressure Sensor (HX711)**: 20 Hz, force/impact detection
- **Limit Switches**: Training-only auto-labeling sensors

**Purpose**: Collect datasets for Edge Impulse vs TensorFlow Lite Micro comparison in Master's Thesis.

## 🎯 Key Features

### Data Acquisition
- ✅ **Synchronized multi-sensor capture** via FreeRTOS tasks
- ✅ **Precise timing** with microsecond timestamps
- ✅ **Variable-length captures** with automatic maneuver detection
- ✅ **Impact detection** and safety relay output

### Storage Options
- ✅ **SD Card**: CSV/JSON files with session metadata
- ✅ **Serial Streaming**: Real-time output @ 921600 baud
- ✅ **WiFi Upload**: Direct upload to Edge Impulse API

### Output Formats
- ✅ **CSV**: Compatible with Python/MATLAB analysis
- ✅ **JSON**: Edge Impulse Data Forwarder format
- ✅ **Configurable**: Runtime format selection

### Advanced Features
- ✅ **Auto-stop detection**: Intelligently detects maneuver completion
- ✅ **Impact detection**: Pressure threshold-based with debouncing
- ✅ **Auto-labeling**: Uses limit switches for training labels
- ✅ **Session management**: Metadata tracking, file organization

## 🏗️ Project Structure

```
DataAdquisition/
├── CMakeLists.txt                  # ESP-IDF project configuration
├── sdkconfig.defaults              # Default build configuration
├── README.md                       # This file
├── CALIBRATION_PROCEDURE.md        # Sensor calibration guide
├── DUAL_MODE_GUIDE.md              # Calibration vs Production modes
├── TEST_INSTRUCTIONS.md            # Testing procedures
├── main/                           # Application-specific code
│   ├── CMakeLists.txt              # Main component build
│   ├── Kconfig.projbuild           # Configuration menu
│   ├── main.c                      # Application entry point
│   ├── main_calibration.c          # Calibration mode implementation
│   ├── main_production.c           # Production mode implementation
│   ├── include/
│   │   ├── main_common.h           # Shared pin definitions
│   │   ├── main_calibration.h
│   │   └── main_production.h
│   ├── tasks/
│   │   ├── sensor_tasks.c          # FreeRTOS sensor tasks
│   │   └── sensor_tasks.h
│   ├── storage/
│   │   ├── data_storage.c          # SD card & CSV output
│   │   └── data_storage.h
│   └── detection/
│       ├── maneuver_detector.c     # Auto-stop detection logic
│       └── maneuver_detector.h
└── components/                     # Reusable hardware drivers
    ├── imu_qmi8658/
    │   ├── imu_qmi8658.c           # QMI8658C I2C driver
    │   ├── include/imu_qmi8658.h
    │   └── CMakeLists.txt
    ├── hx711/
    │   ├── hx711_pressure.c        # HX711 load cell driver
    │   ├── include/hx711_pressure.h
    │   └── CMakeLists.txt
    └── time_sync/
        ├── time_sync.c             # WiFi + NTP time sync
        ├── include/time_sync.h
        └── CMakeLists.txt
```

### Architecture Notes

- **Dual Mode System**: Compile-time configuration switches between:
  - **Calibration Mode**: Sensor testing, offset calibration, continuous CSV output
  - **Production Mode**: FreeRTOS tasks, maneuver detection, session-based capture
- **Modular Design**: Hardware drivers in `components/`, application logic in `main/`
- **Separation of Concerns**: Organized by functionality (tasks, storage, detection)

## ⚙️ Configuration

### Operating Modes

The system has two mutually exclusive modes configured at compile time:

#### 🔧 **Calibration Mode** (`CONFIG_CALIBRATION_MODE`)
- **Purpose**: Sensor testing, offset calibration, verification
- **Behavior**: 
  - Sequential test phases for IMU and HX711
  - Continuous CSV data output (10 Hz)
  - No FreeRTOS tasks or maneuver detection
  - Ideal for hardware validation
- **Enable**: `idf.py menuconfig` → Garage Door Acquisition → Calibration Mode

#### 🚀 **Production Mode** (`CONFIG_PRODUCTION_MODE`)
- **Purpose**: Actual data acquisition for ML training
- **Behavior**:
  - FreeRTOS sensor tasks (100 Hz IMU, 20 Hz pressure)
  - Maneuver detection and auto-stop
  - Session-based SD card storage
  - WiFi time synchronization
- **Enable**: `idf.py menuconfig` → Garage Door Acquisition → Production Mode

**See [DUAL_MODE_GUIDE.md](DUAL_MODE_GUIDE.md) for detailed mode documentation.**

### Build-time Configuration (Kconfig)

```bash
idf.py menuconfig
```

Navigate to: **Garage Door Acquisition Configuration**

Key settings:
- **Operating Mode**: Calibration vs Production
- **WiFi SSID/Password**: For NTP time sync
- **IMU Sample Rate**: Default 100 Hz (production mode)
- **Pressure Sample Rate**: Default 20 Hz (production mode)
- **GPIO Pin Assignments**: HX711, switches, relay
- **Auto-stop parameters**: Thresholds and timeouts
- **Calibration values**: IMU offsets, HX711 scale factor

### Runtime Configuration

**Calibration values** can be stored in NVS (Non-Volatile Storage):
- IMU offset values (accel X/Y/Z, gyro X/Y/Z)
- HX711 scale factor and tare value

Configuration is persistent across reboots and can be updated via calibration mode.

**Future features**:
- Serial commands for runtime parameter adjustment
- WiFi web interface for configuration
- Configuration file on SD card

## 🚀 Quick Start

### Prerequisites

1. **ESP-IDF v5.0+** installed
2. **ESP32-S3-Touch-LCD-2** board
3. **QMI8658C** IMU (integrated on board)
4. **HX711** pressure sensor module
5. **SD Card** (optional, for storage)

### Hardware Connections

```
ESP32-S3 Connections:
├── IMU (QMI8658C) - I2C @ 0x6B
│   ├── SDA:  GPIO 48
│   └── SCL:  GPIO 47
├── HX711 Pressure Sensor
│   ├── DOUT: GPIO 6
│   └── SCK:  GPIO 7
├── Limit Switches (Training only)
│   ├── Switch D (near-floor): GPIO 2
│   └── Switch E (floor): GPIO 4
└── Safety Relay Output: GPIO 9
```

### Build and Flash

```bash
# Navigate to project directory
cd implementation/esp-idf/DataAdquisition

# Set target
idf.py set-target esp32s3

# Configure project - SELECT MODE HERE
idf.py menuconfig
# → Garage Door Acquisition Configuration
# → Select either "Calibration Mode" or "Production Mode"

# Build
idf.py build

# Flash and monitor
idf.py -p COM3 flash monitor
```

### Typical Workflow

1. **First time setup**: Build in **Calibration Mode**
   - Verify sensor connections
   - Calibrate IMU (find offsets)
   - Calibrate HX711 (scale factor)
   - See [CALIBRATION_PROCEDURE.md](CALIBRATION_PROCEDURE.md)

2. **Data acquisition**: Rebuild in **Production Mode**
   - Use calibrated values from Step 1
   - Perform maneuvers and collect data
   - Data saved to SD card as CSV files

## 📊 Data Output Formats

### CSV Format

**Production Mode** (separate sensor samples):
```csv
timestamp_us,sensor_type,accel_x,accel_y,accel_z,gyro_x,gyro_y,gyro_z,pressure_raw,pressure_kg,impact_detected
1234567890,IMU,0.123456,-0.345678,9.812345,0.500000,-1.200000,0.300000,,,
1234567900,PRESSURE,,,,,,,8450123,2.543,0
```

**Calibration Mode** (combined IMU + pressure):
```csv
timestamp_ms,accel_x,accel_y,accel_z,gyro_x,gyro_y,gyro_z,pressure_raw,pressure_kg,impact
12345,0.1234,-0.3456,9.8123,0.5000,-1.2000,0.3000,8450123,2.543,0
```

### JSON Format (Edge Impulse)

```json
{
  "protected": {
    "ver": "v1",
    "alg": "HS256"
  },
  "signature": "...",
  "payload": {
    "device_name": "ESP32-S3-GarageDoor",
    "device_type": "ESP32-S3-Touch-LCD-2",
    "interval_ms": 10,
    "sensors": [
      {"name": "accX", "units": "m/s2"},
      {"name": "accY", "units": "m/s2"},
      ...
    ],
    "values": [[...]]
  }
}
```

## 🎮 Usage

### Calibration Mode Flow

1. **Power on** → System runs 6 calibration test phases
2. **Phase 1-2**: IMU communication test
3. **Phase 3-4**: IMU offset calibration (place level and still)
4. **Phase 5-6**: HX711 calibration (tare and known weight)
5. **Continuous logging**: 10 Hz CSV output to serial and SD card

**See [CALIBRATION_PROCEDURE.md](CALIBRATION_PROCEDURE.md) for step-by-step guide.**

### Production Mode Flow

1. **Power on** → WiFi connects, NTP time sync
2. **Press trigger** → Starts maneuver capture
3. **Perform maneuver** → Sensors acquire at high frequency
4. **Auto-stop** → Detects completion (low motion + stable pressure)
5. **Save** → Session saved as timestamped CSV on SD card

### Serial Commands

Currently limited to monitoring output. Future expansion planned:

```
(Future)
start <label>       - Start capture with label
stop                - Stop capture
config              - Show current configuration
calibrate           - Enter calibration mode
list                - List saved sessions
```

## 📈 Performance Specifications

### Production Mode
- **IMU Sample Rate**: 100 Hz (10 ms period)
- **Pressure Sample Rate**: 5 Hz (200 ms period)
- **Timing Precision**: ±1 ms (FreeRTOS tick rate: 1 kHz)
- **Buffer Sizes**: 500 IMU samples, 25 pressure samples (5s windows)
- **Data Throughput**: ~6 KB/s (CSV format)
- **Serial Baud Rate**: 115200 bps
- **SD Card Write**: ~500 KB/s

### Calibration Mode
- **Sample Rate**: 10 Hz (100 ms period)
- **Output**: Real-time CSV to serial + SD card
- **Precision**: Single-precision float (6 decimal places)

## 🔬 Thesis Integration

### Data Collection Workflow

```
1. Capture multiple sessions with different labels:
   - "opening"
   - "closing"
   - "stopped"
   - "impact"
   - etc.

2. Export data:
   Option A: Direct WiFi upload to Edge Impulse
   Option B: SD card → PC → Edge Impulse upload
   Option C: Serial stream → Data Forwarder → Edge Impulse

3. Train models:
   Path 1: Edge Impulse Studio (GUI)
   Path 2: Export data → Custom TensorFlow/PyTorch → TFLM

4. Deploy & Compare:
   - Deploy Edge Impulse SDK to ESP32
   - Deploy custom TFLM model to ESP32
   - Compare: accuracy, latency, RAM/Flash, energy
```

## 🐛 Debugging

### Enable Verbose Logging

```bash
idf.py menuconfig
# Component config → Log output → Default log verbosity → Verbose
```

### Monitor Specific Tags

```c
// Main modes
esp_log_level_set("MAIN_C", ESP_LOG_DEBUG);    // Calibration mode
esp_log_level_set("MAIN_P", ESP_LOG_DEBUG);    // Production mode

// Components
esp_log_level_set("QMI8658", ESP_LOG_DEBUG);   // IMU driver
esp_log_level_set("HX711", ESP_LOG_DEBUG);     // Pressure sensor
esp_log_level_set("TIME_SYNC", ESP_LOG_DEBUG); // WiFi + NTP

// Application modules
esp_log_level_set("SENSOR_TASKS", ESP_LOG_DEBUG);
esp_log_level_set("DATA_STORAGE", ESP_LOG_DEBUG);
esp_log_level_set("MANEUVER_DET", ESP_LOG_DEBUG);
```

### Common Issues

**Q: IMU not detected**
- Check I2C connections (SDA: GPIO 48, SCL: GPIO 47)
- Verify I2C address is 0x6B
- Check power supply (3.3V)
- Run in calibration mode for diagnostics

**Q: HX711 reads incorrect values**
- Ensure DOUT/SCK connections (GPIO 6/7)
- Run calibration procedure with known weight
- Check for electrical noise on wires

**Q: SD card mount fails**
- Format as FAT32
- Check card compatibility (SDHC recommended)
- Verify SD card slot connections
- Check file permissions

**Q: WiFi time sync fails (production mode)**
- Check WiFi SSID/password in menuconfig
- Verify network has internet access for NTP
- Check firewall settings for UDP port 123

## 📝 TODO

### Completed ✅
- [x] Dual-mode architecture (calibration vs production)
- [x] IMU driver (QMI8658C) with I2C communication
- [x] HX711 pressure sensor driver
- [x] FreeRTOS sensor tasks (100 Hz IMU, 5 Hz pressure)
- [x] Maneuver detection with auto-stop
- [x] SD card data storage (CSV format)
- [x] WiFi + NTP time synchronization
- [x] Modular component structure
- [x] Calibration procedure and documentation

### In Progress 🚧
- [ ] Production mode testing and validation
- [ ] Edge Impulse data upload integration
- [ ] Runtime trigger controls (button/switch)

### Future Enhancements 💡
- [ ] Serial command interface for configuration
- [ ] WiFi web interface for monitoring
- [ ] JSON output format support
- [ ] OTA firmware updates
- [ ] Battery monitoring and power optimization
- [ ] Real-time data streaming via WiFi
- [ ] Multiple session label support

## 📚 References

- [ESP-IDF Programming Guide](https://docs.espressif.com/projects/esp-idf/)
- [Edge Impulse Ingestion API](https://docs.edgeimpulse.com/docs/edge-impulse-api/ingestion-api)
- [QMI8658C Datasheet](...)
- [HX711 Datasheet](...)

## 👨‍🎓 Author

**Ricard Renalias Zueras**  
Master's Thesis: _Execution of Machine Learning Algorithms at the Edge using Edge Impulse and IoT Devices_  
UPC - Master's degree in Machine Learning and Cybersecurity for Internet Connected Systems

---

**Status**: ✅ Core Implementation Complete - Calibration Mode Functional, Production Mode Testing

**Last Updated**: February 2026
