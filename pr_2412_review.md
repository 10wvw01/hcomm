# PR #2412 代码检视报告

## 基本信息

| 项目 | 内容 |
|------|------|
| PR标题 | [fix] reset device错误日志 |
| PR链接 | https://gitcode.com/cann/hcomm/pull/2412 |
| 作者 | zhanghedong |
| 源分支 | error_log → master |
| 状态 | Open |
| 变更文件数 | 14 |
| 新增行数 | +156 |
| 删除行数 | -14 |
| CLA | 已签署 (cann-cla/yes) |
| 审批状态 | lgtm: 0/2, approve: 0/1 (未满足合入要求) |

## 变更概述

本PR旨在解决 **device reset（设备重置）过程中产生错误日志** 的问题。核心思路是通过注册 ACL 设备状态回调（`aclrtRegDeviceStateCallback`），在设备重置前（`ACL_RT_DEVICE_STATE_RESET_PRE`）主动清理各类通信资源（Socket、RDMA、HDC等），避免因资源未释放而触发错误日志。

## 变更文件清单

| 文件 | 变更类型 | 说明 |
|------|----------|------|
| `src/base_comm/hcomm_res_mgr.cc` | 新增 | 注册设备状态回调及回调处理函数 |
| `src/base_comm/resources/endpoint_pairs/sockets/socket_mgr.cc` | 新增 | `SocketMgr::DeInit` 实现 |
| `src/base_comm/resources/endpoint_pairs/sockets/socket_mgr.h` | 新增 | `SocketMgr::DeInit` 声明 |
| `src/base_comm/resources/endpoints/server_socket/server_socket_manager.cc` | 新增 | `ServerSocketManager::DeInit` 实现 |
| `src/base_comm/resources/endpoints/server_socket/server_socket_manager.h` | 修改 | 新增 `DeInit` 声明；修复include guard名称 |
| `src/base_comm/resources/endpoints/server_socket/server_socket_mgr.cc` | 新增 | `ServerSocketMgr::DeInit` 实现 |
| `src/base_comm/resources/endpoints/server_socket/server_socket_mgr.h` | 新增 | `ServerSocketMgr::DeInit` 声明 |
| `src/base_comm/resources/hccp/rdma_agent/client/ra_host.c` | 修改 | `RaSocketBatchClose` 日志级别从err改为warn，返回值从错误码改为0 |
| `src/legacy/ascend950/framework/resource_manager/socket/socket_handle_manager.cc` | 新增 | `SocketHandleManager::DeInit` 实现 |
| `src/legacy/ascend950/framework/resource_manager/socket/socket_handle_manager.h` | 新增 | `SocketHandleManager::DeInit` 声明 |
| `src/legacy/ascend950/unified_platform/common/hccp_hdc_manager.cc` | 新增 | `HccpHdcManager::DeInit` 实现；`DestroyAll` 增加 `isDestroy` 标记 |
| `src/legacy/ascend950/unified_platform/common/hccp_hdc_manager.h` | 修改 | 新增 `DeInit` 声明和 `isDestroy` 成员 |
| `src/legacy/ascend950/unified_platform/common/rdma_handle_manager.cc` | 新增 | `RdmaHandleManager::DeInit` 实现；`DestroyAll` 加锁及 `destroyed` 标记 |
| `src/legacy/ascend950/unified_platform/common/rdma_handle_manager.h` | 修改 | 新增 `DeInit` 声明和 `destroyed` 成员 |
| `test/legacy/ut/unified_platform/common/ut_hccp_hdc_manager.cc` | 修改 | 注释掉 `GetSet()` 相关测试断言 |
| `test/ut/stub/llt_next_orion_stub.cc` | 新增 | `HccpHdcManager::DeInit` stub实现 |

## 详细变更分析

### 1. 核心机制：设备状态回调注册

**文件**: `hcomm_res_mgr.cc`

新增两个函数：

- **`EndpointDeviceStateCallback`**: 设备状态回调函数，仅在 `ACL_RT_DEVICE_STATE_RESET_PRE` 状态时执行资源清理。回调中按顺序调用各资源管理器的 `DeInit` 方法。
- **`EndpointCallBackInit`**: 使用 `__attribute__((constructor))` 在共享库加载时自动注册回调，确保在任何业务初始化之前完成注册。

回调中的资源清理顺序：
```
SocketMgr::DeInit(devPhyId)
→ ServerSocketMgr::DeInit(devPhyId)
→ ServerSocketManager::DeInit(devPhyId)
→ RdmaHandleManager::DeInit(devPhyId)
→ SocketHandleManager::DeInit(devPhyId)
→ HccpHdcManager::DeInit(deviceId)  // 注意：此处使用 logicalId
```

### 2. 各资源管理器 DeInit 实现

#### SocketMgr::DeInit
- 获取指定 `devPhyId` 的单例实例
- 加锁后遍历 `socketMap_`，逐个 `Destroy()` 并 `reset()`
- 清空 `socketMap_`、`socketInUseMap_`、`handle2WhiteListMap_`
- 设置 `isLoaded_ = false`

#### ServerSocketMgr::DeInit
- 获取指定 `devPhyId` 的单例实例
- 加锁后遍历并销毁 `deviceServerSocketMap_` 和 `hostServerSocketMap_` 中所有 socket

#### ServerSocketManager::DeInit
- 分别对 `deviceServerSocketMap_` 和 `hostServerSocketMap_` 加锁遍历
- 通过 `static_cast<uint32_t>(it->first.GetRankId()) == devPhyId` 匹配目标设备
- 销毁匹配的 socket 并从 map 中 erase

#### SocketHandleManager::DeInit
- 加锁后校验 `devPhyId` 范围
- 遍历 `hccpSocketHandleMap[devPhyId]`，对每个 handle 调用 `HrtRaSocketDeInit` 后置 nullptr
- 清空各子 map

#### HccpHdcManager::DeInit
- 加锁后检查 `isDestroy` 标记（防止 `DestroyAll` 后再次 DeInit）
- 检查 `deviceLogicId` 是否在 `instances` 中
- 调用 `HrtRaDeInit` 进行 RA 层反初始化
- 从 `instances` 中移除该 `deviceLogicId`

#### RdmaHandleManager::DeInit
- 加锁后检查 `destroyed` 标记
- 校验 `devPhyId` 范围
- 收集需清理的 handle 列表，按类型（jfc/rdma/ub）分类释放
- 清理关联的 `jfcHandleMap`、`netWorkModeMap`、`tokenInfoMap`、`DieAndFuncIdMap`、`RtpEnableMap`

### 3. ra_host.c 日志级别降级

将 `RaSocketBatchClose` 中 socket handle 为 NULL 的场景：
- 日志从 `hccp_err` 改为 `hccp_warn`（"no need to close"）
- 返回值从 `ConverReturnCode(SOCKET_OP, -EINVAL)` 改为 `0`

**合理性**: socket handle 为 NULL 时无需关闭，不应视为错误，降级为 warning 并返回成功可避免 device reset 过程中产生误导性错误日志。

### 4. Include Guard 修复

`server_socket_manager.h` 的 include guard 从 `SERVER_SOCKET_MGR_H` 改为 `SERVER_SOCKET_MANAGER_H`，与类名保持一致，避免与 `server_socket_mgr.h` 的 guard 冲突。

### 5. RdmaHandleManager::DestroyAll 加锁

原 `DestroyAll()` 无互斥锁保护，本PR新增 `std::lock_guard<std::mutex>` 及 `destroyed` 标记防止重复销毁。这是必要的线程安全修复。

## 检视意见

### 问题1 [高风险] — constructor 回调注册时机与子系统初始化顺序

`__attribute__((constructor))` 确保回调在库加载时注册，但 `EndpointDeviceStateCallback` 中调用的 `DeInit` 方法依赖各类单例已初始化。若回调在子系统未完成初始化时触发（如进程早期阶段 device reset），可能导致访问未初始化数据。

**建议**: 
- 在各 `DeInit` 方法中增加对单例是否已初始化的校验（如 `isLoaded_`、`instances` 等标记），确保未初始化时安全返回。
- 或考虑将回调注册时机推迟到 `HcommResMgr::GetInstance()` 中首次调用时，而非 constructor。

### 问题2 [中风险] — DeInit 未覆盖所有 HcommResMgr 管理的单例

`HcommResMgr::GetInstance` 中初始化的单例有多个，但回调中仅 DeInit 了以下6个：
- SocketMgr、ServerSocketMgr、ServerSocketManager、RdmaHandleManager、SocketHandleManager、HccpHdcManager

以下单例未在回调中执行 DeInit：
- `HccpPeerManager`、`HccpTlvHdcManager`、`InnerNetDevManager`、`HostSocketHandleManager`
- `TpManager`/`TpMgr`、`EndpointMonitor`
- CCU 系列单例（`CcuComponent`、`CcuResBatchAllocator`、`CtxMgrImp` 等）

**建议**: 确认这些单例是否也需要在 device reset 前清理。如果不需要，请在 PR 描述或代码注释中说明原因；如果需要，补充对应的 DeInit 调用。

### 问题3 [中风险] — ServerSocketManager::DeInit 中 RankId 与 devPhyId 的比较

`ServerSocketManager::DeInit` 使用 `static_cast<uint32_t>(it->first.GetRankId()) == devPhyId` 进行匹配。`RankId`（逻辑rank ID）与 `devPhyId`（物理设备ID）是否语义一致需要确认。如果两者不是同一概念，可能导致清理范围错误（清理了不该清理的 socket，或遗漏了该清理的 socket）。

**建议**: 确认 map key 的 `GetRankId()` 返回值是否确实对应 `devPhyId`。如不一致，需调整匹配逻辑。

### 问题4 [低风险] — isDestroy/destroyed 命名不一致

- `HccpHdcManager` 使用 `isDestroy`（bool 值命名应为 `isDestroyed`）
- `RdmaHandleManager` 使用 `destroyed`

两处命名风格不统一，且 `isDestroy` 语义上表示"是否正在销毁"而非"是否已销毁"，建议统一为 `destroyed` 或 `isDestroyed`。

### 问题5 [低风险] — UT 测试断言被注释而非更新

`ut_hccp_hdc_manager.cc` 中多个 `EXPECT_EQ` 断言被注释掉，而非重新编写适应 `DeInit` 接口的测试。这降低了测试覆盖率，且注释代码不应留在正式提交中。

**建议**: 
- 为 `HccpHdcManager::DeInit` 编写专门的 UT 测试
- 清理注释掉的断言，而非保留注释代码
- 恢复或替换原有 `GetSet()` 相关测试

### 问题6 [低风险] — EndpointDeviceStateCallback 的日志 typo

回调日志中使用 `stat[%d]`，应为 `state[%d]`。

### 问题7 [建议] — HccpHdcManager::DeInit 参数命名

`EndpointDeviceStateCallback` 中 `HccpHdcManager::DeInit(deviceId)` 使用 `deviceId`（逻辑ID），而其他 DeInit 方法使用 `devPhyId`（物理ID）。虽然语义正确（HccpHdcManager 内部按 logicId 管理），但建议在注释中明确说明参数类型差异，避免后续维护者混淆。

### 问题8 [建议] — PR 描述未填写

PR 的 Body（描述）部分所有字段均为空，包括变更类型、关联 Issue、测试内容等。建议补充完整 PR 描述，特别是：
- 变更类型标记为 Bug 修复
- 描述具体修复的问题（哪个错误日志、在什么场景下触发）
- 补充测试验证信息

## 总结

本PR的核心设计思路合理——通过 ACL 设备状态回调在 reset 前主动释放资源，避免错误日志。代码实现整体清晰，各 DeInit 方法均增加了必要的锁保护和状态校验。

主要需关注的问题：
1. **constructor 注册时机** 与子系统初始化的先后关系需确认安全
2. **DeInit 覆盖范围** 是否完整需明确
3. **RankId 与 devPhyId 比较逻辑** 需确认语义一致性
4. UT 测试需补充而非简单注释

建议在解决以上高风险和中风险问题后合入。