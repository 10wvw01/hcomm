#include "mock_sal.h"
#include <chrono>
#include <unistd.h>
#include <cstdlib>
#include <cstring>

thread_local MockSal *g_mockSal = nullptr;

std::string SalGetEnv(const char *name)
{
    if (g_mockSal) return g_mockSal->SalGetEnv(name);
    const char *val = std::getenv(name);
    return val ? std::string(val) : std::string();
}

s64 SalGetSysTime()
{
    if (g_mockSal) return g_mockSal->SalGetSysTime();
    auto now = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::microseconds>(now.time_since_epoch()).count();
}

s32 SalGetPid()
{
    if (g_mockSal) return g_mockSal->SalGetPid();
    return static_cast<s32>(getpid());
}

s32 SalGetTid()
{
    if (g_mockSal) return g_mockSal->SalGetTid();
    return static_cast<s32>(getpid());
}

HcclResult SalGetUniqueId(char *salUniqueId, int maxLen)
{
    if (g_mockSal) return g_mockSal->SalGetUniqueId(salUniqueId, maxLen);
    if (salUniqueId && maxLen > 0) {
        memset(salUniqueId, 0, maxLen);
    }
    return HCCL_SUCCESS;
}

HcclResult SalGetCurrentTimestamp(u64 &timestamp)
{
    if (g_mockSal) return g_mockSal->SalGetCurrentTimestamp(&timestamp);
    auto now = std::chrono::steady_clock::now();
    timestamp = static_cast<u64>(std::chrono::duration_cast<std::chrono::microseconds>(now.time_since_epoch()).count());
    return HCCL_SUCCESS;
}

void SaluSleep(u32 usec)
{
    usleep(usec);
}

void SalSleep(u32 sec)
{
    sleep(sec);
}
