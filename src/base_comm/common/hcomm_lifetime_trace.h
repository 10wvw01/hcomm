/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * Debug helper: trace static/object ctor/dtor order to stderr (survives plog loss on coredump).
 *
 * Enable at runtime (no rebuild needed if compiled in):
 *   export HCCL_LIFETIME_TRACE=1
 *
 * Optional filter (comma-separated substring match on tag):
 *   export HCCL_LIFETIME_TRACE_FILTER=RdmaHandleManager,CollComm,HcclInfoTag
 *
 * Common tags (substring-filterable):
 *   Infra: RdmaHandleManager, SocketHandleManager, HostSocketHandleManager,
 *          HccpHdcManager, HccpPeerManager, HccpTlvHdcManager, InnerNetDevManager,
 *          TpManager, DpuNotifyManager, SocketMgr, ServerSocketMgr, ServerSocketManager,
 *          EndpointMonitor, GlobalNetDevMgr, HcommResMgr
 *   Comm:  CollComm, CollCommMgr, hcclComm, HcclCommunicator, CommunicatorImpl,
 *          MyRank, EndpointMgr, HcclCommInfoCtxV2, CommManager, HcclInfoTag,
 *          GetOpHcomInfo, UbLocalNotify, AicpuTsUrmaChannel
 *   DFX:   ClusterMonitor, HcclTaskAbortHandler, TaskAbortHandler, TaskExceptionHost
 *   Static:g_ChannelMap, ChannelProcess, SocketProcess
 *   Events: OnDeviceResetPre, ::DestroyAll, ::DeInit
 */
#ifndef HCOMM_LIFETIME_TRACE_H
#define HCOMM_LIFETIME_TRACE_H

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#if defined(__linux__)
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace hcomm {
namespace lifetime_trace {

inline long GetTid()
{
#if defined(__linux__)
    return static_cast<long>(syscall(SYS_gettid));
#else
    return 0;
#endif
}

inline bool IsEnabled()
{
    static int enabled = -1;
    if (enabled >= 0) {
        return enabled == 1;
    }
    const char *env = std::getenv("HCCL_LIFETIME_TRACE");
    enabled = (env != nullptr && env[0] != '\0' && env[0] != '0') ? 1 : 0;
    return enabled == 1;
}

inline bool TagMatchesFilter(const char *tag)
{
    const char *filter = std::getenv("HCCL_LIFETIME_TRACE_FILTER");
    if (filter == nullptr || filter[0] == '\0') {
        return true;
    }
    const char *cursor = filter;
    while (*cursor != '\0') {
        const char *comma = std::strchr(cursor, ',');
        const size_t len = (comma == nullptr) ? std::strlen(cursor) : static_cast<size_t>(comma - cursor);
        if (len > 0) {
            char token[256];
            const size_t copyLen = (len < sizeof(token) - 1) ? len : sizeof(token) - 1;
            (void)std::memcpy(token, cursor, copyLen);
            token[copyLen] = '\0';
            if (std::strstr(tag, token) != nullptr) {
                return true;
            }
        }
        if (comma == nullptr) {
            break;
        }
        cursor = comma + 1;
    }
    return false;
}

inline void Log(const char *phase, const char *tag, const void *self, int extra = -1)
{
    if (!IsEnabled() || !TagMatchesFilter(tag)) {
        return;
    }

    struct timespec ts {};
    (void)clock_gettime(CLOCK_REALTIME, &ts);

    static std::atomic<uint64_t> seq{0};
    const uint64_t order = ++seq;
    const long tid = GetTid();
    const long pid = static_cast<long>(getpid());

    if (extra >= 0) {
        (void)fprintf(stderr,
            "[HCCL_LIFE] pid=%ld tid=%ld ts=%ld.%09ld seq=%llu phase=%-11s tag=%-28s self=%p extra=%d\n",
            pid, tid, ts.tv_sec, ts.tv_nsec, static_cast<unsigned long long>(order), phase, tag, self, extra);
    } else {
        (void)fprintf(stderr,
            "[HCCL_LIFE] pid=%ld tid=%ld ts=%ld.%09ld seq=%llu phase=%-11s tag=%-28s self=%p\n",
            pid, tid, ts.tv_sec, ts.tv_nsec, static_cast<unsigned long long>(order), phase, tag, self);
    }
    (void)fflush(stderr);
}

struct StaticAnchor {
    explicit StaticAnchor(const char *name) : name_(name)
    {
        Log("STATIC_INIT", name_, this);
    }
    ~StaticAnchor()
    {
        Log("STATIC_DTOR", name_, this);
    }
    const char *name_;
};

} // namespace lifetime_trace
} // namespace hcomm

#define HCOMM_LIFETIME_CTOR(tag, self) \
    ::hcomm::lifetime_trace::Log("CTOR", (tag), (self))

#define HCOMM_LIFETIME_DTOR(tag, self) \
    ::hcomm::lifetime_trace::Log("DTOR", (tag), (self))

#define HCOMM_LIFETIME_DTOR_EXTRA(tag, self, extra) \
    ::hcomm::lifetime_trace::Log("DTOR", (tag), (self), (extra))

#define HCOMM_LIFETIME_EVENT(phase, tag) \
    ::hcomm::lifetime_trace::Log((phase), (tag), nullptr)

#define HCOMM_LIFETIME_EVENT_EXTRA(phase, tag, extra) \
    ::hcomm::lifetime_trace::Log((phase), (tag), nullptr, (extra))

#define HCOMM_LIFETIME_STATIC_ANCHOR(varName, label) \
    static ::hcomm::lifetime_trace::StaticAnchor varName(label)

#endif // HCOMM_LIFETIME_TRACE_H
