# Cross toolchain for the Zynq UltraScale+ Cortex-R5F (hard-float, ARM mode).
#   cmake -S . -B build-r5 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-cortexr5.cmake \
#         -DZION_RPU_BUILD_XILINX=ON -DZION_RPU_BSP_DIR=<bsp> -DZION_RPU_PLATFORM_GLUE_DIR=<glue> ...
# Use the compiler version that matches your BSP (AMD ships arm-none-eabi-gcc inside Vitis).
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(ZION_RPU_CROSS_PREFIX "arm-none-eabi-" CACHE STRING "Toolchain prefix")

find_program(CMAKE_C_COMPILER ${ZION_RPU_CROSS_PREFIX}gcc REQUIRED)
find_program(CMAKE_ASM_COMPILER ${ZION_RPU_CROSS_PREFIX}gcc REQUIRED)
find_program(CMAKE_AR ${ZION_RPU_CROSS_PREFIX}ar REQUIRED)
find_program(CMAKE_OBJCOPY ${ZION_RPU_CROSS_PREFIX}objcopy REQUIRED)
find_program(CMAKE_SIZE ${ZION_RPU_CROSS_PREFIX}size)

set(ZION_R5_FLAGS "-mcpu=cortex-r5 -mfpu=vfpv3-d16 -mfloat-abi=hard -marm")
set(CMAKE_C_FLAGS_INIT "${ZION_R5_FLAGS} -ffunction-sections -fdata-sections -fno-common")
set(CMAKE_ASM_FLAGS_INIT "${ZION_R5_FLAGS}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${ZION_R5_FLAGS} -Wl,--gc-sections")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
