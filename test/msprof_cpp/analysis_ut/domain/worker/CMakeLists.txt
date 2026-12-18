list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_association_cann>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_host_worker>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dfx>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_host_cann>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_host_system>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_host>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_db>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_adapter>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_entities_tree>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_environment>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_persistence_host>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_host_pmu>)
# host dumper 会把落库行发布到数据中心（DataInventory::Store/InputToData），需要补链接该对象库
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_data_inventory>)
aux_source_directory(${TOP_DIR}/test/msprof_cpp/analysis_ut/domain/worker/test SOURCES)
list(APPEND SOURCES $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_modeling_npu_op_mem_calculator_cpp>)

add_executable(host_worker_utest
    ${SOURCES}
)

target_link_libraries(host_worker_utest PRIVATE
    -lsqlite3
)

run_test(host_worker_utest)
