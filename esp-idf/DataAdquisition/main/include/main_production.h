/**
 * @file main_production.h
 * @brief Production mode - Full data acquisition system
 */

#ifndef MAIN_PRODUCTION_H
#define MAIN_PRODUCTION_H

/**
 * @brief Main function for production mode
 * 
 * Runs full data acquisition system with:
 * - FreeRTOS sensor tasks
 * - SD card storage
 * - Maneuver detection
 * - Real-time statistics
 */
void production_main(void);

#endif // MAIN_PRODUCTION_H
