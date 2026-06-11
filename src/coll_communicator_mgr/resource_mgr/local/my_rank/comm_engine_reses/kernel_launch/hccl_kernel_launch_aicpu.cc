#include <thread>
#include <sstream>
#include <string>
#include <vector>

#include "hccl/hccl_launch.h"
#include "coll_alg_utils.h"
#include "acl/acl_rt.h"
#include "hccl_group.h"


#include "hccl_independent_common.h"

static HcclResult AicpuKernelLaunchDirect(HcclComm comm, const HcclKernelFuncInfo *funcInfo,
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
    uint32_t notifyNumOnMainThread;
    CHK_RET(HcclThreadAcquireWithStream(comm, COMM_ENGINE_CPU_TS, userStream, 3, &cpuTsThread));
    CHK_RET(HcclThreadExportToCommEngine(comm, 1, &cpuTsThread, COMM_ENGINE_AICPU_TS, &exportedAicpuTsThread));
    CHK_RET(HcclThreadExportToCommEngine(comm, 1, &aicpuThreadHandle, COMM_ENGINE_CPU_TS, &exportedCpuTsThread));
    CHK_RET(HcclGetNotifyNumInThread(comm, aicpuThreadHandle, COMM_ENGINE_AICPU_TS, notifyNumOnMainThread));

    CHK_RET(static_cast<HcclResult>(
        HcommThreadNotifyRecordOnThread(cpuTsThread, exportedCpuTsThread, notifyNumOnMainThread - 1))); // h2d record
    uint64_t beginTime = HcommGetProfilingSysCycleTime(); // AicpuKernel report start
    CHK_RET(LaunchNotifyWaitToThread(comm, unfoldStream, aicpuThreadHandle, notifyNumOnMainThread - 1)); // device wait
    CHK_RET(LaunchP2pExec(comm, unfoldStream, funcInfo, args, argSize, aicpuThreadHandle)); // device run task
    CHK_RET(LaunchNotifyRecordToThread(comm, unfoldStream, aicpuThreadHandle, exportedAicpuTsThread, 0)); // d2h record
    const char *kernelNameCStr = funcInfo->kernelFuncName;
    HcclResult ret1 = HcclReportAicpuKernel(comm, beginTime, kernelNameCStr); // AicpuKernel report end
    if (ret1 != HCCL_SUCCESS) {
        HCCL_ERROR("[AicpuKernelLaunchDirect] HcclReportAicpuKernel failed, beginTime %lu, kernelName %s, ret %d ",
            beginTime, kernelNameCStr, ret);
        return ret1;
    }
    CHK_RET(static_cast<HcclResult>(HcommThreadNotifyWaitOnThreadWithDefaultTimeout(cpuTsThread, 0))); // host wait

    return HCCL_SUCCESS;
}

HcclResult HcclAicpuKernelLaunch(HcclComm comm, const HcclOpDesc *opInfo, const HcclKernelFuncInfo *funcInfo,
    ThreadHandle aicpuThreadHandle, aclrtStream userStream);
{
    CHK_PTR_NULL(comm);
    CHK_PTR_NULL(userStream);
    CHK_PTR_NULL(funcInfo);

    uint32_t argSize = funcInfo->argSize;
    void *args = funcInfo->args;

    if (argSize > 0 && args == nullptr) {
        HCCL_ERROR("[HcclAicpuKernelLaunch] args is null but argSize[%u] > 0", argSize);
        return HCCL_E_PTR;
    }

    HCCL_INFO("[HcclAicpuKernelLaunch] opDescType[%u], kernelSo[%s], kernelFuncName[%s], argSize[%u], "
              "aicpuThreadHandle[%lu], hcclGroupDepth[%d]",
        opInfo->opDescType, funcInfo->kernelSo, funcInfo->kernelFuncName, argSize, aicpuThreadHandle, hcclGroupDepth);

    if (hcclGroupDepth > 0) {
        HCCL_INFO("[HcclAicpuKernelLaunch] group mode, add p2p task hcclGroupDepth[%d]", hcclGroupDepth);
        HcclP2pTask task;
        task.desc = opInfo->p2p;
        task.stream = opInfo->p2p.unfoldStream;
        task.funcInfo.kernelSoName = funcInfo->kernelSoName;
        task.funcInfo.kernelFuncName = funcInfo->kernelFuncName;
        memcpy_s(task.args, MAX_ARG_SIZE, args, argSize);
        task.argSize = argSize;
        task.usrStream = userStream;
        CHK_RET(HcclGroupAddP2pTaskV2(comm, task, opInfo->p2p));
        return HCCL_SUCCESS;
    }

    return AicpuKernelLaunchDirect(comm, funcInfo, aicpuThreadHandle, opInfo->p2p.unfoldStream, userStream);
}

// 放到kernel launch的地方
static HcclResult LaunchNotifyRecordToThread(
    HcclComm comm, aclrtStream unfoldStream, ThreadHandle srcThread, ThreadHandle dstThread, uint32_t dstNotifyIdx)
{
    aclrtFuncHandle funcHandle;
    aclrtArgsHandle argsHandle;
    std::string kernelName = "RunAicpuNotifyRecord";

    // 1. 获取 function handle
    hccl::hcclComm *hcclComm = static_cast<hccl::hcclComm *>(comm);
    auto binKernelHandle = hcclComm->GetBinHandle();
    aclError ret = aclrtBinaryGetFunction(binKernelHandle, kernelName.c_str(), &funcHandle);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR(
            "[aclrtBinaryGetFunction]errNo[0x%016llx] get func handle failed, kernelName:%s", ret, kernelName.c_str()),
        HCCL_E_RUNTIME);

    // 2. 初始化 args handle
    ret = aclrtKernelArgsInit(funcHandle, &argsHandle);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR("[aclrtKernelArgsInit]errNo[0x%016llx] args init failed, kernelName:%s", ret, kernelName.c_str()),
        HCCL_E_RUNTIME);

    // 3. 准备参数并 append
    ThreadNotifyRecordParam param;
    param.thread = srcThread;
    param.dstThread = dstThread;
    param.dstNotifyIdx = dstNotifyIdx;
    aclrtParamHandle paraHandle;
    ret = aclrtKernelArgsAppend(argsHandle, &param, sizeof(ThreadNotifyRecordParam), &paraHandle);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR(
            "[aclrtKernelArgsAppend]errNo[0x%016llx] args append failed, kernelName:%s", ret, kernelName.c_str()),
        HCCL_E_RUNTIME);

    // 4. finalize args
    ret = aclrtKernelArgsFinalize(argsHandle);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR(
            "[aclrtKernelArgsFinalize]errNo[0x%016llx] args finalize failed, kernelName:%s", ret, kernelName.c_str()),
        HCCL_E_RUNTIME);

    // 5. 下发 kernel
    aclrtLaunchKernelCfg cfg;
    aclrtLaunchKernelAttr attr;
    attr.id = ACL_RT_LAUNCH_KERNEL_ATTR_TIMEOUT;
    attr.value.timeout = NOTIFY_DEFAULT_WAIT_TIME;
    cfg.numAttrs = 1;
    cfg.attrs = &attr;
    constexpr u32 numBlocks = 1;

    ret = aclrtLaunchKernelWithConfig(funcHandle, numBlocks, unfoldStream, &cfg, argsHandle, nullptr);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR("[aclrtLaunchKernelWithConfig]errNo[0x%016llx] launch kernel failed, "
                   "kernelName:%s",
            ret, kernelName.c_str()),
        HCCL_E_RUNTIME);

    return HCCL_SUCCESS;
}

static HcclResult LaunchNotifyWaitToThread(
    HcclComm comm, aclrtStream unfoldStream, ThreadHandle srcThread, uint32_t dstNotifyIdx)
{
    aclrtFuncHandle funcHandle;
    aclrtArgsHandle argsHandle;
    std::string kernelName = "RunAicpuNotifyWait";
    // 1. 获取 function handle
    hccl::hcclComm *hcclComm = static_cast<hccl::hcclComm *>(comm);
    auto binKernelHandle = hcclComm->GetBinHandle();
    aclError ret = aclrtBinaryGetFunction(binKernelHandle, kernelName.c_str(), &funcHandle);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR("[aclrtBinaryGetFunction]errNo[0x%016llx] get func handle failed, "
                   "kernelName:%s",
            ret, kernelName.c_str()),
        HCCL_E_RUNTIME);

    // 2. 初始化 args handle
    ret = aclrtKernelArgsInit(funcHandle, &argsHandle);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR("[aclrtKernelArgsInit]errNo[0x%016llx] args init failed, kernelName:%s", ret, kernelName.c_str()),
        HCCL_E_RUNTIME);

    // 3. 准备参数并 append
    ThreadNotifyWaitParam param;
    param.thread = srcThread;
    param.notifyIdx = dstNotifyIdx;
    param.timeOut = HOST_NOTIFY_WAIT_TIMEOUT_MS;
    aclrtParamHandle paraHandle;
    ret = aclrtKernelArgsAppend(argsHandle, &param, sizeof(ThreadNotifyWaitParam), &paraHandle);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR(
            "[aclrtKernelArgsAppend]errNo[0x%016llx] args append failed, kernelName:%s", ret, kernelName.c_str()),
        HCCL_E_RUNTIME);

    // 4. finalize args
    ret = aclrtKernelArgsFinalize(argsHandle);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR(
            "[aclrtKernelArgsFinalize]errNo[0x%016llx] args finalize failed, kernelName:%s", ret, kernelName.c_str()),
        HCCL_E_RUNTIME);

    // 5. 下发 kernel
    aclrtLaunchKernelCfg cfg;
    aclrtLaunchKernelAttr attr;
    attr.id = ACL_RT_LAUNCH_KERNEL_ATTR_TIMEOUT;
    attr.value.timeout = NOTIFY_DEFAULT_WAIT_TIME;
    cfg.numAttrs = 1;
    cfg.attrs = &attr;
    constexpr u32 numBlocks = 1;

    ret = aclrtLaunchKernelWithConfig(funcHandle, numBlocks, unfoldStream, &cfg, argsHandle, nullptr);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR("[aclrtLaunchKernelWithConfig]errNo[0x%016llx] launch kernel failed, "
                   "kernelName:%s",
            ret, kernelName.c_str()),
        HCCL_E_RUNTIME);

    return HCCL_SUCCESS;
}

static HcclResult LaunchP2pExec(HcclComm comm, aclrtStream unfoldStream, const HcclKernelFuncInfo *funcInfo, const void *funcArgs,
    uint32_t argSize, ThreadHandle sendRecvStream)
{
    aclrtFuncHandle funcHandle;
    aclrtArgsHandle argsHandle;
    // 1. 获取 function handle
    hccl::hcclComm* hcclComm = static_cast<hccl::hcclComm *>(comm);
    auto binKernelHandle = hcclComm->GetBinHandle();
    aclError ret = aclrtBinaryGetFunction(binKernelHandle, funcInfo->kernelFuncName, &funcHandle);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR("[aclrtBinaryGetFunction]errNo[0x%016llx] get func handle failed, kernelName:%s",
            ret, funcInfo->kernelFuncName), HCCL_E_RUNTIME);

    // 2. 初始化 args handle
    ret = aclrtKernelArgsInit(funcHandle, &argsHandle);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR("[aclrtKernelArgsInit]errNo[0x%016llx] args init failed, kernelName:%s",
            ret, funcInfo->kernelFuncName), HCCL_E_RUNTIME);

    // 3. 准备参数并 append
    P2pParam params;
    params.sendRecvStream = sendRecvStream;
    memset(params.opParams, 0, MAX_ARG_SIZE);
    memcpy_s(params.opParams, MAX_ARG_SIZE, funcArgs, argSize);

    aclrtParamHandle paraHandle;
    ret = aclrtKernelArgsAppend(argsHandle, &params, sizeof(P2pParam), &paraHandle);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR("[aclrtKernelArgsAppend]errNo[0x%016llx] args append failed, kernelName:%s",
            ret, funcInfo->kernelFuncName), HCCL_E_RUNTIME);

    // 4. finalize args
    ret = aclrtKernelArgsFinalize(argsHandle);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR("[aclrtKernelArgsFinalize]errNo[0x%016llx] args finalize failed, kernelName:%s",
            ret, funcInfo->kernelFuncName), HCCL_E_RUNTIME);

    // 5. 下发 kernel
    aclrtLaunchKernelCfg cfg;
    aclrtLaunchKernelAttr attr;
    attr.id = ACL_RT_LAUNCH_KERNEL_ATTR_TIMEOUT;
    attr.value.timeout = NOTIFY_DEFAULT_WAIT_TIME;
    cfg.numAttrs = 1;
    cfg.attrs = &attr;
    constexpr u32 numBlocks = 1;

    ret = aclrtLaunchKernelWithConfig(funcHandle, numBlocks, unfoldStream, &cfg, argsHandle, nullptr);
    CHK_PRT_RET(ret != ACL_SUCCESS, HCCL_ERROR("[aclrtLaunchKernelWithConfig]errNo[0x%016llx] launch kernel failed, "
            "kernelName:%s", ret, funcInfo->kernelFuncName), HCCL_E_RUNTIME);

    return HCCL_SUCCESS;
}

HcclResult groupLaunchA5()
{
    HCCL_INFO("[groupLaunchA5] to the start hcclGroupCommListV2.size[%u]", hcclGroupCommListV2.size());
    constexpr u32 hostNotifyWaitTime = HOST_NOTIFY_WAIT_TIMEOUT_MS;

    for (HcclComm comm : hcclGroupCommListV2) {
        hccl::hcclComm *hcclComm = static_cast<hccl::hcclComm *>(comm);
        CollComm *collComm = hcclComm->GetCollComm();
        CHK_PTR_NULL(collComm);
        /*新建send/recv流*/
        ThreadHandle aicpuSendThread = 0, aicpuRecvThread = 0;
        CHK_RET(HcclThreadAcquire(comm, COMM_ENGINE_AICPU_TS, 1, 1, &aicpuSendThread));
        CHK_RET(HcclThreadAcquire(comm, COMM_ENGINE_AICPU_TS, 1, 1, &aicpuRecvThread));
        std::vector<HcclP2pTask> sortedSendQue;
        std::vector<HcclP2pTask> sortedRecvQue;
        CHK_RET(HcclP2pTaskSchedule(comm, sortedSendQue, sortedRecvQue));

        for (auto task: sortedSendQue) {
            printP2pTask(task, "sortedSend");
        }

        for (auto task: sortedRecvQue) {
            printP2pTask(task, "sortedRecv");
        }

        std::string sortSendList = rankQueToString(sortedSendQue);
        HCCL_DEBUG("send dst rank list:[%s]", sortSendList.c_str());

        std::string sortRecvList = rankQueToString(sortedRecvQue);
        HCCL_DEBUG("recv dst rank list:[%s]", sortRecvList.c_str());

        aclrtStream unfoldStream = nullptr;
        ThreadHandle cpuTsThread = 0;
        ThreadHandle exportedAicpuTsThread = 0;
        ThreadHandle exportedCpuTsSendThread = 0;
        ThreadHandle exportedCpuTsRecvThread = 0;
        if (!sortedSendQue.empty()) {
            unfoldStream = sortedSendQue[0].stream;
            collComm->plannerV2->usrStream = sortedSendQue[0].usrStream;
        } else if (!sortedRecvQue.empty()) {
            unfoldStream = sortedRecvQue[0].stream;
            collComm->plannerV2->usrStream = sortedRecvQue[0].usrStream;
        } else {
            continue;
        }
        CHK_RET(HcclThreadAcquireWithStream(comm, COMM_ENGINE_CPU_TS, collComm->plannerV2->usrStream, 3, &cpuTsThread));
        CHK_RET(HcclThreadExportToCommEngine(comm, 1, &cpuTsThread, COMM_ENGINE_AICPU_TS, &exportedAicpuTsThread));

        CHK_RET(HcclThreadExportToCommEngine(comm, 1, &aicpuSendThread, COMM_ENGINE_CPU_TS, &exportedCpuTsSendThread));
        CHK_RET(HcclThreadExportToCommEngine(comm, 1, &aicpuRecvThread, COMM_ENGINE_CPU_TS, &exportedCpuTsRecvThread));
        CHK_RET(static_cast<HcclResult>(HcommThreadNotifyRecordOnThread(cpuTsThread, exportedCpuTsSendThread, 0)));
        CHK_RET(static_cast<HcclResult>(HcommThreadNotifyRecordOnThread(cpuTsThread, exportedCpuTsRecvThread, 0)));

        // 下发wait kernel
        CHK_RET(LaunchNotifyWaitToThread(comm, unfoldStream, aicpuSendThread, 0, "RunAicpuNotifyWait"));
        CHK_RET(LaunchNotifyWaitToThread(comm, unfoldStream, aicpuRecvThread, 0, "RunAicpuNotifyWait"));

        /*待定，最好还是send/recv交替着发*/
        // for (const auto &task : sortedSendQue) {
        //     CHK_RET(LaunchP2pExec(
        //         comm, task.stream, task.funcInfo, task.args, task.argSize, aicpuSendThread));
        // }

        // for (const auto &task : sortedRecvQue) {
        //     CHK_RET(LaunchP2pExec(
        //         comm, task.stream, task.funcInfo, task.args, task.argSize, aicpuRecvThread));
        // }

        // Send/Recv交替执行以避免死锁
        size_t sendIdx = 0;
        size_t recvIdx = 0;
        while (sendIdx < sortedSendQue.size() || recvIdx < sortedRecvQue.size()) {
            if (sendIdx < sortedSendQue.size()) {
                CHK_RET(LaunchP2pExec(comm, sortedSendQue[sendIdx].stream, &sortedSendQue[sendIdx].funcInfo,
                    sortedSendQue[sendIdx].args, sortedSendQue[sendIdx].argSize, aicpuSendThread));
                sendIdx++;
            }
            if (recvIdx < sortedRecvQue.size()) {
                CHK_RET(LaunchP2pExec(comm, sortedRecvQue[recvIdx].stream, &sortedRecvQue[recvIdx].funcInfo,
                    sortedRecvQue[recvIdx].args, sortedRecvQue[recvIdx].argSize, aicpuRecvThread));
                recvIdx++;
            }
        }

        // 下发record kernel
        CHK_RET(LaunchNotifyRecordToThread(
            comm, unfoldStream, aicpuSendThread, exportedAicpuTsThread, 1, "RunAicpuNotifyRecord"));
        CHK_RET(LaunchNotifyRecordToThread(
            comm, unfoldStream, aicpuRecvThread, exportedAicpuTsThread, 2, "RunAicpuNotifyRecord"));

        CHK_RET(static_cast<HcclResult>(HcommThreadNotifyWaitOnThread(cpuTsThread, 1, hostNotifyWaitTime)));
        CHK_RET(static_cast<HcclResult>(HcommThreadNotifyWaitOnThread(cpuTsThread, 2, hostNotifyWaitTime)));
    }

    // 流同步
    for (HcclComm comm : hcclGroupCommListV2) {
        hccl::hcclComm *hcclComm = static_cast<hccl::hcclComm *>(comm);
        CollComm *collComm = hcclComm->GetCollComm();
        CHK_PTR_NULL(collComm);
        if (collComm->plannerV2 != nullptr) {
            CHK_RET(hcclStreamSynchronize(collComm->plannerV2->usrStream));
        }
    }

    hcclP2pTaskNums = 0;
    return HCCL_SUCCESS;
}