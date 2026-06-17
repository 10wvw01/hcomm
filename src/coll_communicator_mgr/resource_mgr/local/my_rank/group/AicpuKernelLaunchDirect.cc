#include "hccl_independent_common.h"
static HcclResult AicpuKernelLaunchDirect(HcclComm comm, HcclOpDesc opInfo, HcclKernelFuncInfo funcInfo,
    ThreadHandle aicpuThreadHandle, aclrtStream unfoldStream, aclrtStream userStream)
{
    CHK_PTR_NULL(comm);
    CHK_PTR_NULL(unfoldStream);
    CHK_PTR_NULL(userStream);
    void *args = funcInfo->args;
    uint32_t argSize = funcInfo->argSize;
    if (argSize > 0 && args == nullptr) {
        HCCL_ERROR("[AicpuKernelLaunchDirect] args is null but argSize[%u] > 0", argSize);
        return HCCL_E_PTR;
    }
    ThreadHandle cpuTsThread{0};
    ThreadHandle exportedAicpuTsThread{0};
    ThreadHandle exportedCpuTsThread{0};
    CHK_RET(HcclThreadAcquireWithStream(comm, COMM_ENGINE_CPU_TS, userStream, 3, &cpuTsThread));
    CHK_RET(HcclThreadExportToCommEngine(comm, 1, &cpuTsThread, COMM_ENGINE_AICPU_TS, &exportedAicpuTsThread));
    CHK_RET(HcclThreadExportToCommEngine(comm, 1, &aicpuThreadHandle, COMM_ENGINE_CPU_TS, &exportedCpuTsThread));
    uint32_t notifyNumOnMainThread;
    CHK_RET(HcclGetNotifyNumInThread(comm, aicpuThreadHandle, COMM_ENGINE_AICPU_TS, notifyNumOnMainThread));

    CHK_RET(static_cast<HcclResult>(
        HcommThreadNotifyRecordOnThread(cpuTsThread, exportedCpuTsThread, notifyNumOnMainThread - 1))); // h2d record
    uint64_t beginTime = HcommGetProfilingSysCycleTime(); // AicpuKernel report start
    CHK_RET(LaunchNotifyWaitToThread(
        comm, unfoldStream, aicpuThreadHandle, notifyNumOnMainThread - 1, "RunAicpuNotifyWait")); // device wait
    CHK_RET(LaunchP2pExec(comm, unfoldStream, funcInfo, args, argSize, aicpuThreadHandle));       // device run task
    CHK_RET(LaunchNotifyRecordToThread(
        comm, unfoldStream, aicpuThreadHandle, exportedAicpuTsThread, 0, "RunAicpuNotifyRecord")); // d2h record
    const char *kernelNameCStr = funcInfo.kernelFuncName;
    HcclResult ret1 = HcclReportAicpuKernel(comm, beginTime, kernelNameCStr); // AicpuKernel report end
    if (ret1 != HCCL_SUCCESS) {
        HCCL_ERROR(
            "[HcclAicpuKernelEntranceLaunch] HcclReportAicpuKernel failed, beginTime %lu, kernelNameCStr %s, ret %d ",
            beginTime, kernelNameCStr, ret);
        return ret1;
    }
    CHK_RET(static_cast<HcclResult>(HcommThreadNotifyWaitOnThreadWithDefaultTimeout(cpuTsThread, 0))); // host wait

    return HCCL_SUCCESS;
}