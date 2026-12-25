add_executable(zion_rpu_tests test_main.c test_codec.c test_link.c test_io_cfg.c test_engine.c test_ipc.c)
target_link_libraries(zion_rpu_tests PRIVATE zion::rpu_lib)
zion_rpu_set_warnings(zion_rpu_tests)
add_test(NAME zion_rpu_unit COMMAND zion_rpu_tests)
