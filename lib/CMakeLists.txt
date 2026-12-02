add_library(zion_rpu_lib STATIC
  src/zl_codec.c src/zl_cfg.c src/zl_io.c src/zl_link.c src/zl_engine.c)
add_library(zion::rpu_lib ALIAS zion_rpu_lib)
target_include_directories(zion_rpu_lib PUBLIC include)
target_link_libraries(zion_rpu_lib PUBLIC zion_link_schema)
zion_rpu_set_warnings(zion_rpu_lib)
