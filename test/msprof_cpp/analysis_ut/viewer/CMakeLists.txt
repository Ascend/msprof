list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_association_cann>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_application_credential>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_db>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_persistence_host>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dfx>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_entities_tree>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_host_cann>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_host>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_environment>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_adapter>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_data_inventory>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_data_process>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_data_process_ai_task>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_data_process_system>)
# host ftrace parser: system/ftrace_generic_event_processor.cpp links against it
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_ftrace>)
# host PMU parser: system/host_pmu_counter_processor.cpp links against it
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_host_system>)
aux_source_directory(${TOP_DIR}/test/msprof_cpp/analysis_ut/viewer/test SOURCES)

list(APPEND SOURCES
    $<TARGET_OBJECTS:utfile_analysis_csrc_infrastructure_process_topo_graph_cpp>
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_device_context_load_host_data_cpp>
)

add_executable(viewer_utest
    ${SOURCES}
)

target_link_libraries(viewer_utest PRIVATE
    -lsqlite3
)

run_test(viewer_utest)
