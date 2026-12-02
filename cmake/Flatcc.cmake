# Locate (or fetch) flatcc and generate C code from the zion-link schema.
#
#   zion_rpu_generate_schema(<schema.fbs>)
#     -> target zion_link_schema (INTERFACE): generated headers + flatcc runtime
#
# Cross builds (Yocto / arm-none-eabi): provide a host flatcc compiler with
#   -DFLATCC_EXECUTABLE=/path/to/flatcc  and a target runtime via find_package/FLATCC_RT_LIB.

function(zion_rpu_generate_schema schema)
  get_filename_component(_name ${schema} NAME_WE)
  set(_gen_dir ${CMAKE_CURRENT_BINARY_DIR}/generated)
  file(MAKE_DIRECTORY ${_gen_dir})

  if(NOT FLATCC_EXECUTABLE)
    find_program(FLATCC_EXECUTABLE flatcc)
  endif()
  find_path(FLATCC_INCLUDE_DIR flatcc/flatcc.h)
  find_library(FLATCC_RT_LIB flatccrt)

  if((NOT FLATCC_EXECUTABLE OR NOT FLATCC_INCLUDE_DIR OR NOT FLATCC_RT_LIB) AND ZION_RPU_FETCH_FLATCC)
    include(FetchContent)
    set(FLATCC_TEST OFF CACHE BOOL "" FORCE)
    set(FLATCC_INSTALL OFF CACHE BOOL "" FORCE)
    set(FLATCC_ALLOW_WERROR OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(flatcc
      GIT_REPOSITORY https://github.com/dvidelabs/flatcc.git
      GIT_TAG        v0.6.1)
    FetchContent_MakeAvailable(flatcc)
    set(_use_fetched ON)
  endif()

  if(_use_fetched)
    set(_flatcc_cmd $<TARGET_FILE:flatcc_cli>)
    set(_flatcc_dep flatcc_cli)
    set(_rt flatccrt)
    set(_inc ${flatcc_SOURCE_DIR}/include)
  elseif(FLATCC_EXECUTABLE AND FLATCC_INCLUDE_DIR AND FLATCC_RT_LIB)
    set(_flatcc_cmd ${FLATCC_EXECUTABLE})
    set(_flatcc_dep "")
    set(_rt ${FLATCC_RT_LIB})
    set(_inc ${FLATCC_INCLUDE_DIR})
  else()
    message(FATAL_ERROR "flatcc not found. Install it, pass -DFLATCC_EXECUTABLE/-DFLATCC_RT_LIB, "
                        "or leave ZION_RPU_FETCH_FLATCC=ON.")
  endif()

  set(_outs
    ${_gen_dir}/${_name}_builder.h ${_gen_dir}/${_name}_reader.h ${_gen_dir}/${_name}_verifier.h
    ${_gen_dir}/flatbuffers_common_builder.h ${_gen_dir}/flatbuffers_common_reader.h)
  add_custom_command(
    OUTPUT ${_outs}
    COMMAND ${_flatcc_cmd} -a -o ${_gen_dir} ${schema}
    DEPENDS ${schema} ${_flatcc_dep}
    COMMENT "flatcc: generating C code from ${_name}.fbs"
    VERBATIM)
  add_custom_target(zion_link_schema_gen DEPENDS ${_outs})

  add_library(zion_link_schema INTERFACE)
  add_dependencies(zion_link_schema zion_link_schema_gen)
  # SYSTEM: generated code trips -Wconversion etc.; our own code stays strict.
  target_include_directories(zion_link_schema SYSTEM INTERFACE ${_gen_dir} ${_inc})
  target_link_libraries(zion_link_schema INTERFACE ${_rt})
endfunction()
