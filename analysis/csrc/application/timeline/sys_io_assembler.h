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

#ifndef ANALYSIS_APPLICATION_SYS_IO_ASSEMBLER_H
#define ANALYSIS_APPLICATION_SYS_IO_ASSEMBLER_H

#include <memory>
#include <vector>

#include "analysis/csrc/application/timeline/json_assembler.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/sys_io_data.h"

namespace Analysis
{
namespace Application
{
class SysIOAssembler : public JsonAssembler
{
   public:
    SysIOAssembler(const std::string &processorName);

   protected:
    virtual std::shared_ptr<const std::vector<SysIOReceiveSendData>> GetReceiveSendData() = 0;

   private:
    uint8_t AssembleData(const std::string &profPath) override;

   private:
};

// 处理NIC数据
class NicAssembler : public SysIOAssembler
{
   public:
    NicAssembler();

   private:
    std::shared_ptr<const std::vector<SysIOReceiveSendData>> GetReceiveSendData() override;
};

// 处理RoCE数据
class RoCEAssembler : public SysIOAssembler
{
   public:
    RoCEAssembler();

   private:
    std::shared_ptr<const std::vector<SysIOReceiveSendData>> GetReceiveSendData() override;
};
}  // namespace Application
}  // namespace Analysis
#endif  // ANALYSIS_APPLICATION_SYS_IO_ASSEMBLER_H
