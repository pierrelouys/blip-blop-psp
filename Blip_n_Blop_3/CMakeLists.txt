cmake_minimum_required(VERSION 3.16)
project(BlipBlopPSP LANGUAGES C CXX)

# Compatibility entry point for automation that expects the original source
# directory name. The canonical CMake configuration is one directory above.
include("${CMAKE_CURRENT_LIST_DIR}/../CMakeLists.txt")
