// -----------------------------------------------------------------------------------------------------------
// Copyright (c) 2026 Huawei Technologies Co., Ltd.
// This program is free software, you can redistribute it and/or modify it under the terms and conditions of
// CANN Open Software License Agreement Version 2.0 (the "License").
// Please refer to the License for details. You may not use this file except in compliance with the License.
// THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
// INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
// See LICENSE in the root of the software repository for the full text of the License.
// -----------------------------------------------------------------------------------------------------------

#include "test_common.h"

#include <filesystem>
#include <fstream>
#include <string>

#include "topo/probe_config.h"

namespace {
class TempJson {
public:
    explicit TempJson(const json &value)
    {
        static int sequence = 0;
        path_ = std::filesystem::temp_directory_path() / ("disp_probe_t1_" + std::to_string(++sequence) + ".json");
        std::ofstream(path_) << value.dump(2);
    }

    ~TempJson()
    {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }

    std::string path() const
    {
        return path_.string();
    }

private:
    std::filesystem::path path_;
};

json valid_config()
{
    return {{"probe_scope", {{"10.0.0.1", json::array({0, "1"})}}}, {"probe_topo", {{"tracert", json::object()}}},
        {"probe_controller", {{"pingpong", json::object()}}}};
}
} // namespace

int main()
{
    {
        TempJson file(valid_config());
        const auto config = load_probe_runtime_config(file.path());
        EXPECT_TRUE(config.enabled);
        EXPECT_EQ(config.probe_topo_tracert.sport_begin, 49152);
        EXPECT_EQ(config.probe_topo_tracert.sport_count, 1);
        EXPECT_EQ(config.probe_controller_pingpong.times, 50);
        EXPECT_EQ(config.probe_controller_pingpong.turns, 1000);
        EXPECT_EQ(config.probe_controller_pingpong.payload_len, 12);
        EXPECT_EQ(config.probe_controller_pingpong.interval_ms, 1);
        EXPECT_EQ(config.probe_topo_tracert.scope.at("10.0.0.1").at(0), "0");
        EXPECT_EQ(config.probe_topo_tracert.scope.at("10.0.0.1").at(1), "1");
    }
    {
        json legacy = {{"control_topo", json::array({"0", "1"})}};
        TempJson file(legacy);
        EXPECT_FALSE(load_probe_runtime_config(file.path()).enabled);
    }
    {
        auto value = valid_config();
        value["probe_scope"]["10.0.0.1"] = json::array({"0", "0"});
        TempJson file(value);
        EXPECT_THROW(load_probe_runtime_config(file.path()));
    }
    {
        auto value = valid_config();
        value["probe_scope"]["10.0.0.1"] = json::array({"0-7"});
        TempJson file(value);
        EXPECT_THROW(load_probe_runtime_config(file.path()));
    }
    {
        auto value = valid_config();
        value["probe_topo"]["tracert"]["output_subdir"] = "../escape";
        TempJson file(value);
        EXPECT_THROW(load_probe_runtime_config(file.path()));
    }
    {
        auto value = valid_config();
        value.erase("probe_controller");
        TempJson file(value);
        EXPECT_THROW(load_probe_runtime_config(file.path()));
    }
    {
        auto value = valid_config();
        value["probe_controller"]["pingpong"]["times"] = 0;
        TempJson file(value);
        EXPECT_THROW(load_probe_runtime_config(file.path()));
    }
    {
        auto value = valid_config();
        value["probe_controller"]["pingpong"]["payload_len"] = 1024;
        TempJson file(value);
        EXPECT_EQ(load_probe_runtime_config(file.path()).probe_controller_pingpong.payload_len, 1024);
    }
    {
        auto value = valid_config();
        value["probe_controller"]["pingpong"]["payload_len"] = 0;
        TempJson file(value);
        EXPECT_THROW(load_probe_runtime_config(file.path()));
    }
    {
        auto value = valid_config();
        value["probe_controller"]["pingpong"]["payload_len"] = 1501;
        TempJson file(value);
        EXPECT_THROW(load_probe_runtime_config(file.path()));
    }
    {
        auto value = valid_config();
        value["probe_controller"]["pingpong"]["interval_ms"] = 20;
        TempJson file(value);
        EXPECT_EQ(load_probe_runtime_config(file.path()).probe_controller_pingpong.interval_ms, 20);
    }
    {
        auto value = valid_config();
        value["probe_controller"]["pingpong"]["interval_ms"] = 0;
        TempJson file(value);
        EXPECT_THROW(load_probe_runtime_config(file.path()));
    }

    return test::finish("T1 configuration parsing");
}
