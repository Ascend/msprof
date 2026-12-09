list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_data_inventory>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_domain_entities_hal>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_domain_entities_metric>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_domain_entities_json_trace>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dump_tools_json_tool>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_domain_entities_tree>)

aux_source_directory(${TOP_DIR}/test/msprof_cpp/analysis_ut/domain/entities/test DEVICE_TASK_SOURCE)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_test_msprof_cpp_analysis_ut_stubs_dfx>)

add_executable(entities_utest
    ${DEVICE_TASK_SOURCE}
)

target_include_directories(entities_utest PRIVATE
    ${TOP_DIR}/opensource/rapidjson/include
)

run_test(entities_utest)
