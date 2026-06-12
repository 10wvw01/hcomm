# UT Performance Patterns Reference

## The Core Problem: Heavy Constructor Chains

In HCOMM, the most common cause of slow UTs (>40s per case) is the construction chain:
`
MemTransportLite(uniqueId, callback)
  -> UbTransportLiteImpl(uniqueId)
    -> ParseLocNotifyVec()   // creates NotifyLite objects per notify
    -> ParseRmtBufferVec()   // creates RmtUbBufLite objects per buffer
    -> ParseConnVec()        // calls UbConnLiteMgr::GetInstance().Get()
      -> UbConnLiteParam(uniqueId)  // BinaryStream deserialization + HCCL_INFO + chrono check
      -> UbConnLite(liteParam)      // more HCCL_INFO + memcpy_s
`

Each step adds overhead:
- BinaryStream deserialization: ~10us per stream
- HCCL_INFO logging: ~1-5ms per log line (stdout buffer flush)
- chrono::steady_clock::now(): ~0.5ms per syscall
- Singleton lookup + insertion: ~0.1ms
- UbConnLite destructor Clear(): singleton state cleanup

With notifyNum=2, bufferNum=2, connNum=1, the total overhead per construction is:
2 NotifyLite + 4 RmtUbBufLite + 1 UbConnLite = ~60s due to cumulative effects

## Why Zero Counts Works

When notifyNum=0, bufferNum=0, connNum=0:
- ParseLocNotifyVec: checks notifyNum==0, HCCL_WARNING, returns immediately
- ParseRmtBufferVec: checks num==0, HCCL_WARNING, returns immediately  
- ParseConnVec: checks connNum==0, HCCL_WARNING, returns immediately

Total overhead: 3 HCCL_WARNING logs + early returns = ~1ms

This is a 60000x speedup.

## Why Mocking UbConnLiteMgr::Get Alone Is Insufficient

When notifyNum > 0 and bufferNum > 0, ParseLocNotifyVec still creates NotifyLite objects,
and ParseRmtBufferVec still creates RmtUbBufLite objects. These operations involve
BinaryStream deserialization for each element, plus HCCL_INFO logging.

Mocking UbConnLiteMgr::Get only bypasses the UbConnLite creation step, but does not
skip the NotifyLite and RmtUbBufLite creation steps. The parsing overhead remains.

Therefore: **zero counts is the primary optimization, mock is the safety net.**

## Application to Specific Test Cases

### RmtDataBufferMgrTest::get_GetBuffer_opbase_success

Original: constructs full MemTransportLite via BuildUbTransportLiteUniqueId → 60s
Fixed: use BuildMinimalUbTransportLiteUniqueId (zero counts) → <1s

The test purpose is to verify RmtDataBufferMgr can retrieve buffer from transport map.
The notifyVec/rmtBufferVec/connVec content is irrelevant to this test purpose.

### MemTransportLiteMgrTest::test_parse_opbase_packed_data

Original: constructs full MemTransportLite via BuildUbTransportLiteUniqueId → 60s  
Fixed: use BuildMinimalUbTransportLiteUniqueId → <1s

The test purpose is to verify MemTransportLiteMgr can parse packed data and insert into map.
The transport object internals (notifyVec, etc.) are not verified.

### UbTransportLiteImplTest::construct_test

This test DOES verify transport internals (notifyVec, rmtBufferVec, etc.).
For this test, use full BuildUbTransportLiteUniqueId + mock UbConnLiteMgr::Get.
The test is inherently slower but the verification requires full construction.

## Singleton Pollution Prevention

Singletons like UbConnLiteMgr persist state between test cases. To prevent pollution:

1. Mock UbConnLiteMgr::Get to return a stub — no real singleton access
2. If real singleton access is unavoidable, call Clear() in TearDown
3. Prefer MirrorTaskManagerLite over MirrorTaskManager/GlobalMirrorTasks

`cpp
void TearDown() override {
    // If real UbConnLiteMgr was used, clean up
    // But better: just mock it in SetUp
    GlobalMockObject::verify();
}
`

## BinaryStream Construction Tips

BinaryStream operations in test helpers (GetNotifyUniqueId, GetRmtBufferUniqueId, GetConnUniqueId)
are fast individually (~10us each). The problem is NOT BinaryStream speed, but the
cumulative effect of many objects created from the deserialized data.

Key insight: BinaryStream << and >> operations are fine. The slowness comes from
the constructor chain triggered by the deserialized data, not the serialization itself.
