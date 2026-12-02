# Cortex-R5F firmware: zion-link-rpu.elf. Needs the AMD/Xilinx BSP, see doc/bringup-kv260.md.
set(ZION_RPU_BSP_DIR "" CACHE PATH "BSP with include/ and lib/ (libxil, libfreertos, libmetal, libopen_amp)")
set(ZION_RPU_PLATFORM_GLUE_DIR "" CACHE PATH
    "Directory with AMD's openamp example glue: platform_info.c/h, zynqmp_r5_a53_rproc.c, helper.c")
set(ZION_RPU_FLATCC_RT_DIR "" CACHE PATH "Directory with a target build of libflatccrt.a (cross-built from flatcc)")

if(NOT ZION_RPU_BSP_DIR OR NOT ZION_RPU_PLATFORM_GLUE_DIR)
  message(FATAL_ERROR "Set ZION_RPU_BSP_DIR and ZION_RPU_PLATFORM_GLUE_DIR (see doc/bringup-kv260.md)")
endif()
if(NOT CMAKE_CROSSCOMPILING)
  message(FATAL_ERROR "The R5 firmware must be built with -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-cortexr5.cmake")
endif()

set(_fw zion-link-rpu)
add_executable(${_fw}
  src/main.c src/rpmsg_port.c src/gpio_port.c src/log_uart.c src/fault.c src/rsc_table.c
  ${ZION_RPU_PLATFORM_GLUE_DIR}/platform_info.c
  ${ZION_RPU_PLATFORM_GLUE_DIR}/zynqmp_r5_a53_rproc.c
  ${ZION_RPU_PLATFORM_GLUE_DIR}/helper.c)
set_target_properties(${_fw} PROPERTIES SUFFIX .elf)
target_include_directories(${_fw} PRIVATE include ${ZION_RPU_BSP_DIR}/include ${ZION_RPU_PLATFORM_GLUE_DIR})
target_link_directories(${_fw} PRIVATE ${ZION_RPU_BSP_DIR}/lib)
target_compile_definitions(${_fw} PRIVATE
  ZION_RPU_BUILD_ID="${ZION_RPU_BUILD_ID}"
  ZION_RPU_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
  ZION_RPU_VERSION_MINOR=${PROJECT_VERSION_MINOR}
  ZION_RPU_VERSION_PATCH=${PROJECT_VERSION_PATCH})
# FreeRTOS tick is 1 kHz: a 1 ms I/O period is the floor (see board header)
target_compile_definitions(zion_rpu_lib PUBLIC ZL_IO_PERIOD_MIN_US=1000u)
target_compile_options(${_fw} PRIVATE -Wall -Wextra -Os -g)
if(ZION_RPU_FLATCC_RT_DIR)
  target_link_directories(${_fw} PRIVATE ${ZION_RPU_FLATCC_RT_DIR})
endif()
target_link_options(${_fw} PRIVATE
  -T${CMAKE_CURRENT_SOURCE_DIR}/ld/lscript.ld -Wl,-Map=${_fw}.map -specs=nosys.specs)
target_link_libraries(${_fw} PRIVATE zion::rpu_lib
  -Wl,--start-group xil freertos metal open_amp flatccrt c m gcc -Wl,--end-group)

add_custom_command(TARGET ${_fw} POST_BUILD
  COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${_fw}>
  COMMENT "Image size (budget: 256 KB image region, see ld/lscript.ld)")
