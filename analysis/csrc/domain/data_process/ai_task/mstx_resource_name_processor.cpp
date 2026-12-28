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

#include "analysis/csrc/domain/data_process/ai_task/mstx_resource_name_processor.h"

#include <algorithm>

#include "analysis/csrc/domain/data_process/ai_task/hash_init_processor.h"
#include "analysis/csrc/domain/entities/hal/include/hal_host_runtime.h"
#include "analysis/csrc/domain/services/environment/context.h"
#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/utils/file.h"

namespace Analysis
{
namespace Domain
{
namespace
{
constexpr int OS_THREAD = 1;
const std::map<int, std::string> MARK_TYPES{{2, "Device"}, {4, "Event"}, {5, "Category"}, {7, "Context"}};
using NameRow = std::tuple<int64_t, uint32_t, int, std::string, std::string, std::string, uint64_t, int64_t, int64_t>;

void AddResourceName(NameRow &row, uint32_t hostPid, MstxResourceNameData &names)
{
    int64_t pid, deviceId, streamId;
    int resourceType;
    uint32_t callerTid;
    uint64_t timestamp;
    std::string identifier, domainHash, name;
    std::tie(pid, callerTid, resourceType, identifier, domainHash, name, timestamp, deviceId, streamId) =
        std::move(row);
    if (pid <= 0 || pid > UINT32_MAX || name.empty())
    {
        return;
    }
    const auto mark = MARK_TYPES.find(resourceType);
    if (mark != MARK_TYPES.end())
    {
        // Naming timestamps already use absolute nanoseconds. Ordinary TX uses a different clock.
        names.AddMark({static_cast<uint32_t>(pid), callerTid, timestamp, mark->second, std::move(identifier),
                       std::move(domainHash), std::move(name)});
    }
    else if (resourceType == OS_THREAD)
    {
        uint32_t tid = 0;
        if (pid == hostPid && Utils::StrToU32(tid, identifier) == ANALYSIS_OK)
        {
            names.AddThreadName(hostPid, tid, std::move(name));
        }
    }
    else if (resourceType == MSTX_STREAM_RESOURCE && deviceId >= 0 && deviceId <= UINT16_MAX && streamId >= 0 &&
             streamId <= UINT32_MAX)
    {
        names.AddStreamName(static_cast<uint32_t>(pid), static_cast<uint16_t>(deviceId),
                            static_cast<uint32_t>(streamId), std::move(identifier), std::move(name));
    }
}

// Match the SQL filter and stable order by timestamp and insertion order.
void LoadResourceNames(const std::vector<MstxResourceRow> &samples, std::vector<NameRow> &rows)
{
    std::vector<const MstxResourceRow *> ordered;
    ordered.reserve(samples.size());
    for (const auto &sample : samples)
    {
        const auto type = sample.resourceType;
        if ((sample.identifierKind == 0 && (type == OS_THREAD || type == 2 || type == 5)) ||
            (sample.identifierKind == 1 && (type == MSTX_STREAM_RESOURCE || type == 4 || type == 7)))
        {
            ordered.push_back(&sample);
        }
    }
    std::stable_sort(ordered.begin(), ordered.end(), [](const MstxResourceRow *left, const MstxResourceRow *right)
                     { return left->timestamp < right->timestamp; });
    rows.reserve(ordered.size());
    for (const auto *sample : ordered)
    {
        rows.emplace_back(sample->pid, sample->tid, sample->resourceType, sample->resourceId, sample->domainHash,
                          sample->name, sample->timestamp, sample->deviceId, sample->streamId);
    }
}
}  // namespace

MstxResourceNameProcessor::MstxResourceNameProcessor(const std::string &profPath) : DataProcessor(profPath) {}

bool MstxResourceNameProcessor::Process()
{
    DataInventory &dataInventory = DataInventory::GetInstance();

    std::vector<NameRow> rows;
    const auto samples = dataInventory.GetHostPtr<MsprofTxHostRows>();
    if (samples)
    {
        LoadResourceNames(samples->resources, rows);
    }
    else
    {
        DBInfo db("msproftx.db", "MstxResourceName");
        auto dbPath = Utils::File::PathJoin({profPath_, Common::HOST, Common::SQLITE, db.dbName});
        if (!db.ConstructDBRunner(dbPath))
        {
            return false;
        }
        const auto status = CheckPathAndTable(dbPath, db, false);
        if (status != CHECK_SUCCESS)
        {
            if (status != NOT_EXIST)
            {
                // Naming data is optional: an unreadable file must not remove the reports that only read the names.
                WARN("SKIP MSTX resource names, can't read the db, the path is %.", dbPath);
            }
            return true;
        }

        // Preserve zero IDs and resolve simultaneous renames in insertion order.
        const std::string sql =
            "SELECT pid, tid, resource_type, resource_id, domain_hash, name, timestamp, "
            "COALESCE(device_id, -1), COALESCE(stream_id, -1) FROM " +
            db.tableName +
            " WHERE (resource_type IN (1, 2, 5) AND identifier_kind = 0)"
            " OR (resource_type IN (3, 4, 7) AND identifier_kind = 1) ORDER BY timestamp, rowid";
        if (!db.dbRunner->QueryData(sql, rows))
        {
            WARN("SKIP MSTX resource names, query failed, db path is %.", dbPath);
            return true;
        }
    }
    if (rows.empty())
    {
        return true;
    }
    std::shared_ptr<MstxResourceNameData> names;
    MAKE_SHARED_RETURN_VALUE(names, MstxResourceNameData, false,
                             dataInventory.GetPtr<StreamMap>(Analysis::Common::HOST_ID));
    const auto hostPid = Environment::Context::GetInstance().GetPidFromInfoJson(Common::HOST_ID, profPath_);
    for (auto &row : rows)
    {
        AddResourceName(row, hostPid, *names);
    }
    return names->Empty() || dataInventory.Inject(std::move(names));
}
}  // namespace Domain
}  // namespace Analysis
