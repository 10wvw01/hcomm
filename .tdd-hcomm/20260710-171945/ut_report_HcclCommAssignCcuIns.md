# Unit Test Report: HcclCommAssignCcuIns

**Result:** PASS

## Paths

- hcomm repo: `/home/devcontainers/agent-playground/repos/hcomm_ccu_res_api`
- STC: `/home/devcontainers/agent-playground/repos/cc/260627-ccu-res-api/UT_HcclCommAssignCcuIns.csv`
- Test code: `test/ut/framework/next/coll_comms/api_c_adpt/ut_coll_comm_ccu_c_adpt.cc`
- Source: `src/coll_communicator_mgr/api_c_adpt/coll_comm_ccu_c_adpt.cc`

## Case Results

| Case ID | GTest name | Result | Notes |
|---|---|---|---|
| HcclCommAssignCcuIns_test_01 | Ut_HcclCommAssignCcuIns_When_CommHasNoCcuInstance_Expect_ReturnIsHCCL_SUCCESS | PASS | |
| HcclCommAssignCcuIns_test_02 | Ut_HcclCommAssignCcuIns_When_TwoCommsAssignSameInstance_Expect_BindRefCountIsTwo | PASS | |
| HcclCommAssignCcuIns_test_04 | Ut_HcclCommAssignCcuIns_When_LastBoundCommIsDestroyed_Expect_InstanceIsDestroyed | PASS | |
| HcclCommAssignCcuIns_test_05 | Ut_HcclCommAssignCcuIns_When_TwoCommsAssignSameInstanceConcurrently_Expect_BindRefCountIsTwo | PASS | |
| HcclCommAssignCcuIns_test_06 | Ut_HcclCommAssignCcuIns_When_TwoBoundCommsAreDestroyedConcurrently_Expect_InstanceIsDestroyedOnce | PASS | |
| HcclCommAssignCcuIns_test_08 | Ut_HcclCommAssignCcuIns_When_InsHandleIsZero_Expect_ReturnIsHCCL_E_PARA | PASS | |
| HcclCommAssignCcuIns_test_12 | Ut_HcclCommAssignCcuIns_When_CommHasDifferentCcuInstance_Expect_ReturnIsHCCL_E_PARA | PASS | |
| HcclCommAssignCcuIns_test_13 | Ut_HcclCommAssignCcuIns_When_CommHasSameCcuInstance_Expect_ReturnIsHCCL_E_PARA | PASS | |
| HcclCommAssignCcuIns_test_15 | Ut_HcclCommAssignCcuIns_When_InsHandleNotFoundOnCommDevice_Expect_ReturnIsHCCL_E_NOT_FOUND | PASS | |
| HcclCommAssignCcuIns_test_16 | Ut_HcclCommAssignCcuIns_When_BindRefCountOverflows_Expect_ReturnIsHCCL_E_INTERNAL | PASS | |
| HcclCommAssignCcuIns_test_03 | Ut_HcclCommAssignCcuIns_When_OneOfTwoBoundCommsIsDestroyed_Expect_InstanceRemainsValid | PASS | |
| HcclCommAssignCcuIns_test_07 | Ut_HcclCommAssignCcuIns_When_CommIsNull_Expect_ReturnIsHCCL_E_PTR | PASS | |
| HcclCommAssignCcuIns_test_09 | Ut_HcclCommAssignCcuIns_When_CommIsNotV2_Expect_ReturnIsHCCL_E_NOT_SUPPORT | PASS | |
| HcclCommAssignCcuIns_test_10 | Ut_HcclCommAssignCcuIns_When_CollCommIsNull_Expect_ReturnIsHCCL_E_PTR | PASS | |
| HcclCommAssignCcuIns_test_11 | Ut_HcclCommAssignCcuIns_When_MyRankIsNull_Expect_ReturnIsHCCL_E_PTR | PASS | |
| HcclCommAssignCcuIns_test_14 | Ut_HcclCommAssignCcuIns_When_DeviceLogicIdIsInvalid_Expect_ReturnIsHCCL_E_INTERNAL | PASS | |
| HcclCommAssignCcuIns_test_17 | Ut_HcclCommAssignCcuIns_When_RetainThrowsException_Expect_ReturnIsHCCL_E_INTERNAL | PASS | |

## Build Summary

```text
# Green Build Summary

- Command: `ssh 'p_ch@1.95.171.223' 'cd '"'"'/home/p_ch'"'"' && docker exec cann-build-pch bash -lc '"'"'cd /root/hcomm && GTEST_FILTER=HcclCommAssignCcuInsTest.* bash build.sh -u -j8'"'"' > '"'"'/tmp/hcomm_tdd_HcclCommAssignCcuIns_green_20260713_104501.log'"'"' 2>&1; code=$?; echo Log: '"'"'/tmp/hcomm_tdd_HcclCommAssignCcuIns_green_20260713_104501.log'"'"'; echo Exit code: $code; exit $code'`
- Log path: `/tmp/hcomm_tdd_HcclCommAssignCcuIns_green_20260713_104501.log`
- Exit code: `0`

```text
Log: /tmp/hcomm_tdd_HcclCommAssignCcuIns_green_20260713_104501.log
Exit code: 0
```
```

## Source/STC Mismatches

未自动发现不符项。请结合失败日志补充人工判断。
