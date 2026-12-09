list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dump_tools>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dump_tools_json_tool>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dump_tools_csv_tool>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dfx>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_db>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_domain_entities_json_trace>)

aux_source_directory(${TOP_DIR}/test/msprof_cpp/analysis_ut/infrastructure/dump_tools/test DEVICE_TASK_SOURCE)
aux_source_directory(${TOP_DIR}/test/msprof_cpp/analysis_ut/infrastructure/dump_tools/sample DEVICE_TASK_SOURCE)

add_executable(dump_tools_utest
    ${DEVICE_TASK_SOURCE}
)

target_link_libraries(dump_tools_utest PRIVATE
    -lsqlite3
)

target_include_directories(dump_tools_utest PRIVATE
    ${TOP_DIR}/analysis/csrc
    ${TOP_DIR}/opensource/rapidjson/include
    ${TOP_DIR}/test/msprof_cpp/analysis_ut/infrastructure/dump_tools/
    ${TOP_DIR}/test/msprof_cpp/analysis_ut/infrastructure/dump_tools/csv_tool/
)

run_test(dump_tools_utest)
