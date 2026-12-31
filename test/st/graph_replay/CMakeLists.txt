# -------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This file is part of the MindStudio project.
#
# MindStudio is licensed under Mulan PSL v2.
# You can use this software according to the terms and conditions of the Mulan PSL v2.
# You may obtain a copy of Mulan PSL v2 at:
#
#    http://license.coscl.org.cn/MulanPSL2
#
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
# EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
# MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
# See the Mulan PSL v2 for more details.
# -------------------------------------------------------------------------

cmake_minimum_required(VERSION 3.16)
project(graph_replay LANGUAGES CXX)

set(ASCEND_CANN_PACKAGE_PATH "$ENV{ASCEND_HOME_PATH}")
set(ASCENDC_CMAKE "${ASCEND_CANN_PACKAGE_PATH}/compiler/tikcpp/ascendc_kernel_cmake/ascendc.cmake")
if(NOT ASCEND_CANN_PACKAGE_PATH OR NOT EXISTS "${ASCENDC_CMAKE}")
    message(FATAL_ERROR "Check ASCEND_HOME_PATH and the AscendC toolkit. Missing ${ASCENDC_CMAKE}")
endif()
set(DEFAULT_SOC "$ENV{SOC_VERSION}")
if(NOT DEFAULT_SOC)
    set(DEFAULT_SOC "Ascend910B3")
endif()
set(SOC_VERSION "${DEFAULT_SOC}" CACHE STRING "Target Ascend SoC")
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Build type" FORCE)
endif()
set(RUN_MODE "npu")
set(CMAKE_INSTALL_PREFIX "${CMAKE_BINARY_DIR}/out")
include("${ASCENDC_CMAKE}")
ascendc_fatbin_library(blocking_kernel "${CMAKE_CURRENT_SOURCE_DIR}/blocking_kernel.cpp")

add_executable(demo graph_replay.cpp)
target_compile_features(demo PRIVATE cxx_std_17)
target_compile_definitions(demo PRIVATE _GLIBCXX_USE_CXX11_ABI=0)
target_include_directories(demo PRIVATE "${ASCEND_CANN_PACKAGE_PATH}/include")
target_link_directories(demo PRIVATE "${ASCEND_CANN_PACKAGE_PATH}/lib64")
target_link_libraries(demo PRIVATE acl_rt runtime pthread)
add_dependencies(demo blocking_kernel_fatbin_obj)
