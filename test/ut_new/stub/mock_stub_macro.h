#ifndef MOCK_STUB_MACRO_H
#define MOCK_STUB_MACRO_H

#define ACL_MOCK_CALL(func, ...)    (g_mockAclRt ? g_mockAclRt->func(__VA_ARGS__) : ACL_SUCCESS)
#define HCCL_MOCK_CALL(func, ...)   (g_mockRuntime ? g_mockRuntime->func(__VA_ARGS__) : HCCL_SUCCESS)
#define CSEC_MOCK_CALL(func, ...)   (g_mockCSec ? g_mockCSec->func(__VA_ARGS__) : EOK)
#define HAL_MOCK_CALL(func, ...)    (g_mockHal ? g_mockHal->func(__VA_ARGS__) : HCCL_SUCCESS)
#define DLOG_MOCK_CALL(func, ...)   (g_mockDlog ? g_mockDlog->func(__VA_ARGS__) : 0)
#define SAL_MOCK_CALL(func, ...)    (g_mockSal ? g_mockSal->func(__VA_ARGS__) : HCCL_SUCCESS)
#define MSPROF_MOCK_CALL(func, ...) (g_mockMsprof ? g_mockMsprof->func(__VA_ARGS__) : 0)
#define MMPA_MOCK_CALL(func, ...)   (g_mockMmpa ? g_mockMmpa->func(__VA_ARGS__) : 0)
#define METDEF_MOCK_CALL(func, ...) (g_mockMetadef ? g_mockMetadef->func(__VA_ARGS__) : HCCL_SUCCESS)

#endif
