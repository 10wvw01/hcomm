/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef HCCL_TEAM_MGR_H
#define HCCL_TEAM_MGR_H

#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include "hcomm_team.h"
#include "hccl/hccl_res.h"
#include "coll_comm.h"

namespace hccl {
/**
 * @note 职责：进程级 team 管理器，统一维护：
 *       1) WorldTeam 与 SubTeam 的父子关系（world→sub 列表 / sub→world）；
 *       2) Team 粒度的 workspace 本地内存（HcommTeamCreate 返回大小后 hrtMalloc，待 channel 交换）；
 *       3) WorldTeam 与 Window 的 1:N 关系（worldTeam 存 window 列表），Team 与 Window 的 N:N 关系
 *          （ChannelsCreate 通过 FindWorldTeam 解析 worldTeam 的所有 window）。
 */
// 单个 window 的信息（归 worldTeam 所有，1:N）
struct WindowInfo {
    HcommWindowHandle handle{nullptr};        // 业务 window 句柄
    CommMem registeredLocalMem{};             // 注册时的 localMem，判重基准（子集复用）
    HcclMemHandle localMemHandle{nullptr};    // localMem 注册得到的句柄
    std::string localMemTag;                  // localMem 的 memTag（ChannelsCreate 远端 tag 匹配用）
};

struct TeamEntry {
    CollComm *collComm{nullptr};   // 反查通信域
    HcommTeamHandle worldTeam{nullptr}; // 父 world team；world team 自身为 nullptr
    void *workSpacePtr{nullptr};   // 本地 workspace 内存指针（hrtMalloc 申请）
    uint64_t workSpaceSize{0};     // workspace 内存大小
    // team 粒度 workspace 内存句柄（首次 WindowRegister 时注册一次）
    HcclMemHandle wsMemHandle{nullptr};
    std::string wsMemTag;
    // worldTeam 下注册的所有 window（1:N，仅 world team 条目填充）
    std::vector<WindowInfo> windows;
};

class HcclTeamMgr {
public:
    static HcclTeamMgr &GetInstance();

    // —— 创建/销毁 team 时调用 ——
    // 注册 world team：存 collComm + workspace。
    HcclResult RegisterWorldTeam(HcommTeamHandle worldTeam, CollComm *collComm, void *wsPtr, uint64_t wsSize);
    // 注册 sub team：校验 worldTeam 存在，建父子关系，存 workspace（collComm 取自 worldTeam 条目）。
    HcclResult RegisterSubTeam(HcommTeamHandle worldTeam, HcommTeamHandle subTeam, void *wsPtr, uint64_t wsSize);
    // 销毁 team：hrtFree workspace + erase 自身。memHandles 不注销。
    void UnregisterTeam(HcommTeamHandle team);

    // —— 查询 ——
    CollComm *FindCollComm(HcommTeamHandle team);
    // sub→world；world team 自身返回自身，未找到返回 nullptr。
    HcommTeamHandle FindWorldTeam(HcommTeamHandle team);

    // —— workspace ——
    void *GetWorkSpacePtr(HcommTeamHandle team);
    uint64_t GetWorkSpaceSize(HcommTeamHandle team);

    // —— team 粒度 workspace 内存句柄（HcclTeamWindowRegister 首次注册，ChannelsCreate 取用）——
    void SetTeamWsMemHandle(HcommTeamHandle team, HcclMemHandle handle, const std::string &tag);
    HcclMemHandle GetTeamWsMemHandle(HcommTeamHandle team);
    std::string GetTeamWsMemTag(HcommTeamHandle team);

    // —— window 复用与判重（worldTeam 范围，HcclTeamWindowRegister 用）——
    // 遍历 worldTeam 的所有 window，找 registeredLocalMem 是入参 localMem 超集的 window。
    // 命中返回 true 并填充 window；否则 false。
    bool FindReusableWindow(HcommTeamHandle worldTeam, const CommMem &localMem, HcommWindowHandle &window);
    // 往 worldTeam 的 window 列表追加一条记录（HcclTeamWindowRegister 新建 window 后调用）。
    void AddWorldTeamWindow(HcommTeamHandle worldTeam, HcommWindowHandle window, const CommMem &localMem,
                            HcclMemHandle localMemHandle, const std::string &localMemTag);
    // 取 worldTeam 的所有 window（拷贝），供 ChannelsCreate 遍历绑定。
    std::vector<WindowInfo> GetWorldTeamWindows(HcommTeamHandle worldTeam);
    // 从 worldTeam 的 window 列表移除指定 window 的记录（HcclTeamWindowDeregister 用）。
    void RemoveWorldTeamWindow(HcommTeamHandle worldTeam, HcommWindowHandle window);

    // 取 worldTeam 下所有 subTeam 的 handle（worldTeam 销毁时连带销毁用）。锁内收集，调用方锁外销毁。
    std::vector<HcommTeamHandle> GetSubTeams(HcommTeamHandle worldTeam);

    // —— CollComm 析构兜底：清理属于该 comm 的所有 team 条目（hrtFree workspace + erase）——
    void ClearByCollComm(CollComm *collComm);

private:
    HcclTeamMgr() = default;
    ~HcclTeamMgr() = default;
    HcclTeamMgr(const HcclTeamMgr &) = delete;
    HcclTeamMgr &operator=(const HcclTeamMgr &) = delete;

    // ClearByCollComm 的单 team 销毁信息（锁内收集，锁外销毁）
    struct TeamCleanupInfo {
        HcommTeamHandle handle{nullptr};
        std::vector<HcommWindowHandle> windows; // 仅 worldTeam 非空
        void *workSpacePtr{nullptr};
    };
    // 锁内收集该通信域下所有 team 的销毁信息并 erase teamMap 条目
    std::vector<TeamCleanupInfo> CollectTeamCleanupInfo(CollComm *collComm);
    // 锁外依次销毁：window（L3）→ team（L3）→ workspace（L2 本地内存）
    void ExecuteTeamCleanup(const std::vector<TeamCleanupInfo> &cleanupInfos);

    std::unordered_map<HcommTeamHandle, TeamEntry> teamMap_;
    std::shared_mutex mutex_; // 读写锁：查询类接口多读，注册/销毁类接口独占写
};
}  // namespace hccl

#endif  // HCCL_TEAM_MGR_H
