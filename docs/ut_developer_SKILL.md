---
name: ut-developer
description: UT development skill for HCOMM (HCCL) project. Generate, edit, and review unit test code following the 7-rule code-to-test mapping pattern covering normal/boundary/branch/error/parameter validation tests. Use when developing, writing, reviewing, or generating UT tests for HCOMM, or when referenced as \-developer. Designed for Coder and Reviewer agent roles using gtest+mockcpp.
---

# UT Developer

Generate and review HCOMM unit test code using the 7-rule code-to-test mapping pattern.

## Code-to-Test Mapping Rule

When generating UT test code from source, apply these 7 rules:

对于这段在<源文文件名>的代码，需要在这个<ut文件名>中新增ut测试类代码，要求如下：
1. 测试类命名为：<被测类名>Test
2. 使用TEST_F宏，命名格式：TEST_F(<测试类名称>, Ut_<API名称>_When_<测试条件>_Expect_<预期行为>)
3. 使用MOCKER_CPP模拟所有外部依赖函数
4. 将公共设置和断言抽象成辅助函数
5. 包含：正常路径测试、边界条件测试、分支测试、异常/错误测试、参数验证测试
6. 测试代码结构：SetUp/TearDown方法、Mock对象声明和设置、测试用例按功能分组、清晰的断言消息
7. 确保逻辑覆盖，包含所有分支和条件

## Project-Specific Rules

- Add copyright header matching CANN Open Software License Agreement V2.0 format
- Wrap private/protected includes with #define private public / #define protected public before includes, #undef private / #undef protected after
- Include grouping order: system (<>) -> project (hccl/...) -> local (...) -> stub
- Reuse existing stubs from test/ut/stub/ first; new stubs follow llt_hccl_stub_<module>.cc
- All functions return HcclResult; success=HCCL_SUCCESS, errors=HCCL_E_PARA/HCCL_E_PTR/HCCL_E_MEMORY etc
- Call GlobalMockObject::verify() in TearDown
- One API per test file, matching ut_HcclXxx_API_test.cc

## ⚠️ UT Performance Optimization (Critical)

### Problem: UT execution time > 40s is unacceptable

Many UT tests in HCOMM suffer from excessively long execution times (40+ seconds per case). The root cause is almost always **heavy object construction chains** in test setup, NOT the method being tested. Every constructor in the chain may trigger expensive operations that are irrelevant to the test purpose.

### Root Causes of Slow UTs

1. **Heavy constructor chain via MemTransportLite -> UbTransportLiteImpl**
   - MemTransportLite(uniqueId, callback) internally creates UbTransportLiteImpl
   - UbTransportLiteImpl constructor calls ParseLocNotifyVec, ParseRmtBufferVec, ParseConnVec
   - ParseConnVec calls UbConnLiteMgr::GetInstance().Get() which creates real UbConnLite objects with UbConnLiteParam deserialization
   - Each UbConnLiteParam constructor does BinaryStream deserialization + HCCL_INFO logging + chrono::steady_clock timestamp check
   - UbConnLite destructor calls UbConnLiteMgr::GetInstance().Clear() — singleton state pollution between tests

2. **BuildUbTransportLiteUniqueId() helper triggers real object creation**
   - This helper builds a BinaryStream with notifyVec, rmtBufferVec, and connVec data
   - When passed to MemTransportLite, it triggers the full heavy constructor chain above
   - The helper itself is fine; the problem is using it to construct real transport objects

3. **Singleton state pollution**
   - UbConnLiteMgr::GetInstance() is a singleton — state persists between test cases
   - GlobalMirrorTasks::Instance() is a singleton — similar pollution risk
   - Real objects in singletons may hold resources that make teardown slow

4. **HCCL_INFO / HCCL_DEBUG logging overhead in constructors**
   - Every UbConnLiteParam, NotifyLite, UbConnLite constructor emits HCCL_INFO
   - UbConnLiteParam has chrono::steady_clock::now() timestamp check for log throttling
   - In UT context, log output to stdout/stderr is buffered and slow

### Solution Patterns

#### Pattern 1: Mock away UbConnLiteMgr::Get (most effective for transport-related tests)

`cpp
// Before constructing MemTransportLite, mock the singleton Get method
RmaConnLite rmaConnLite;
RmaConnLite *connLite = &rmaConnLite;
MOCKER_CPP(&UbConnLiteMgr::Get).stubs().will(returnValue(connLite));
`

This bypasses UbConnLite creation: no UbConnLiteParam deserialization, no UbConnLite construction, no singleton pollution.

#### Pattern 2: Simplify BuildUbTransportLiteUniqueId — use zero counts (MOST EFFECTIVE)

When the test does NOT need to verify notifyVec/rmtBufferVec/connVec parsing, simplify the uniqueId to contain minimal data:

`cpp
// Simplified: only type + counts, skip notify/buffer/conn data
std::vector<char> BuildMinimalUbTransportLiteUniqueId()
{
    BinaryStream binaryStream;
    u32 type = (u32)TransportType::UB;
    u32 notifyNum = 0;  // zero = skip ParseLocNotifyVec
    u32 bufferNum = 0;  // zero = skip ParseRmtBufferVec
    u32 connNum = 0;    // zero = skip ParseConnVec
    binaryStream << type << notifyNum << bufferNum << connNum;
    // No notify/buffer/conn data appended — all Parse functions early-return
    std::vector<char> liteData;
    binaryStream.Dump(liteData);
    return liteData;
}
`

When notifyNum/bufferNum/connNum = 0, ParseLocNotifyVec, ParseRmtBufferVec, ParseConnVec all early-return with just HCCL_WARNING. **This eliminates all object creation in the constructor chain. THIS IS THE SINGLE MOST EFFECTIVE OPTIMIZATION.**

#### Pattern 3: Combine zero counts + mock UbConnLiteMgr::Get

For maximum performance, combine Pattern 1 and Pattern 2:

`cpp
std::vector<char> liteData = BuildMinimalUbTransportLiteUniqueId();
RmaConnLite rmaConnLite;
MOCKER_CPP(&UbConnLiteMgr::Get).stubs().will(returnValue(&rmaConnLite));
`

#### Pattern 4: Avoid constructing full MemTransportLite when only testing mgr-level logic

For tests like RmtDataBufferMgrTest::get_GetBuffer_opbase_success or MemTransportLiteMgrTest::test_parse_opbase_packed_data, the test purpose is to verify manager-level behavior (map insertion, data parsing routing), NOT transport-level object creation. Use minimal uniqueId or mock construction.

#### Pattern 5: Never use real singletons in UT without mock/reset

`cpp
// BAD: UbConnLiteMgr::GetInstance() creates real objects, pollutes state
// GOOD: Mock the Get method
RmaConnLite rmaConnLite;
MOCKER_CPP(&UbConnLiteMgr::Get).stubs().will(returnValue(&rmaConnLite));

// BAD: GlobalMirrorTasks::Instance() real singleton
// GOOD: Use MirrorTaskManagerLite (lightweight, no real init)
MirrorTaskManagerLite mirrorTaskMgrLite;
`

### Performance Benchmark

| Approach | Typical Execution Time |
|----------|----------------------|
| Full BuildUbTransportLiteUniqueId + no mock | 60s+ |
| Full BuildUbTransportLiteUniqueId + mock UbConnLiteMgr::Get | 60s+ (mock alone insufficient — parsing still runs) |
| Minimal uniqueId (zero counts) + no mock | <1s |
| Minimal uniqueId (zero counts) + mock UbConnLiteMgr::Get | <1s (safest) |

**Key insight**: Mocking UbConnLiteMgr::Get alone does NOT skip parsing when notifyNum/bufferNum/connNum > 0, because ParseLocNotifyVec and ParseRmtBufferVec still create NotifyLite objects. Setting counts to 0 makes ALL Parse functions early-return — this is the most effective optimization.

### Diagnostic Checklist for Slow UTs

Before writing any UT, check:
1. Does the test construct MemTransportLite? → Triggers UbTransportLiteImpl full chain
2. Does UbConnLiteMgr::GetInstance().Get() get called? → Must mock
3. Does BuildUbTransportLiteUniqueId use non-zero counts? → Consider zero counts
4. Does the test use real singletons? → Must mock or use lite versions
5. Does the test only need mgr-level logic? → Use minimal data
6. Is there HCCL_INFO in constructor paths? → Adds logging overhead
7. Is there chrono::steady_clock::now() in constructors? → Adds syscall overhead

## MOCKER_CPP Patterns for HCOMM

### Virtual method mock
`cpp
MOCKER_CPP(&ClassName::MethodName).stubs().will(returnValue(x));
MOCKER_CPP(&ClassName::MethodName).stubs().with(any()).will(returnValue(x));
`

### Instance-level virtual method mock
`cpp
MOCKER_CPP_VIRTUAL(rtsqObj, &RtsqA5::SdmaCopy).stubs().with(any(), any(), any(), any());
`

### Singleton mock
`cpp
RmaConnLite rmaConnLite;
MOCKER_CPP(&UbConnLiteMgr::Get).stubs().will(returnValue(&rmaConnLite));
`

### Free function mock
`cpp
MOCKER(HrtGetDeviceType).stubs().will(returnValue((DevType)DevType::DEV_TYPE_910A2));
`

### Key HCOMM classes that MUST be mocked in UT

| Class/Method | Why | Pattern |
|-------------|-----|---------|
| UbConnLiteMgr::Get | Creates real UbConnLite via singleton | Mocker return stub RmaConnLite |
| HrtGetDeviceType | Queries real device type | Return DevType enum |
| RtsqBase::QuerySqBaseAddr | Accesses real SQ memory | Return mock buffer address |
| MirrorTaskManager::AddTaskInfo | Adds real task tracking | stubs().with(any()) |
| UbTransportLiteImpl::BuildNotifyWaitTask | Builds real notify wait | stubs() |
| UbTransportLiteImpl::BuildUbDbSendTask | Builds real DB send | stubs() |

## Common UT Helper Patterns

### BuildMinimalUbTransportLiteUniqueId (fast version — DEFAULT for most tests)

`cpp
std::vector<char> BuildMinimalUbTransportLiteUniqueId()
{
    BinaryStream binaryStream;
    u32 type = (u32)TransportType::UB;
    binaryStream << type;
    binaryStream << (u32)0; // notifyNum=0
    binaryStream << (u32)0; // bufferNum=0
    binaryStream << (u32)0; // connNum=0
    std::vector<char> liteData;
    binaryStream.Dump(liteData);
    return liteData;
}
`

### BuildUbTransportLiteUniqueId (full version — only for parsing tests)

`cpp
std::vector<char> BuildUbTransportLiteUniqueId()
{
    auto locNotify0 = GetNotifyUniqueId(1, 1);
    auto locNotify1 = GetNotifyUniqueId(2, 2);
    auto rmtNotify0 = GetRmtBufferUniqueId(1, 1, 1, 1);
    auto rmtNotify1 = GetRmtBufferUniqueId(2, 2, 2, 2);
    u32 notifyNum = 2;
    auto rmtBuffer0 = GetRmtBufferUniqueId(300, 200, 3, 3);
    auto rmtBuffer1 = GetRmtBufferUniqueId(300, 200, 4, 4);
    u32 bufferNum = 2;
    auto conn0 = GetConnUniqueId();
    u32 connNum = 1;
    BinaryStream binaryStream;
    u32 type = (u32)TransportType::UB;
    binaryStream << type << notifyNum << bufferNum << connNum;
    std::vector<char> data0;
    data0.insert(data0.end(), locNotify0.begin(), locNotify0.end());
    data0.insert(data0.end(), locNotify1.begin(), locNotify1.end());
    binaryStream << data0;
    std::vector<char> data1;
    data1.insert(data1.end(), rmtNotify0.begin(), rmtNotify0.end());
    data1.insert(data1.end(), rmtNotify1.begin(), rmtNotify1.end());
    binaryStream << data1;
    std::vector<char> data2;
    data2.insert(data2.end(), rmtBuffer0.begin(), rmtBuffer0.end());
    data2.insert(data2.end(), rmtBuffer1.begin(), rmtBuffer1.end());
    binaryStream << data2;
    std::vector<char> data4;
    data4.insert(data4.end(), conn0.begin(), conn0.end());
    binaryStream << data4;
    std::vector<char> liteData;
    binaryStream.Dump(liteData);
    return liteData;
}
`

## Decision Tree: When to Use Full vs Minimal uniqueId

`
Is the test verifying parsing/deserialization of transport data?
├── YES → Use BuildUbTransportLiteUniqueId (full) + mock UbConnLiteMgr::Get
│         Consider if the parsing test can be rewritten with direct NotifyLite/RmtUbBufLite assertions
├── NO → Is the test constructing MemTransportLite?
│   ├── YES → Use BuildMinimalUbTransportLiteUniqueId (zero counts)
│   │         + mock UbConnLiteMgr::Get as safety net
│   └── NO → No transport construction needed, standard test setup
`

## Workflow
1. Source analysis - scan headers, extract public API signatures
2. Coverage gap identification - compare existing UT vs source APIs
3. Test design - plan 5 test types per gap
4. **Performance check** - identify heavy constructor chains, plan mock strategy
5. Code generation - apply 7-rule mapping + performance patterns
6. CMake integration - update CMakeLists.txt
7. Static verification - check naming, 7-rule compliance, CMake, performance

## Agent Roles
- Coder: apply 7-rule mapping when writing test code (steps 4-6), MUST check performance patterns
- Reviewer: check 7-rule compliance, verify MOCKER targets exist, verify assertions match source, **CHECK execution time budget**

## References
Load from references/ directory:
- test_patterns.md - gtest/mockcpp patterns and naming conventions
- cmake_template.md - CMakeLists.txt incremental update rules
- stub_guide.md - stub infrastructure and MOCKER usage
- style_guide.md - code style essentials
- performance_patterns.md - UT performance optimization patterns (NEW)

## Templates
Use from templates/ directory:
- ut_test_class.cc - test class skeleton (7-rule structure)
- ut_main.cc - gtest main entry
- cmake_snippet.txt - CMakeLists incremental snippet
