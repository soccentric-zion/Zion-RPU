add_library(zion_rpu_lib STATIC
  src/zl_codec.c src/zl_cfg.c src/zl_io.c src/zl_link.c src/zl_engine.c
  src/ipc/zp_server.c src/ipc/zp_methods.c
  src/ipc/zp_m_ipi_irq.c src/ipc/zp_m_ipi_poll.c src/ipc/zp_m_ipi_msg.c
  src/ipc/zp_m_ocm.c src/ipc/zp_m_tcm.c src/ipc/zp_m_ddr.c src/ipc/zp_m_rpmsg.c
  src/ipc/zp_m_libmetal.c src/ipc/zp_m_bram.c src/ipc/zp_m_axi_mailbox.c
  src/ipc/zp_m_axis_fifo.c src/ipc/zp_m_axi_dma.c)
add_library(zion::rpu_lib ALIAS zion_rpu_lib)
target_include_directories(zion_rpu_lib PUBLIC include)
target_link_libraries(zion_rpu_lib PUBLIC zion_link_schema)
target_compile_definitions(zion_rpu_lib PUBLIC
  ZION_RPU_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
  ZION_RPU_VERSION_MINOR=${PROJECT_VERSION_MINOR}
  ZION_RPU_VERSION_PATCH=${PROJECT_VERSION_PATCH})
zion_rpu_set_warnings(zion_rpu_lib)
