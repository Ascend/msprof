/* -------------------------------------------------------------------------
 * This file is part of the MindStudio project.
 * Copyright (c) 2026 Huawei Technologies Co.,Ltd.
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

#ifndef ANALYSIS_DOMAIN_SERVICES_PERSISTENCE_HOST_CCU_ADD_INFO_DB_DUMPER_H
#define ANALYSIS_DOMAIN_SERVICES_PERSISTENCE_HOST_CCU_ADD_INFO_DB_DUMPER_H

#include <string>
#include <utility>

#include "analysis/csrc/domain/services/parser/host/cann/ccu_add_info_parser.h"

namespace Analysis
{
namespace Domain
{

class CCUAddInfoDBDumper final
{
   public:
    // publishInventory 为是否把落库行同步发布到数据中心（false：仅解析不分析、单测等场景不发布）；
    // host 侧 CCU 附加信息整个 profile 只有一份，发布键固定为 Common::HOST_ID。
    explicit CCUAddInfoDBDumper(std::string hostPath, bool publishInventory = false)
        : hostPath_(std::move(hostPath)), publishInventory_(publishInventory)
    {
    }

    bool DumpData(const Host::Cann::CCUInfoData& data) const;

   private:
    std::string hostPath_;
    bool publishInventory_ = false;
};

}  // namespace Domain
}  // namespace Analysis

#endif  // ANALYSIS_DOMAIN_SERVICES_PERSISTENCE_HOST_CCU_ADD_INFO_DB_DUMPER_H
