list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_application_credential>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_data_inventory>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_db>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_data_process>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_data_process_ai_task>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_data_process_system>)
# host ftrace parser: system/ftrace_generic_event_processor.cpp links against it
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_ftrace>)
# host PMU parser: system/host_pmu_counter_processor.cpp links against it
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_host_pmu>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dfx>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_environment>)
aux_source_directory(${TOP_DIR}/test/msprof_cpp/analysis_ut/domain/data_process/test SOURCES)

list(APPEND SOURCES
    $<TARGET_OBJECTS:utfile_analysis_csrc_infrastructure_process_topo_graph_cpp>
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_device_context_load_host_data_cpp>
)

add_executable(data_process_utest
        ${SOURCES}
)

target_link_libraries(data_process_utest PRIVATE
        -lsqlite3
)

run_test(data_process_utest)
