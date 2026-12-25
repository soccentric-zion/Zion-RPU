add_executable(zion-rpu-sim main.c)
target_link_libraries(zion-rpu-sim PRIVATE zion::rpu_lib)
target_compile_definitions(zion-rpu-sim PRIVATE ZION_RPU_BUILD_ID="${ZION_RPU_BUILD_ID}")
zion_rpu_set_warnings(zion-rpu-sim)

add_executable(zion-rpu-ipc-sim ipc_sim.c)
target_link_libraries(zion-rpu-ipc-sim PRIVATE zion::rpu_lib)
zion_rpu_set_warnings(zion-rpu-ipc-sim)
