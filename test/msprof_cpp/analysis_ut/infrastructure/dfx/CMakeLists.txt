list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dfx>)
aux_source_directory(${TOP_DIR}/test/msprof_cpp/analysis_ut/infrastructure/dfx/test SOURCES)

add_executable(dfx_utest
    ${SOURCES}
)

run_test(dfx_utest)
