list(APPEND PARSER_SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_entities_tree>)
list(APPEND PARSER_SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_adapter>)
list(APPEND PARSER_SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_environment>)
list(APPEND PARSER_SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_host>)
list(APPEND PARSER_SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_host_cann>)
list(APPEND PARSER_SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_domain_services_parser_host_system>)
list(APPEND PARSER_SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_dfx>)
list(APPEND PARSER_SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_utils>)
list(APPEND PARSER_SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_db>)
# host dumper 现在会把落库行发布到数据中心（DataInventory::Store/InputToData），需要补链接该对象库
list(APPEND PARSER_SOURCES $<TARGET_OBJECTS:utobj_analysis_csrc_infrastructure_data_inventory>)
aux_source_directory(${TOP_DIR}/test/msprof_cpp/analysis_ut/domain/host_parser/test PARSER_SOURCES)
list(APPEND PARSER_SOURCES
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_persistence_host_dpu_hccl_track_dumper_cpp>
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_persistence_host_ge_logic_stream_dumper_cpp>
)

list(APPEND PARSER_SOURCES
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_parser_parser_item_dvpp_parser_item_cpp>
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_parser_parser_item_factory_cpp>
)

add_executable(host_parser_utest
    ${PARSER_SOURCES}
    $<TARGET_OBJECTS:utfile_analysis_csrc_domain_services_persistence_host_number_mapping_cpp>
)

target_link_libraries(host_parser_utest PRIVATE
    -lsqlite3
)

run_test(host_parser_utest)
