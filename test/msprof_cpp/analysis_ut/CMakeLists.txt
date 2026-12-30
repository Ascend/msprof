cmake_minimum_required(VERSION 3.14.1)
project(analysis_llt)
add_definitions(-DMSPORF_LLT)
set(CMAKE_SKIP_RPATH TRUE)
set(TOP_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../../)

set(CMAKE_MODULE_PATH
    ${TOP_DIR}/cmake/modules
    ${TOP_DIR}/test/cmake/modules
)
include(${TOP_DIR}/test/cmake/depend.cmake)
set(BOOST_INCLUDE_DIRS "" CACHE PATH "Boost include directory")

find_package(gtest)
find_package(mockcpp)

file(GLOB_RECURSE SECUREC_SOURCES
    ${TOP_DIR}/platform/securec/src/*.c
)

add_library(securec STATIC ${SECUREC_SOURCES})

# common include
include_directories(
    ${TOP_DIR}/test/msprof_cpp/analysis_ut/infrastructure/common_stub/ # 写最前面
    ${TOP_DIR}/
    ${TOP_DIR}/opensource/json/include
    ${TOP_DIR}/opensource/rapidjson/include
    ${TOP_DIR}/platform/securec/include
    ${GTEST_INCLUDE_DIR}
    ${MOCKCPP_INCLUDE_DIR}
    ${BOOST_INCLUDE_DIRS}
)

# common compile option
add_compile_options(
    -g
    -pipe
    -Wall
    -std=c++11
    -fno-access-control
    -Wfloat-equal
    -Wextra
    -D_GLIBCXX_USE_CXX11_ABI=0
    -fprofile-arcs
    -ftest-coverage
)

# common link options
add_link_options(
    -lgcov
    --coverage
)

# common link library
link_libraries(
    ${GTEST_STATIC_LIBRARY}
    ${MOCKCPP_STATIC_LIBRARY}
)


# --- 共享 OBJECT 库：公共 include + 按目录/按文件的对象库 ---
find_package(Python REQUIRED COMPONENTS Development)
include_directories(
    ${TOP_DIR}/platform/securec/include
    ${TOP_DIR}/analysis/csrc
    ${TOP_DIR}/test/msprof_cpp/analysis_ut/infrastructure/dump_tools
    ${TOP_DIR}/test/msprof_cpp/analysis_ut/infrastructure/dump_tools/csv_tool
    ${TOP_DIR}/test/msprof_cpp/analysis_ut/infrastructure/process_control
    ${TOP_DIR}/test/msprof_cpp/analysis_ut/domain/services
    ${Python_INCLUDE_DIRS}
)
file(GLOB utobj_analysis_csrc_application_SRCS "${TOP_DIR}/analysis/csrc/application/*.cpp")
add_library(utobj_analysis_csrc_application OBJECT ${utobj_analysis_csrc_application_SRCS})
file(GLOB utobj_analysis_csrc_application_credential_SRCS "${TOP_DIR}/analysis/csrc/application/credential/*.cpp")
add_library(utobj_analysis_csrc_application_credential OBJECT ${utobj_analysis_csrc_application_credential_SRCS})
file(GLOB utobj_analysis_csrc_application_database_SRCS "${TOP_DIR}/analysis/csrc/application/database/*.cpp")
add_library(utobj_analysis_csrc_application_database OBJECT ${utobj_analysis_csrc_application_database_SRCS})
file(GLOB utobj_analysis_csrc_application_pipeline_SRCS "${TOP_DIR}/analysis/csrc/application/pipeline/*.cpp")
add_library(utobj_analysis_csrc_application_pipeline OBJECT ${utobj_analysis_csrc_application_pipeline_SRCS})
file(GLOB utobj_analysis_csrc_application_summary_SRCS "${TOP_DIR}/analysis/csrc/application/summary/*.cpp")
add_library(utobj_analysis_csrc_application_summary OBJECT ${utobj_analysis_csrc_application_summary_SRCS})
file(GLOB utobj_analysis_csrc_application_timeline_SRCS "${TOP_DIR}/analysis/csrc/application/timeline/*.cpp")
add_library(utobj_analysis_csrc_application_timeline OBJECT ${utobj_analysis_csrc_application_timeline_SRCS})
file(GLOB utobj_analysis_csrc_domain_data_process_SRCS "${TOP_DIR}/analysis/csrc/domain/data_process/*.cpp")
add_library(utobj_analysis_csrc_domain_data_process OBJECT ${utobj_analysis_csrc_domain_data_process_SRCS})
file(GLOB utobj_analysis_csrc_domain_data_process_ai_task_SRCS "${TOP_DIR}/analysis/csrc/domain/data_process/ai_task/*.cpp")
add_library(utobj_analysis_csrc_domain_data_process_ai_task OBJECT ${utobj_analysis_csrc_domain_data_process_ai_task_SRCS})
file(GLOB utobj_analysis_csrc_domain_data_process_system_SRCS "${TOP_DIR}/analysis/csrc/domain/data_process/system/*.cpp")
add_library(utobj_analysis_csrc_domain_data_process_system OBJECT ${utobj_analysis_csrc_domain_data_process_system_SRCS})
file(GLOB utobj_analysis_csrc_domain_entities_hal_SRCS "${TOP_DIR}/analysis/csrc/domain/entities/hal/*.cpp")
add_library(utobj_analysis_csrc_domain_entities_hal OBJECT ${utobj_analysis_csrc_domain_entities_hal_SRCS})
file(GLOB utobj_analysis_csrc_domain_entities_json_trace_SRCS "${TOP_DIR}/analysis/csrc/domain/entities/json_trace/*.cpp")
add_library(utobj_analysis_csrc_domain_entities_json_trace OBJECT ${utobj_analysis_csrc_domain_entities_json_trace_SRCS})
file(GLOB utobj_analysis_csrc_domain_entities_metric_SRCS "${TOP_DIR}/analysis/csrc/domain/entities/metric/*.cpp")
add_library(utobj_analysis_csrc_domain_entities_metric OBJECT ${utobj_analysis_csrc_domain_entities_metric_SRCS})
file(GLOB utobj_analysis_csrc_domain_entities_tree_SRCS "${TOP_DIR}/analysis/csrc/domain/entities/tree/*.cpp")
add_library(utobj_analysis_csrc_domain_entities_tree OBJECT ${utobj_analysis_csrc_domain_entities_tree_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_adapter_SRCS "${TOP_DIR}/analysis/csrc/domain/services/adapter/*.cpp")
add_library(utobj_analysis_csrc_domain_services_adapter OBJECT ${utobj_analysis_csrc_domain_services_adapter_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_association_SRCS "${TOP_DIR}/analysis/csrc/domain/services/association/*.cpp")
add_library(utobj_analysis_csrc_domain_services_association OBJECT ${utobj_analysis_csrc_domain_services_association_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_association_calculator_SRCS "${TOP_DIR}/analysis/csrc/domain/services/association/calculator/*.cpp")
add_library(utobj_analysis_csrc_domain_services_association_calculator OBJECT ${utobj_analysis_csrc_domain_services_association_calculator_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_association_calculator_hccl_SRCS "${TOP_DIR}/analysis/csrc/domain/services/association/calculator/hccl/*.cpp")
add_library(utobj_analysis_csrc_domain_services_association_calculator_hccl OBJECT ${utobj_analysis_csrc_domain_services_association_calculator_hccl_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_association_calculator_metric_SRCS "${TOP_DIR}/analysis/csrc/domain/services/association/calculator/metric/*.cpp")
add_library(utobj_analysis_csrc_domain_services_association_calculator_metric OBJECT ${utobj_analysis_csrc_domain_services_association_calculator_metric_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_association_cann_SRCS "${TOP_DIR}/analysis/csrc/domain/services/association/cann/*.cpp")
add_library(utobj_analysis_csrc_domain_services_association_cann OBJECT ${utobj_analysis_csrc_domain_services_association_cann_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_calculator_l2_cache_SRCS "${TOP_DIR}/analysis/csrc/domain/services/calculator/l2_cache/*.cpp")
add_library(utobj_analysis_csrc_domain_services_calculator_l2_cache OBJECT ${utobj_analysis_csrc_domain_services_calculator_l2_cache_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_device_context_SRCS "${TOP_DIR}/analysis/csrc/domain/services/device_context/*.cpp")
add_library(utobj_analysis_csrc_domain_services_device_context OBJECT ${utobj_analysis_csrc_domain_services_device_context_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_environment_SRCS "${TOP_DIR}/analysis/csrc/domain/services/environment/*.cpp")
add_library(utobj_analysis_csrc_domain_services_environment OBJECT ${utobj_analysis_csrc_domain_services_environment_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_host_worker_SRCS "${TOP_DIR}/analysis/csrc/domain/services/host_worker/*.cpp")
add_library(utobj_analysis_csrc_domain_services_host_worker OBJECT ${utobj_analysis_csrc_domain_services_host_worker_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_init_SRCS "${TOP_DIR}/analysis/csrc/domain/services/init/*.cpp")
add_library(utobj_analysis_csrc_domain_services_init OBJECT ${utobj_analysis_csrc_domain_services_init_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_l2_cache_SRCS "${TOP_DIR}/analysis/csrc/domain/services/l2_cache/*.cpp")
add_library(utobj_analysis_csrc_domain_services_l2_cache OBJECT ${utobj_analysis_csrc_domain_services_l2_cache_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_modeling_SRCS "${TOP_DIR}/analysis/csrc/domain/services/modeling/*.cpp")
add_library(utobj_analysis_csrc_domain_services_modeling OBJECT ${utobj_analysis_csrc_domain_services_modeling_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_modeling_batch_id_SRCS "${TOP_DIR}/analysis/csrc/domain/services/modeling/batch_id/*.cpp")
add_library(utobj_analysis_csrc_domain_services_modeling_batch_id OBJECT ${utobj_analysis_csrc_domain_services_modeling_batch_id_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_modeling_step_trace_SRCS "${TOP_DIR}/analysis/csrc/domain/services/modeling/step_trace/*.cpp")
add_library(utobj_analysis_csrc_domain_services_modeling_step_trace OBJECT ${utobj_analysis_csrc_domain_services_modeling_step_trace_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser OBJECT ${utobj_analysis_csrc_domain_services_parser_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_ccu_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/ccu/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_ccu OBJECT ${utobj_analysis_csrc_domain_services_parser_ccu_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_aicpu_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/aicpu/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_aicpu OBJECT ${utobj_analysis_csrc_domain_services_parser_aicpu_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_freq_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/freq/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_freq OBJECT ${utobj_analysis_csrc_domain_services_parser_freq_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_ftrace_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/ftrace/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_ftrace OBJECT ${utobj_analysis_csrc_domain_services_parser_ftrace_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_hbm_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/hbm/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_hbm OBJECT ${utobj_analysis_csrc_domain_services_parser_hbm_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_ddr_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/ddr/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_ddr OBJECT ${utobj_analysis_csrc_domain_services_parser_ddr_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_sys_io_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/sys_io/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_sys_io OBJECT ${utobj_analysis_csrc_domain_services_parser_sys_io_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_host_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/host/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_host OBJECT ${utobj_analysis_csrc_domain_services_parser_host_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_host_cann_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/host/cann/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_host_cann OBJECT ${utobj_analysis_csrc_domain_services_parser_host_cann_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_host_system_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/host/system/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_host_system OBJECT ${utobj_analysis_csrc_domain_services_parser_host_system_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_dvpp_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/dvpp/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_dvpp OBJECT ${utobj_analysis_csrc_domain_services_parser_dvpp_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_l2_cache_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/l2_cache/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_l2_cache OBJECT ${utobj_analysis_csrc_domain_services_parser_l2_cache_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_llc_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/llc/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_llc OBJECT ${utobj_analysis_csrc_domain_services_parser_llc_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_log_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/log/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_log OBJECT ${utobj_analysis_csrc_domain_services_parser_log_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_netdev_stats_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/netdev_stats/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_netdev_stats OBJECT ${utobj_analysis_csrc_domain_services_parser_netdev_stats_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_npu_mem_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/npu_mem/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_npu_mem OBJECT ${utobj_analysis_csrc_domain_services_parser_npu_mem_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_npu_module_mem_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/npu_module_mem/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_npu_module_mem OBJECT ${utobj_analysis_csrc_domain_services_parser_npu_module_mem_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_parser_item_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/parser_item/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_parser_item OBJECT ${utobj_analysis_csrc_domain_services_parser_parser_item_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_pcie_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/pcie/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_pcie OBJECT ${utobj_analysis_csrc_domain_services_parser_pcie_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_pmu_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/pmu/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_pmu OBJECT ${utobj_analysis_csrc_domain_services_parser_pmu_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_qos_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/qos/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_qos OBJECT ${utobj_analysis_csrc_domain_services_parser_qos_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_track_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/track/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_track OBJECT ${utobj_analysis_csrc_domain_services_parser_track_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_parser_ub_SRCS "${TOP_DIR}/analysis/csrc/domain/services/parser/ub/*.cpp")
add_library(utobj_analysis_csrc_domain_services_parser_ub OBJECT ${utobj_analysis_csrc_domain_services_parser_ub_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_persistence_device_SRCS "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/*.cpp")
add_library(utobj_analysis_csrc_domain_services_persistence_device OBJECT ${utobj_analysis_csrc_domain_services_persistence_device_SRCS})
file(GLOB utobj_analysis_csrc_domain_services_persistence_host_SRCS "${TOP_DIR}/analysis/csrc/domain/services/persistence/host/*.cpp")
add_library(utobj_analysis_csrc_domain_services_persistence_host OBJECT ${utobj_analysis_csrc_domain_services_persistence_host_SRCS})
file(GLOB utobj_analysis_csrc_infrastructure_data_inventory_SRCS "${TOP_DIR}/analysis/csrc/infrastructure/data_inventory/*.cpp")
add_library(utobj_analysis_csrc_infrastructure_data_inventory OBJECT ${utobj_analysis_csrc_infrastructure_data_inventory_SRCS})
file(GLOB utobj_analysis_csrc_infrastructure_db_SRCS "${TOP_DIR}/analysis/csrc/infrastructure/db/*.cpp")
add_library(utobj_analysis_csrc_infrastructure_db OBJECT ${utobj_analysis_csrc_infrastructure_db_SRCS})
file(GLOB utobj_analysis_csrc_infrastructure_dfx_SRCS "${TOP_DIR}/analysis/csrc/infrastructure/dfx/*.cpp")
add_library(utobj_analysis_csrc_infrastructure_dfx OBJECT ${utobj_analysis_csrc_infrastructure_dfx_SRCS})
file(GLOB utobj_analysis_csrc_infrastructure_dump_tools_SRCS "${TOP_DIR}/analysis/csrc/infrastructure/dump_tools/*.cpp")
add_library(utobj_analysis_csrc_infrastructure_dump_tools OBJECT ${utobj_analysis_csrc_infrastructure_dump_tools_SRCS})
file(GLOB utobj_analysis_csrc_infrastructure_dump_tools_csv_tool_SRCS "${TOP_DIR}/analysis/csrc/infrastructure/dump_tools/csv_tool/*.cpp")
add_library(utobj_analysis_csrc_infrastructure_dump_tools_csv_tool OBJECT ${utobj_analysis_csrc_infrastructure_dump_tools_csv_tool_SRCS})
file(GLOB utobj_analysis_csrc_infrastructure_dump_tools_json_tool_SRCS "${TOP_DIR}/analysis/csrc/infrastructure/dump_tools/json_tool/*.cpp")
add_library(utobj_analysis_csrc_infrastructure_dump_tools_json_tool OBJECT ${utobj_analysis_csrc_infrastructure_dump_tools_json_tool_SRCS})
file(GLOB utobj_analysis_csrc_infrastructure_process_SRCS "${TOP_DIR}/analysis/csrc/infrastructure/process/*.cpp")
add_library(utobj_analysis_csrc_infrastructure_process OBJECT ${utobj_analysis_csrc_infrastructure_process_SRCS})
file(GLOB utobj_analysis_csrc_infrastructure_utils_SRCS "${TOP_DIR}/analysis/csrc/infrastructure/utils/*.cpp")
add_library(utobj_analysis_csrc_infrastructure_utils OBJECT ${utobj_analysis_csrc_infrastructure_utils_SRCS})
file(GLOB utobj_analysis_csrc_interface_py_interface_SRCS "${TOP_DIR}/analysis/csrc/interface/py_interface/*.cpp")
add_library(utobj_analysis_csrc_interface_py_interface OBJECT ${utobj_analysis_csrc_interface_py_interface_SRCS})
file(GLOB utobj_test_msprof_cpp_analysis_ut_stubs_dfx_SRCS "${TOP_DIR}/test/msprof_cpp/analysis_ut/stubs/dfx/*.cpp")
add_library(utobj_test_msprof_cpp_analysis_ut_stubs_dfx OBJECT ${utobj_test_msprof_cpp_analysis_ut_stubs_dfx_SRCS})
add_library(utfile_analysis_csrc_domain_services_device_context_cpu_info_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/device_context/cpu_info.cpp")
add_library(utfile_analysis_csrc_domain_services_device_context_device_context_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/device_context/device_context.cpp")
add_library(utfile_analysis_csrc_domain_services_device_context_device_info_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/device_context/device_info.cpp")
add_library(utfile_analysis_csrc_domain_services_device_context_load_start_log_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/device_context/load_start_log.cpp")
add_library(utfile_analysis_csrc_domain_services_device_context_sample_info_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/device_context/sample_info.cpp")
add_library(utfile_analysis_csrc_domain_services_device_context_single_device_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/device_context/single_device.cpp")
add_library(utfile_analysis_csrc_domain_services_device_context_start_info_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/device_context/start_info.cpp")
add_library(utfile_analysis_csrc_domain_services_parser_log_stars_soc_profile_parser_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/parser/log/stars_soc_profile_parser.cpp")
add_library(utfile_analysis_csrc_domain_services_parser_parser_item_low_power_parser_item_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/parser/parser_item/low_power_parser_item.cpp")
add_library(utfile_analysis_csrc_domain_services_parser_parser_item_dvpp_parser_item_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/parser/parser_item/dvpp_parser_item.cpp")
add_library(utfile_analysis_csrc_domain_services_parser_parser_item_factory_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/parser/parser_item_factory.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_ccu_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/ccu_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_freq_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/freq_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_hbm_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/hbm_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_ddr_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/ddr_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_fusion_task_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/fusion_task_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_sys_io_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/sys_io_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_l2_cache_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/l2_cache_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_lpm_info_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/lpm_info_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_netdev_stats_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/netdev_stats_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_npu_mem_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/npu_mem_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_npu_module_mem_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/npu_module_mem_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_persistence_utils_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/persistence_utils.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_qos_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/qos_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_soc_pmu_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/soc_pmu_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_device_ub_persistence_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/device/ub_persistence.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_host_dpu_hccl_track_dumper_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/host/dpu_hccl_track_dumper.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_host_ge_logic_stream_dumper_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/host/ge_logic_stream_dumper.cpp")
add_library(utfile_analysis_csrc_domain_services_persistence_host_number_mapping_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/persistence/host/number_mapping.cpp")
add_library(utfile_analysis_csrc_infrastructure_process_topo_graph_cpp OBJECT "${TOP_DIR}/analysis/csrc/infrastructure/process/topo_graph.cpp")
add_library(utfile_analysis_csrc_domain_services_device_context_load_host_data_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/device_context/load_host_data.cpp")
add_library(utfile_analysis_csrc_domain_services_modeling_npu_op_mem_calculator_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/modeling/npu_op_mem_calculator.cpp")
add_library(utfile_analysis_csrc_domain_services_device_topology_register_cpp OBJECT "${TOP_DIR}/analysis/csrc/domain/services/device_topology_register.cpp")
# --- 共享 OBJECT 库定义结束 ---

function(run_test test_case)
    include_directories(${TOP_DIR}/)

    target_compile_options(${test_case} PRIVATE
        -g
        -pipe
        -Wall
        -std=c++11
        -fno-access-control
        -Wfloat-equal
        -Wextra
        -D_GLIBCXX_USE_CXX11_ABI=0
        -fprofile-arcs
        -ftest-coverage
    )

    target_link_options(${test_case} PRIVATE
        -lgcov
        --coverage
    )

    target_link_libraries(${test_case} PRIVATE
        ${GTEST_STATIC_LIBRARY}
        ${MOCKCPP_STATIC_LIBRARY}
        pthread
        dl
        securec
    )

    set_target_properties(${test_case}
        PROPERTIES
        OUTPUT_NAME ${test_case}
        LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    )

    run_llt_test(
        TARGET ${test_case}
        TASK_NUM 1
    )
endfunction()

add_subdirectory(py_interface)
add_subdirectory(viewer)
add_subdirectory(infrastructure)
add_subdirectory(domain)
add_subdirectory(application)
