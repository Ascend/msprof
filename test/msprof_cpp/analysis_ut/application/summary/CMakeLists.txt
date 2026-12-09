list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_data_inventory>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dump_tools>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dump_tools_csv_tool>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dump_tools_json_tool>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dfx>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_process>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_environment>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_entities_json_trace>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_data_process>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_data_process_ai_task>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_data_process_system>)
# host ftrace parser: system/ftrace_generic_event_processor.cpp links against it
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_ftrace>)
# host PMU parser: system/host_pmu_counter_processor.cpp links against it
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_host_pmu>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_environment>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_db>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_application_timeline>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_application_summary>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_application_database>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_application_credential>)
list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_application>)
aux_source_directory(${TOP_DIR}/test/msprof_cpp/analysis_ut/application/summary/test SOURCES)

list(APPEND SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_device_context>)

include(${TOP_DIR}/test/msprof_cpp/analysis_ut/native_topology_sources.cmake)

add_executable(export_summary_utest
        ${SOURCES}
)

target_link_libraries(export_summary_utest PRIVATE
    -lsqlite3
)

run_test(export_summary_utest)
