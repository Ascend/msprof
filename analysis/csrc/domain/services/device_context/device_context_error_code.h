/* -------------------------------------------------------------------------
 * This file is part of the MindStudio project.
 * Copyright (c) 2025 Huawei Technologies Co.,Ltd.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *          http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#ifndef ANALYSIS_DOMAIN_SERVICES_DEVICE_CONTEXT_ERROR_CODE_H
#define ANALYSIS_DOMAIN_SERVICES_DEVICE_CONTEXT_ERROR_CODE_H

#include "analysis/csrc/infrastructure/dfx/error_code.h"

namespace Analysis
{
constexpr uint32_t DEVICE_CONTEXT_OPEN_DIR_ERROR = ERROR_NO(SERVICE_ID_CONTEXT, 0, 0x1);
}
#endif  // ANALYSIS_DOMAIN_SERVICES_DEVICE_CONTEXT_ERROR_CODE_H
