#include "mock_mmpa.h"
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>

thread_local MockMmpa *g_mockMmpa = nullptr;

extern "C" {

int mmGetEnv(const char *name, char *value, size_t len)
{
    if (g_mockMmpa) return g_mockMmpa->mmGetEnv(name, value, len);
    const char *val = std::getenv(name);
    if (val == nullptr || value == nullptr || len == 0) return -1;
    size_t valLen = strlen(val);
    if (valLen >= len) return -1;
    strncpy(value, val, len);
    return 0;
}

void *mmDlopen(const char *fileName, int mode)
{
    if (g_mockMmpa) return g_mockMmpa->mmDlopen(fileName, mode);
    return dlopen(fileName, mode);
}

void *mmDlsym(void *handle, const char *funcName)
{
    if (g_mockMmpa) return g_mockMmpa->mmDlsym(handle, funcName);
    return dlsym(handle, funcName);
}

int mmDlclose(void *handle)
{
    if (g_mockMmpa) return g_mockMmpa->mmDlclose(handle);
    return dlclose(handle);
}

} // extern "C"
