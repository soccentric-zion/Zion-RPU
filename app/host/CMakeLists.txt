add_executable(zion-rpu-sim main.c)
target_link_libraries(zion-rpu-sim PRIVATE zion::rpu_lib)
zion_rpu_set_warnings(zion-rpu-sim)
