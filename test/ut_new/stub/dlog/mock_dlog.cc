#include "mock_dlog.h"
#include "mock_stub_macro.h"

thread_local MockDlog *g_mockDlog = nullptr;

extern "C" {

int32_t CheckLogLevel(int32_t moduleId, int32_t logLevel)
{
    return DLOG_MOCK_CALL(CheckLogLevel, moduleId, logLevel);
}

int32_t dlog_getlevel(int32_t moduleId, int32_t *enableEvent)
{
    if (g_mockDlog) return g_mockDlog->dlog_getlevel(moduleId, enableEvent);
    if (enableEvent) *enableEvent = 0;
    return 3;
}

int32_t dlog_setlevel(int32_t moduleId, int32_t level, int32_t enableEvent)
{
    return DLOG_MOCK_CALL(dlog_setlevel, moduleId, level, enableEvent);
}

void DlogRecord(int32_t moduleId, int32_t level, const char *fmt, ...)
{
    (void)moduleId;
    (void)level;
    (void)fmt;
}

void DlogFlush(void)
{
}

int32_t DlogSetAttr(void *logAttrInfo)
{
    (void)logAttrInfo;
    return 0;
}

void DlogVaList(int32_t moduleId, int32_t level, const char *fmt, va_list list)
{
    (void)moduleId;
    (void)level;
    (void)fmt;
    (void)list;
}

} // extern "C"
