# TDD Test Plan: HcclCommAssignCcuIns

## Scope

- hcomm repo: `/home/devcontainers/agent-playground/repos/hcomm_ccu_res_api`
- SD: `/home/devcontainers/agent-playground/repos/cc/260627-ccu-res-api/SD_HcclCommAssignCcuIns.md`
- STC: `/home/devcontainers/agent-playground/repos/cc/260627-ccu-res-api/UT_HcclCommAssignCcuIns.csv`
- Source: `src/coll_communicator_mgr/api_c_adpt/coll_comm_ccu_c_adpt.cc`
- UT path: `test/ut/framework/next/coll_comms/api_c_adpt/ut_coll_comm_ccu_c_adpt.cc`
- Focused UT subdir: `framework/next`
- Target test: `hccl_utest_test_next_resource`

## Contract Lock

The STC cases below are the executable contract for the TDD run. During green-phase implementation, test edits are allowed only when the STC or SD is ambiguous, contradictory, or not observable from a unit test.

## STC To GTest Trace

| Case ID | GTest name | Category | Expected result |
|---|---|---|---|
| HcclCommAssignCcuIns_test_01 | Ut_HcclCommAssignCcuIns_When_CommHasNoCcuInstance_Expect_ReturnIsHCCL_SUCCESS | functional | 返回 HCCL_SUCCESS；Retain 恰好取得一份引用；bindRefCount 从 0 变为 1；MyRank 和 Query 均返回输入 handle；Assign 过程不调用 HcommCcuInsDestroy。 |
| HcclCommAssignCcuIns_test_02 | Ut_HcclCommAssignCcuIns_When_TwoCommsAssignSameInstance_Expect_BindRefCountIsTwo | functional | 两次调用均返回 HCCL_SUCCESS；两个 MyRank 均保存同一 handle；Retain 成功两次；bindRefCount 从 0 变为 2。 |
| HcclCommAssignCcuIns_test_04 | Ut_HcclCommAssignCcuIns_When_LastBoundCommIsDestroyed_Expect_InstanceIsDestroyed | functional | HcommCcuInsDestroy 被调用一次；最后一份引用释放后 map 项被删除且实例只析构一次；handle 失效，后续查询返回未找到。 |
| HcclCommAssignCcuIns_test_05 | Ut_HcclCommAssignCcuIns_When_TwoCommsAssignSameInstanceConcurrently_Expect_BindRefCountIsTwo | functional | 两次绑定均成功；两个通信域保存同一 handle；Manager 独占锁避免丢失更新；最终 bindRefCount=2。 |
| HcclCommAssignCcuIns_test_06 | Ut_HcclCommAssignCcuIns_When_TwoBoundCommsAreDestroyedConcurrently_Expect_InstanceIsDestroyedOnce | functional | 两次 Destroy 在 Manager 锁内串行完成；实例最终从 map 删除且只析构一次；不存在计数丢失、重复析构或残留 map 项。 |
| HcclCommAssignCcuIns_test_08 | Ut_HcclCommAssignCcuIns_When_InsHandleIsZero_Expect_ReturnIsHCCL_E_PARA | functional | 返回 HCCL_E_PARA；不调用 Retain 或 SetCcuInstance；MyRank handle 保持 0。 |
| HcclCommAssignCcuIns_test_12 | Ut_HcclCommAssignCcuIns_When_CommHasDifferentCcuInstance_Expect_ReturnIsHCCL_E_PARA | functional | 返回 HCCL_E_PARA；通信域仍绑定 100；重绑定检查发生在 Retain 前；不调用 Retain 或 setter；两个实例计数均不变。 |
| HcclCommAssignCcuIns_test_13 | Ut_HcclCommAssignCcuIns_When_CommHasSameCcuInstance_Expect_ReturnIsHCCL_E_PARA | functional | 返回 HCCL_E_PARA；通信域仍绑定 100；不调用 Retain 或 setter；bindRefCount 保持 1，不泄漏重复引用。 |
| HcclCommAssignCcuIns_test_15 | Ut_HcclCommAssignCcuIns_When_InsHandleNotFoundOnCommDevice_Expect_ReturnIsHCCL_E_NOT_FOUND | functional | Retain 返回 CCU_E_NOT_FOUND 并转换为 HCCL_E_NOT_FOUND；不调用 setter；MyRank 保持未绑定；不新增引用；调用前所有权状态不变。 |
| HcclCommAssignCcuIns_test_16 | Ut_HcclCommAssignCcuIns_When_BindRefCountOverflows_Expect_ReturnIsHCCL_E_INTERNAL | functional | Retain 返回 CCU_E_INTERNAL 并转换为 HCCL_E_INTERNAL；bindRefCount 保持 UINT32_MAX；MyRank 保持 0；不调用 setter。 |
| HcclCommAssignCcuIns_test_03 | Ut_HcclCommAssignCcuIns_When_OneOfTwoBoundCommsIsDestroyed_Expect_InstanceRemainsValid | abnormal | MyRank 先释放 Channel 和 Endpoint，再清空本地 handle 并调用 HcommCcuInsDestroy；bindRefCount 从 2 变为 1；实例仍在 Manager 中且未析构；commB 仍能查询到原 handle。 |
| HcclCommAssignCcuIns_test_07 | Ut_HcclCommAssignCcuIns_When_CommIsNull_Expect_ReturnIsHCCL_E_PTR | abnormal | 返回 HCCL_E_PTR；不访问 hcclComm、CollComm、MyRank 或 CcuInstanceMgr；不增加绑定引用。 |
| HcclCommAssignCcuIns_test_09 | Ut_HcclCommAssignCcuIns_When_CommIsNotV2_Expect_ReturnIsHCCL_E_NOT_SUPPORT | abnormal | 返回 HCCL_E_NOT_SUPPORT；不访问 CollComm、MyRank 或 CcuInstanceMgr；绑定状态和引用计数不变。 |
| HcclCommAssignCcuIns_test_10 | Ut_HcclCommAssignCcuIns_When_CollCommIsNull_Expect_ReturnIsHCCL_E_PTR | abnormal | 返回 HCCL_E_PTR；不访问 MyRank；不调用 Retain；绑定状态和引用计数不变。 |
| HcclCommAssignCcuIns_test_11 | Ut_HcclCommAssignCcuIns_When_MyRankIsNull_Expect_ReturnIsHCCL_E_PTR | abnormal | 返回 HCCL_E_PTR；不调用 Retain；通信域状态和引用计数不变。 |
| HcclCommAssignCcuIns_test_14 | Ut_HcclCommAssignCcuIns_When_DeviceLogicIdIsInvalid_Expect_ReturnIsHCCL_E_INTERNAL | abnormal | 返回 HCCL_E_INTERNAL；不选择备用 Manager；不调用 Retain 或 setter；MyRank handle 和引用计数不变。 |
| HcclCommAssignCcuIns_test_17 | Ut_HcclCommAssignCcuIns_When_RetainThrowsException_Expect_ReturnIsHCCL_E_INTERNAL | abnormal | 异常由 EXCEPTION_HANDLE 转换为 HCCL_E_INTERNAL；不调用 setter；MyRank 不发生部分写入；不得留下额外绑定引用。 |

## Red Phase Rules

- Generate or update only `test/ut/` files and UT CMake registration.
- A failing build is acceptable if it proves the target API or behavior is missing.
- Record whether the failure is expected before green-phase implementation starts.

## Green Phase Rules

- Keep source edits limited to `src/coll_communicator_mgr/api_c_adpt/coll_comm_ccu_c_adpt.cc` and directly required public declarations.
- Diagnose every failed run before editing: compile, link, test failure, segfault, OOM, environment, or mockcpp issue.
- Restore temporary CMake focus edits before final reporting.
