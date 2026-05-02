# Driver Test Build Instructions

## Prerequisites

1. **ESP-IDF v5.0+** installed and configured
2. **ESP32-S3-Touch-LCD-2** board connected
3. **QMI8658C IMU** connected via I2C (SDA=48, SCL=47)
4. **HX711** pressure sensor connected (DOUT=6, SCK=7)

## Hardware Connections

```
ESP32-S3-Touch-LCD-2:
├── QMI8658C IMU (I2C @ 0x6B)
│   ├── SDA:  GPIO 48
│   └── SCL:  GPIO 47
│
└── HX711 Pressure Sensor
    ├── DOUT: GPIO 6
    └── SCK:  GPIO 7
```

## Build and Flash

```bash
# Navigate to project directory
cd implementation/esp-idf/DataAdquisition

# Set ESP-IDF environment (if not already set)
# Windows (PowerShell):
%USERPROFILE%\esp\esp-idf\export.ps1

# Set target to ESP32-S3
idf.py set-target esp32s3

# Build the project
idf.py build

# Flash and monitor (replace COM3 with your port)
idf.py -p COM3 flash monitor
```

## Expected Output

### Successful Initialization

```
I (xxx) SENSOR_TEST: ========================================
I (xxx) SENSOR_TEST: Garage Door Sensor Driver Test
I (xxx) SENSOR_TEST: ========================================
I (xxx) SENSOR_TEST: ESP-IDF Version: v5.x.x

I (xxx) SENSOR_TEST: Test 1: Initializing QMI8658C IMU...
I (xxx) QMI8658: Initializing QMI8658C IMU...
I (xxx) QMI8658: QMI8658C detected, Chip ID: 0x05
I (xxx) QMI8658: QMI8658C initialized successfully
I (xxx) SENSOR_TEST: ✅ IMU initialized successfully

I (xxx) SENSOR_TEST: Test 2: Running IMU self-test...
I (xxx) SENSOR_TEST: ✅ IMU self-test PASSED

I (xxx) SENSOR_TEST: Test 3: Reading IMU temperature...
I (xxx) SENSOR_TEST: ✅ Temperature: 25.34 °C

I (xxx) SENSOR_TEST: Test 4: Initializing HX711 pressure sensor...
I (xxx) HX711: Initializing HX711 pressure sensor...
I (xxx) HX711: HX711 initialized (DOUT=6, SCK=7, gain=1)
I (xxx) SENSOR_TEST: ✅ HX711 initialized successfully

I (xxx) SENSOR_TEST: Test 5: Checking HX711 ready state...
I (xxx) SENSOR_TEST: ✅ HX711 is ready for reading
```

### Continuous Data Stream

```
timestamp_ms,accel_x,accel_y,accel_z,gyro_x,gyro_y,gyro_z,pressure_raw,pressure_kg,impact
1234,0.1234,-0.5678,9.8123,0.45,-1.23,0.67,12345,0.571,0
1284,0.1245,-0.5670,9.8100,0.42,-1.20,0.65,12350,0.572,0
...
```

## Troubleshooting

### IMU Not Detected

**Error:** `E (xxx) SENSOR_TEST: ❌ IMU initialization FAILED: ESP_ERR_NOT_FOUND`

**Solutions:**
1. Check I2C wiring (SDA=48, SCL=47)
2. Verify 3.3V power supply to IMU
3. Check I2C address (should be 0x6B, alternative is 0x6A)
4. Add external pull-up resistors on SDA/SCL (4.7kΩ)

**Test I2C scan:**
```bash
# Use i2cdetect or ESP-IDF I2C scanner example
```

### HX711 Not Ready

**Warning:** `⚠️ HX711 not ready (may need warm-up time)`

**Solutions:**
1. Check wiring (DOUT=6, SCK=7)
2. Verify power supply (2.7-5.5V)
3. Wait 2-5 seconds for sensor to stabilize
4. Check that DOUT line is not stuck high

### Build Errors

**Error:** `CMake Error: Cannot find source file`

**Solution:** Make sure you're in the correct directory and all `.c` files exist

**Error:** `undefined reference to...`

**Solution:** Check that all required components are in CMakeLists.txt

## Verification Checklist

- [ ] IMU chip ID detected (0x05)
- [ ] IMU self-test passes
- [ ] Temperature reading is reasonable (15-40°C)
- [ ] HX711 sensor is ready
- [ ] Continuous data stream shows changing values
- [ ] Accelerometer Z-axis reads ~9.8 m/s² when level
- [ ] Gyroscope reads near 0 when stationary
- [ ] Pressure changes when force is applied

## Next Steps

Once both drivers are verified:

1. **Calibrate sensors**
   - IMU: Keep level and run calibration
   - HX711: Tare (zero) and calibrate with known weight

2. **Test real scenarios**
   - Move/shake device → IMU changes
   - Apply pressure → HX711 changes

3. **Proceed with full implementation**
   - Add FreeRTOS tasks
   - Implement data storage
   - Add WiFi connectivity

## Serial Monitor Tips

To capture data to file (Windows PowerShell):
```powershell
idf.py -p COM3 monitor | Tee-Object -FilePath sensor_data.csv
```

To stop monitoring: `Ctrl+]`
