# CMakeLists.txt - ESP-IDF Project for Garage Door Data Acquisition
# Master's Thesis: Edge AI with Edge Impulse vs TFLM comparison
# Author: Ricard Renalias Zueras
# Date: February 2026

cmake_minimum_required(VERSION 3.16)

# Define project name
set(PROJECT_NAME "garage_door_acquisition")

# Include ESP-IDF project system
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Create project
project(${PROJECT_NAME})
