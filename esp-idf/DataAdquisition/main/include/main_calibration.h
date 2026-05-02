/**
 * @file main_calibration.h
 * @brief Calibration mode - Sensor testing and calibration
 */

#ifndef MAIN_CALIBRATION_H
#define MAIN_CALIBRATION_H

/**
 * @brief Main function for calibration mode
 * 
 * Runs comprehensive sensor testing and calibration procedures:
 * - IMU initialization and self-test
 * - HX711 load cell calibration
 * - Continuous sensor data reading
 */
void calibration_main(void);

#endif // MAIN_CALIBRATION_H
