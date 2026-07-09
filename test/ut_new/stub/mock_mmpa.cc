#include "mock_mmpa.h"
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <pthread.h>

MockMmpa *g_mockMmpa = nullptr;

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

int mmCreateTask(void *task, void *attr, void *(*startRoutine)(void *), void *arg)
{
    if (g_mockMmpa) return g_mockMmpa->mmCreateTask(task, attr, startRoutine, arg);
    return pthread_create(static_cast<pthread_t *>(task), static_cast<pthread_attr_t *>(attr), startRoutine, arg);
}

int mmJoinTask(void *task, void **retval)
{
    if (g_mockMmpa) return g_mockMmpa->mmJoinTask(task, retval);
    return pthread_join(*static_cast<pthread_t *>(task), retval);
}

int mmMutexInit(void *mutex)
{
    if (g_mockMmpa) return g_mockMmpa->mmMutexInit(mutex);
    return pthread_mutex_init(static_cast<pthread_mutex_t *>(mutex), nullptr);
}

int mmMutexDestroy(void *mutex)
{
    if (g_mockMmpa) return g_mockMmpa->mmMutexDestroy(mutex);
    return pthread_mutex_destroy(static_cast<pthread_mutex_t *>(mutex));
}

int mmMutexLock(void *mutex)
{
    if (g_mockMmpa) return g_mockMmpa->mmMutexLock(mutex);
    return pthread_mutex_lock(static_cast<pthread_mutex_t *>(mutex));
}

int mmMutexUnlock(void *mutex)
{
    if (g_mockMmpa) return g_mockMmpa->mmMutexUnlock(mutex);
    return pthread_mutex_unlock(static_cast<pthread_mutex_t *>(mutex));
}

} // extern "C"
