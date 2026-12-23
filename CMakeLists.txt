# Zion-RPU - Cortex-R5F real-time I/O firmware and portable zion-link library.
# SPDX-License-Identifier: AGPL-3.0-only
cmake_minimum_required(VERSION 3.16)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" ZION_RPU_VERSION_STRING LIMIT_COUNT 1)
project(zion-rpu VERSION ${ZION_RPU_VERSION_STRING} LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON) # printf attribute / gnu helpers; core stays portable C11
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ZION_RPU_BUILD_HOST "Build the host simulator (zion-rpu-sim)" ON)
option(ZION_RPU_BUILD_TESTS "Build unit tests" ON)
option(ZION_RPU_BUILD_XILINX "Build the Cortex-R5F firmware (needs the Xilinx BSP, see doc/bringup-kv260.md)" OFF)
option(ZION_RPU_WARNINGS_AS_ERRORS "Treat warnings as errors" ON)
option(ZION_RPU_SANITIZE "Build host targets with ASan+UBSan" OFF)
option(ZION_RPU_COVERAGE "Build host targets with gcov instrumentation" OFF)
option(ZION_RPU_FETCH_FLATCC "Download and build flatcc if it is not installed" ON)
set(ZION_RPU_BUILD_ID "dev" CACHE STRING "Short build id embedded in Hello")

include(cmake/CompilerWarnings.cmake)
include(cmake/Flatcc.cmake)

zion_rpu_generate_schema(${CMAKE_CURRENT_SOURCE_DIR}/schema/zion_link.fbs)

add_subdirectory(lib)
if(ZION_RPU_BUILD_HOST)
  add_subdirectory(app/host)
endif()
if(ZION_RPU_BUILD_XILINX)
  add_subdirectory(app/xilinx_r5)
endif()
if(ZION_RPU_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
  enable_testing()
  add_subdirectory(test)
endif()
