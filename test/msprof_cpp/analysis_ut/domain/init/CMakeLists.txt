list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_data_inventory>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_domain_entities_hal>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_init>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_process>)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)

aux_source_directory(${TOP_DIR}/test/msprof_cpp/analysis_ut/domain/init/test DEVICE_TASK_SOURCE)
list(APPEND DEVICE_TASK_SOURCE $<TARGET_OBJECTS:utobj_test_msprof_cpp_analysis_ut_stubs_dfx>)

add_executable(device_init_utest
    ${DEVICE_TASK_SOURCE}
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_device_context_cpu_info_cpp>
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_device_context_device_context_cpp>
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_device_context_device_info_cpp>
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_device_context_load_start_log_cpp>
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_device_context_sample_info_cpp>
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_device_context_single_device_cpp>
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_device_context_start_info_cpp>
)

run_test(device_init_utest)
