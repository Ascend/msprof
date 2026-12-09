list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_entities_tree>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dfx>)
aux_source_directory(${TOP_DIR}/test/msprof_cpp/analysis_ut/infrastructure/utils/test SOURCES)

add_executable(utils_utest
    ${SOURCES}
)

run_test(utils_utest)
