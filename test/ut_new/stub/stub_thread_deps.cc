#include "log.h"
#include "cpu_ts_thread.h"
#include "aicpu_ts_thread.h"
#include "aicpu_launch_manager.h"
#include "dlprof_function.h"
#include "mem_device_pub.h"
#include "local_notify.h"
#include "aicpu_ts_thread_interface.h"

namespace hccl {

class LocalNotifyImpl {
public:
    LocalNotifyImpl() = default;
    ~LocalNotifyImpl() = default;
};

}

bool HcclCheckLogLevel(int logType, int moduleId)
{
    return false;
}

bool IsErrorToWarn()
{
    return false;
}

namespace hccl {

CpuTsThread::CpuTsThread(rtStream_t rtStream, uint32_t notifyNum, const NotifyLoadType notifyLoadType)
    : Thread() {}

CpuTsThread::CpuTsThread(StreamType streamType, uint32_t notifyNum, const NotifyLoadType notifyLoadType)
    : Thread() {}

CpuTsThread::~CpuTsThread() {}

HcclResult CpuTsThread::Init() { return HCCL_SUCCESS; }
HcclResult CpuTsThread::DeInit() { return HCCL_SUCCESS; }
std::string &CpuTsThread::GetUniqueId() { static std::string s; return s; }
uint32_t CpuTsThread::GetNotifyNum() const { return 0; }
LocalNotify *CpuTsThread::GetNotify(uint32_t index) const { return nullptr; }
HcclResult CpuTsThread::SupplementNotify(uint32_t notifyNum) { return HCCL_SUCCESS; }
bool CpuTsThread::IsDeviceA5() const { return false; }
Stream *CpuTsThread::GetStream() const { return nullptr; }
void *CpuTsThread::GetStreamLitePtr() const { return nullptr; }
void CpuTsThread::LaunchTask() const {}
void CpuTsThread::TryLaunchTask() const {}
HcclResult CpuTsThread::LocalNotifyRecord(uint32_t notifyId) const { return HCCL_SUCCESS; }
HcclResult CpuTsThread::LocalNotifyWait(uint32_t notifyId) const { return HCCL_SUCCESS; }
HcclResult CpuTsThread::LocalNotifyRecord(ThreadHandle dstThread, uint32_t dstNotifyIdx) const { return HCCL_SUCCESS; }
HcclResult CpuTsThread::LocalNotifyWait(uint32_t notifyIdx, uint32_t timeOut) const { return HCCL_SUCCESS; }
HcclResult CpuTsThread::LocalCopy(void *dst, const void *src, uint64_t sizeByte) const { return HCCL_SUCCESS; }
HcclResult CpuTsThread::LocalReduce(void *dst, const void *src, uint64_t sizeByte, HcommDataType dataType, HcommReduceOp reduceOp) const { return HCCL_SUCCESS; }
bool CpuTsThread::GetMaster() const { return false; }
void CpuTsThread::SetIsMaster(bool isMaster) {}

AicpuTsThread::AicpuTsThread(StreamType streamType, uint32_t notifyNum, const NotifyLoadType notifyLoadType)
    : Thread() {}

AicpuTsThread::AicpuTsThread(const std::string &uniqueIdStr)
    : Thread() {}

AicpuTsThread::~AicpuTsThread() {}

HcclResult AicpuTsThread::Init() { return HCCL_SUCCESS; }
HcclResult AicpuTsThread::DeInit() { return HCCL_SUCCESS; }
std::string &AicpuTsThread::GetUniqueId() { static std::string s; return s; }
uint32_t AicpuTsThread::GetNotifyNum() const { return 0; }
LocalNotify *AicpuTsThread::GetNotify(uint32_t index) const { return nullptr; }
HcclResult AicpuTsThread::GetNotifyByUniqueId(u32 &notifyNum, std::string &notifyDesc) { return HCCL_SUCCESS; }
HcclResult AicpuTsThread::SupplementNotify(uint32_t notifyNum) { return HCCL_SUCCESS; }
HcclResult AicpuTsThread::SupplementNotify(u32 notifyNum, const std::string &notifyDesc) { return HCCL_SUCCESS; }
Stream *AicpuTsThread::GetStream() const { return nullptr; }
void AicpuTsThread::LaunchTask() const {}
void AicpuTsThread::TryLaunchTask() const {}
HcclResult AicpuTsThread::LocalNotifyRecord(uint32_t notifyId) const { return HCCL_SUCCESS; }
HcclResult AicpuTsThread::LocalNotifyWait(uint32_t notifyId) const { return HCCL_SUCCESS; }
HcclResult AicpuTsThread::LocalNotifyRecord(ThreadHandle dstThread, uint32_t dstNotifyIdx) const { return HCCL_SUCCESS; }
HcclResult AicpuTsThread::LocalNotifyWait(uint32_t notifyId, uint32_t timeout) const { return HCCL_SUCCESS; }
HcclResult AicpuTsThread::LocalCopy(void *dst, const void *src, uint64_t size) const { return HCCL_SUCCESS; }
HcclResult AicpuTsThread::LocalReduce(void *dst, const void *src, uint64_t size, HcommDataType dataType, HcommReduceOp reduceOp) const { return HCCL_SUCCESS; }
HcclResult AicpuTsThread::GetSqHeadAndTail(uint32_t& sqHead, uint32_t& sqTail) { return HCCL_SUCCESS; }
bool AicpuTsThread::GetMaster() const { return false; }
void AicpuTsThread::SetIsMaster(bool isMaster) {}
HcclResult AicpuTsThread::SetCheckExecStatusCallback(std::function<HcclResult(bool)> callback) { return HCCL_SUCCESS; }

HcclResult AicpuLaunchMgr::ThreadKernelLaunchForBase(std::vector<std::shared_ptr<Thread>> &newThreads,
    std::unique_ptr<ThreadHandle[]> &aicpuHandle, aclrtBinHandle binHandle)
{
    return HCCL_SUCCESS;
}

HcclResult AicpuLaunchMgr::ThreadKernelLaunchDestroy(ThreadHandle *threadHandles, uint32_t listNum,
    aclrtBinHandle binHandle)
{
    return HCCL_SUCCESS;
}

} // namespace hccl

namespace hccl {

DeviceMem::DeviceMem(void *ptr, u64 size, bool owner) : ptr_(nullptr), size_(0), owner_(false) {}
DeviceMem::DeviceMem(const DeviceMem &that) : ptr_(that.ptr_), size_(that.size_), owner_(false) {}
DeviceMem::DeviceMem(DeviceMem &&that) noexcept : ptr_(that.ptr_), size_(that.size_), owner_(that.owner_) { that.ptr_ = nullptr; that.size_ = 0; that.owner_ = false; }
DeviceMem::~DeviceMem() {}
void DeviceMem::free() {}

LocalNotify::LocalNotify() {}
LocalNotify::~LocalNotify() {}
HcclResult LocalNotify::Init(const NotifyLoadType type) { return HCCL_SUCCESS; }
HcclResult LocalNotify::Init(const HcclSignalInfo &notifyInfo, const NotifyLoadType type) { return HCCL_SUCCESS; }
HcclResult LocalNotify::InitNotifyLite(const HcclSignalInfo &notifyInfo) { return HCCL_SUCCESS; }
HcclResult LocalNotify::Wait(Stream& stream, HcclDispatcher dispatcher, s32 stage, u32 timeOut) { return HCCL_SUCCESS; }
HcclResult LocalNotify::Wait(Stream& stream, u32 timeOut) { return HCCL_SUCCESS; }
HcclResult LocalNotify::Post(Stream& stream, HcclDispatcher dispatcher, s32 stage) { return HCCL_SUCCESS; }
HcclResult LocalNotify::Post(Stream& stream) { return HCCL_SUCCESS; }
HcclResult LocalNotify::Destroy() { return HCCL_SUCCESS; }
HcclResult LocalNotify::SetIpc() { return HCCL_SUCCESS; }
HcclResult LocalNotify::GetNotifyData(HcclSignalInfo &notifyInfo) { return HCCL_SUCCESS; }
HcclResult LocalNotify::SetNotifyData(HcclSignalInfo &notifyInfo) { return HCCL_SUCCESS; }
HcclResult LocalNotify::GetNotifyOffset(u64 &notifyOffset) { return HCCL_SUCCESS; }
HcclResult LocalNotify::Wait(Stream& stream, HcclDispatcher dispatcherPtr, const std::shared_ptr<LocalNotify> &notify, s32 stage, u32 timeOut) { return HCCL_SUCCESS; }
HcclResult LocalNotify::Post(Stream& stream, HcclDispatcher dispatcherPtr, const std::shared_ptr<LocalNotify> &notify, s32 stage) { return HCCL_SUCCESS; }

} // namespace hccl

namespace Hccl {

IAicpuTsThread::IAicpuTsThread(uint32_t id, uint32_t sqIds, uint32_t phyId, uint32_t logicCqids) {}
IAicpuTsThread::~IAicpuTsThread() {}
void IAicpuTsThread::LaunchTask() const {}
void IAicpuTsThread::TryLaunchTask() const {}
HcclResult IAicpuTsThread::NotifyWait(uint32_t notifyId) const { return HCCL_SUCCESS; }
HcclResult IAicpuTsThread::NotifyWait(uint32_t notifyId, uint32_t timeout) const { return HCCL_SUCCESS; }
HcclResult IAicpuTsThread::NotifyRecordLoc(uint32_t notifyId) const { return HCCL_SUCCESS; }
HcclResult IAicpuTsThread::SdmaCopy(uint64_t dstAddr, uint64_t srcAddr, uint64_t sizeByte) const { return HCCL_SUCCESS; }
HcclResult IAicpuTsThread::SdmaReduce(uint64_t dstAddr, uint64_t srcAddr, uint64_t sizeByte, uint32_t dataTypeRaw, uint32_t reduceOpRaw) const { return HCCL_SUCCESS; }

DlProfFunction::DlProfFunction() {}
DlProfFunction::~DlProfFunction() {}

DlProfFunction &DlProfFunction::GetInstance()
{
    static DlProfFunction instance;
    return instance;
}

} // namespace Hccl
