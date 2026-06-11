# CollCommGroup Unit Tests

This directory contains unit tests for `coll_comm_group.cc` fixes from three commits.

## Tested Commits

### Commit 6b09e2a: Add Group P2P Communication Feature
- Initial implementation of Group P2P communication
- Added `HcclGroupAddP2pTaskV2`, `initGroupPlanner`, `HcclP2pSchedulerGenerate`, etc.

### Commit aa464b4: Adapt A5 API
- API adaptations and fixes
- Removed old test files
- Modified `coll_comm_group.cc` for A5 compatibility

### Commit aa8935b: Format and Check
- Code formatting fixes
- Added null pointer checks for `args` and `aicpuThreadHandle` in `HcclAicpuKernelLaunch`

## Test Coverage

### 1. `initGroupPlanner` RankSize Validation
**Test: `Ut_InitGroupPlanner_When_RankSizeIsZero_Return_HCCL_E_PARA`**

Tests the fix for line 267 where `GetRankSize()` returns 0 (error case):
- Previously: `planner->rankSize = collComm->GetRankSize()` without checking if it's 0
- Now: Returns `HCCL_E_PARA` if `rankSize == 0`

### 2. Null Pointer Checks
**Tests: `Ut_HcclGroupAddP2pTaskV2_When_CommIsNull`, `Ut_HcclGroupAddP2pTaskV2_When_PlannerIsNull`**

Tests null pointer validation in `HcclGroupAddP2pTaskV2`:
- Returns `HCCL_E_PTR` when `comm` is nullptr
- Returns `HCCL_E_PTR` when `plannerV2` is nullptr

### 3. `HcclAicpuKernelLaunch` Parameter Validation
**Tests: `Ut_HcclAicpuKernelLaunch_When_*Null_Return_HCCL_E_PTR`**

Tests null pointer checks added in HEAD commit:
- Returns error when `args` is nullptr but `argSize > 0`
- Returns error when `comm` is nullptr
- Returns error when `userStream` is nullptr

### 4. MAX_P2P_TASK_NUM Limit
**Test: `Ut_HcclGroupAddP2pTaskV2_When_ExceedMaxTaskNum_Return_HCCL_E_OOM`**

Tests that exceeding the maximum task count returns proper error:
- Returns `HCCL_E_OOM` when `hcclP2pTaskNums == MAX_P2P_TASK_NUM`

### 5. Valid Initialization Path
**Test: `Ut_InitGroupPlanner_When_RankSizeIsValid_Return_Success`**

Tests successful initialization when parameters are valid:
- Proper initialization when `GetRankSize()` returns valid value
- Correct setup of `plannerV2->peers` and `rankSize`

## Bug Fixes Covered

| Bug | Location | Fix | Test |
|-----|----------|-----|------|
| rankSize==0 not checked | line 267 | Added validation | Test 1 |
| Null comm not checked | line 279 | CHK_PTR_NULL | Test 2 |
| Null plannerV2 not checked | line 288 | CHK_PTR_NULL | Test 3 |
| Null args not checked | line 398 | CHK_PTR_NULL | Test 4-6 |
| MAX_P2P_TASK_NUM overflow | line 310 | Validation check | Test 7 |

## Running Tests

Tests are integrated into the main test suite:
```bash
cd build
ctest -R hccl_utest_test_next_resource
```

Or run specific test:
```bash
./hccl_utest_test_next_resource --gtest_filter=TestCollCommGroup.*
```