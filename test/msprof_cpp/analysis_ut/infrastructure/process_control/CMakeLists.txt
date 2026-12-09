list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_data_inventory>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_process>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)

aux_source_directory(${TOP_DIR}/test/msprof_cpp/analysis_ut/infrastructure/process_control/test DEVICE_TASK_SOURCE)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_test_msprof_cpp_analysis_ut_stubs_dfx>)

add_executable(device_task_utest
    ${DEVICE_TASK_SOURCE}
)

target_include_directories(device_task_utest BEFORE PRIVATE
    ${TOP_DIR}/
    ${TOP_DIR}/analysis/csrc
    ${TOP_DIR}/test/msprof_cpp/analysis_ut/infrastructure/process_control/
)

run_test(device_task_utest)
