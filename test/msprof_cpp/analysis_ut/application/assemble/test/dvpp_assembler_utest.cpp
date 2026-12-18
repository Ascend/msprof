/* -------------------------------------------------------------------------
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This file is part of the MindStudio project.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *    http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------*/

#include <memory>
#include <string>
#include <vector>

#include "analysis/csrc/application/timeline/dvpp_assembler.h"
#include "analysis/csrc/domain/entities/hal/include/hal_dvpp_data.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "gtest/gtest.h"

using namespace Analysis;
using namespace Analysis::Application;
using namespace Analysis::Domain;
using namespace Analysis::Infra;

namespace
{
std::shared_ptr<std::vector<HalDvppData>> MakeSamples()
{
    auto samples = std::make_shared<std::vector<HalDvppData>>();
    for (int index = 0; index < 2; ++index)
    {
        HalDvppData item;
        item.dvppId = "0";
        item.engineType = std::to_string(index);
        item.engineId = "0";
        item.timestamp = 1.0 + index;
        item.allFrame = 3.0;
        item.allUtilization = "45.3%";
        samples->emplace_back(item);
    }
    return samples;
}
}  // namespace

TEST(DvppAssemblerUTest, ShouldAssembleCounterEventsFromInventory)
{
    DataInventory::GetInstance().Reset();
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    ASSERT_TRUE(inventory.Inject(MakeSamples()));
    DvppAssembler assembler;
    EXPECT_EQ(assembler.AssembleData(""), ASSEMBLE_SUCCESS);
}

TEST(DvppAssemblerUTest, ShouldReturnDataNotExistWhenInventoryIsEmpty)
{
    DataInventory::GetInstance().Reset();
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    DvppAssembler assembler;
    EXPECT_EQ(assembler.AssembleData(""), DATA_NOT_EXIST);
}
