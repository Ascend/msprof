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
#include <vector>

#include "analysis/csrc/domain/data_process/system/dvpp_processor.h"
#include "analysis/csrc/domain/entities/viewer_data/system/include/dvpp_data.h"
#include "analysis/csrc/infrastructure/data_inventory/include/data_inventory.h"
#include "gtest/gtest.h"

using namespace Analysis;
using namespace Analysis::Domain;
using namespace Analysis::Infra;

TEST(DvppProcessorUTest, ShouldProduceNothingWhenProfilePathIsEmpty)
{
    DataInventory::GetInstance().Reset();
    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    DvppProcessor processor("");
    EXPECT_TRUE(processor.Process());
    EXPECT_EQ(inventory.GetPtr<std::vector<DvppReportData>>(), nullptr);
}

TEST(DvppProcessorUTest, ShouldProduceNothingWhenDeviceHasNoPeripheralDb)
{
    DataInventory::GetInstance().Reset();
    const std::string profPath = "./dvpp_processor_utest_prof";
    ASSERT_TRUE(Analysis::Utils::File::CreateDir(profPath));
    ASSERT_TRUE(Analysis::Utils::File::CreateDir(profPath + "/device_0"));

    DataInventory& inventory = DataInventory::GetInstance();
    inventory.Reset();
    DvppProcessor processor(profPath);
    EXPECT_TRUE(processor.Process());
    const auto output = inventory.GetPtr<std::vector<DvppReportData>>();
    EXPECT_TRUE(output == nullptr || output->empty());

    (void)Analysis::Utils::File::RemoveDir(profPath, 0);
}
