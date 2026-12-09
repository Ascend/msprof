list(APPEND DEVICE_MODELING_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_data_inventory>)
list(APPEND DEVICE_MODELING_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_process>)
list(APPEND DEVICE_MODELING_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_domain_entities_hal>)
list(APPEND DEVICE_MODELING_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_modeling>)
list(APPEND DEVICE_MODELING_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_init>)
list(APPEND DEVICE_MODELING_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_modeling_batch_id>)
list(APPEND DEVICE_MODELING_SOURCE $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)

list(APPEND DEVICE_MODELING_SOURCE $<TARGET_OBJECTS:utobj_test_msprof_cpp_analysis_ut_stubs_dfx>)
aux_source_directory(${TOP_DIR}/test/msprof_cpp/analysis_ut/domain/modeling/test DEVICE_MODELING_SOURCE)

add_executable(device_modeling_utest
    ${DEVICE_MODELING_SOURCE}
)

run_test(device_modeling_utest)
