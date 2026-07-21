
#ifndef RES_PUB_H
#define RES_PUB_H
#include <vector>
#include <functional>
#include "hccl/hccl_types.h"
#include "hccl/base.h"
constexpr u32 INVALID_U32 = UINT32_MAX;
#ifndef INVALID_U64_DEFINED
#define INVALID_U64_DEFINED
constexpr u64 INVALID_U64 = UINT64_MAX;
#endif
constexpr s32 INVALID_RANKID = INT32_MAX;

// 以下枚举来源于 legacy/ascend950，以 enum : uint8_t 形式独立定义，
// 使 res_pub.h 脱离 legacy 头文件依赖。值与 MAKE_ENUM 原定义一致。
namespace Hccl {

enum OpTypeVal : u8 {
    OP_TYPE_ALLREDUCE = 0,
    OP_TYPE_BROADCAST = 1,
    OP_TYPE_ALLGATHER = 2,
    OP_TYPE_REDUCESCATTER = 3,
    OP_TYPE_SEND = 4,
    OP_TYPE_RECV = 5,
    OP_TYPE_BARRIER = 6,
    OP_TYPE_ALLTOALL = 7,
    OP_TYPE_REDUCE = 8,
    OP_TYPE_GATHER = 9,
    OP_TYPE_SCATTER = 10,
    OP_TYPE_ALLTOALLV = 11,
    OP_TYPE_ALLTOALLVC = 12,
    OP_TYPE_HALFALLTOALLV = 13,
    OP_TYPE_BATCHSENDRECV = 14,
    OP_TYPE_BATCHGET = 15,
    OP_TYPE_BATCHPUT = 16,
    OP_TYPE_ALLGATHERV = 17,
    OP_TYPE_REDUCESCATTERV = 18,
    OP_TYPE_DEBUGCASE = 19,
    OP_TYPE_INVALID = 20,
    OP_TYPE_COUNT
};

enum AlgTypeVal : u8 {
    ALG_TYPE_NOT_SPECIFIED = 0,
    ALG_TYPE_RING = 1,
    ALG_TYPE_MULTI_RING = 2,
    ALG_TYPE_MESH = 3,
    ALG_TYPE_RECURSIVE_HD = 4,
    ALG_TYPE_BINARY_HD = 5,
    ALG_TYPE_PAIR_WISE = 6,
    ALG_TYPE_INVALID_VAL = 7,
    ALG_TYPE_COUNT
};

enum TaskParamTypeVal : u8 {
    TASK_SDMA = 0,
    TASK_RDMA = 1,
    TASK_REDUCE_INLINE = 2,
    TASK_REDUCE_TBE = 3,
    TASK_NOTIFY_RECORD = 4,
    TASK_NOTIFY_WAIT = 5,
    TASK_SEND_NOTIFY = 6,
    TASK_SEND_PAYLOAD = 7,
    TASK_WRITE_WITH_NOTIFY = 8,
    TASK_WRITE_REDUCE_WITH_NOTIFY = 9,
    TASK_CCU = 10,
    TASK_AICPU_KERNEL = 11,
    TASK_AICPU_REDUCE = 12,
    TASK_AIV = 13,
    TASK_UB_INLINE_WRITE = 14,
    TASK_UB_REDUCE_INLINE = 15,
    TASK_UB = 16,
    TASK_DPU_KERNEL = 17,
    TASK_DPU_THREAD_FENCE = 18,
    TASK_DPU_CHANNEL_FENCE = 19,
    TASK_DPU_INLINE_WRITE = 20,
    TASK_DPU_NOTIFY_WAIT = 21,
    TASK_DPU_WRITE_WITH_NOTIFY = 22,
    TASK_PARAM_TYPE_COUNT
};

enum DfxLinkTypeVal : u8 {
    LINK_ONCHIP = 0,
    LINK_HCCS = 1,
    LINK_PCIE = 2,
    LINK_ROCE = 3,
    LINK_SIO = 4,
    LINK_HCCS_SW = 5,
    LINK_STANDARD_ROCE = 6,
    LINK_UB = 7,
    LINK_UBoE = 8,
    LINK_RESERVED = 9,
    LINK_TYPE_COUNT
};

enum NewWorkflowMode : u8 {
    NEW_WORKFLOW_MODE_OPS_KERNEL_INFO_LIB = 0,
    NEW_WORKFLOW_MODE_OP_BASE = 1,
    NEW_WORKFLOW_MODE_RESERVED = 2
};

enum NewTransportType : u8 {
    NEW_TRANSPORT_TYPE_SDMA = 0,
    NEW_TRANSPORT_TYPE_RDMA = 1,
    NEW_TRANSPORT_TYPE_LOCAL = 2,
    NEW_TRANSPORT_TYPE_UB = 3,
    NEW_TRANSPORT_TYPE_ROCE = 4
};

#ifndef INVALID_VALUE_RANKID_DEFINED
#define INVALID_VALUE_RANKID_DEFINED
constexpr u32 INVALID_VALUE_RANKID = 0xFFFFFFFF;
#endif

enum NewTaskRole : u8 {
    NEW_TASK_ROLE_DST = 0,
    NEW_TASK_ROLE_SRC = 1
};

} // namespace Hccl


namespace Hccl {

struct NewDfxOpInfo {
    // 8B 对齐字段（7 × 8B = 56B）
    void *commHandle{nullptr};     // 通信域句柄 (来源于 dfxOpInfo_->comm_)，用于从 CollCommAicpu 获取上下文
                                    //   groupName/localRank/rankSize 不存入 NewDfxOpInfo：
                                    //   这三个字段属于通信域级别（同一通信域内所有算子相同），由 HcclCommDfxLite 存储并传递给
                                    //   NewProfilingHandlerLite 缓存使用，GetTaskDetailInfosFromNewTaskInfo 从缓存读取
                                    //   详见 §11.9
                                    //   cclTag 不单独存储：与 opType 一一对应（均来自 CMD_OP_TYPE_INFO_MAP），
                                    //   上报 Msprof 时通过 opTypeHashCache_[opType] 查表转为 GetProfHashId 哈希值
    u64 count{0};                  // 发送数据个数 (来源于 dfxOpInfo_->op_.dataCount)
    u64 srcAddr{0};                // 算子级输入地址 (来源于 dfxOpInfo_->op_.newInputMem)
    u64 dstAddr{0};                // 算子级输出地址 (来源于 dfxOpInfo_->op_.newOutputMem)
    u64 srcSize{0};                // 算子级输入大小 (来源于 dfxOpInfo_->op_.inputMemSize)
    u64 dstSize{0};                // 算子级输出大小 (来源于 dfxOpInfo_->op_.outputMemSize)
    void *hcclCommDfxLite{nullptr};  // HcclCommDfxLite 指针（void* 避免 base_comm 对 coll_communicator_mgr 的编译期依赖）
                                    // 上报时 static_cast<HcclCommDfxLite*>(hcclCommDfxLite)->GetChannelRemoteRankId(channelHandle) 

    // 4B 对齐字段（3 × 4B = 12B，offset 56）
    u32 opIndex{0};               // 算子序号，标识当前是 algTag 数组的第几个 (来源于 dfxOpInfo_->opIndex_)
    u32 cpuWaitAicpuNotifyId{0};   // Host 等 Device 的 notify ID (来源于 dfxOpInfo_->cpuWaitAicpuNotifyId_)
    u32 aicpuWaitCpuNotifyId{0};   // Device 等 Host 的 notify ID (新增字段，来源于 DfxOpInfo)

    // 1B 对齐字段（3 × 1B = 3B，offset 68）
    u8  opType{0};                 // 算子类型枚举值 (来源于 dfxOpInfo_->op_.opType，即 OpType MAKE_ENUM 底层 uint8_t)
    u8  algType{0};                // 通信算法枚举值 (来源于 AlgType MAKE_ENUM 底层 uint8_t，如 RING/MESH 等；当前 Lite 路径固定为 NHR)
                                    //   上报 Msprof 时通过 algTypeHashCache_[algType] 查表转为 GetProfHashId 哈希值，
                                    //   与 opTypeHashCache_[opType] 转 cclTag 的模式一致
    u8  dataType{0};               // 数据类型枚举值 (来源于 dfxOpInfo_->op_.dataType，
                                    //   HcclDataType 底层 uint8_t，由 SetCurrDfxOpInfo 从 oldDataType 转换后获取)
                                    //   从老路径的 task 级(ParaReduce.dataType)提升为算子级，减少存储：
                                    //   每个算子只有一个 dataType，其下所有 task 共享同一类型

    // 变长尾部字段（offset 71，无需对齐填充）
    char algTag[288]{0};           // 算子标签字符串 (来源于 dfxOpInfo_->algTag_)，taskException 上报用原始字符串，288 = TAG_MAX_LENGTH(256) + 32 余量
    // 71+288=359, 尾部填充 1B 对齐到 360B
};


struct NewTaskParaNotify {
    u64 sqeAddr;
};

struct NewTaskParaDma {  // 可以从sqe里面获取信息 p2ptransportlite 需要细看   tasktype 有4种  notify sdma ubdb writevalue   遗留问题  host侧通知device  task用的是什么 要记录哪些信息  host-dpu场景  -------------非stars调度  dpu线程和aicpu线程串行, 通过写共享内存进行相互通知
    u64                   sqeAddr;    //在sqe中偏移的地址
};

struct NewTaskParaUbDma {
    u64                 sqeAddr;    //在sqe中偏移的地址
    u64                 srcAddr;       // 源地址   
    u64                 dstAddr;       // 目的地址  
    u64                 size;          // 数据大小 (字节) 
    u32                 notifyId{INVALID_U32};   // Notify ID (来源于 ParaDMA::notifyID，taskException 使用)  write with notify sqe里面没有  cnt notify 不支持跨片
};

struct NewTaskParaReduce {  // ubdb
    u64                 sqeAddr;    //在sqe中偏移的地址
    u64                 srcAddr;       // 源地址
    u64                 dstAddr;       // 目的地址
    u64                 size;          // 数据大小 (字节)
    u32                 notifyId{INVALID_U32};   // Notify ID (来源于 ParaReduce::notifyID，taskException 使用)
    u8                  reduceOp;      // Reduce 操作类型枚举值 (HcclReduceOp 底层 uint8_t，仅 Reduce 类 task 有效)
};

struct NewTaskParaWriteValue {  //   p2p
    u64                  sqeAddr;    //在sqe中偏移的地址
    u32                  NotifyId{INVALID_U32};   // Notify ID (来源于 ParaReduce::notifyID，taskException 使用)
};

// device的legacy 能包到next 
// 新写的放next   单独写一个头文件完全脱离legacy     

struct NewTaskInfo {
    // 8B 对齐字段
    u64                 dfxOpInfo{INVALID_U64}; // 算子级上下文指针，指向 AicpuTsThread 缓存的 NewDfxOpInfo
    u64                 channelHandle{INVALID_U64}; // Channel 句柄 (来源于 TaskInfo::channelHandle_)
                                                    // 获取 remoteRankId
                                                    // taskException 通过 dfxOpInfo->commHandle 定位通信域（与 NewTaskInfo::hcclCommDfxLite 职责不重叠）
    // 任务参数 (按 taskType 使用其中一个分支，与 TaskParam::taskPara 的 union 模式一致)
    union {
        NewTaskParaNotify     Notify;     // NOTIFY_RECORD/NOTIFY_WAIT 使用
        NewTaskParaDma        Dma;        // SDMA 使用
        NewTaskParaUbDma      ubDma;
        NewTaskParaReduce     Reduce;     // REDUCE 使用
        NewTaskParaWriteValue writeValue;
    } taskPara;

    // 2B 对齐字段
    u16                 sqId;          // Stream Queue ID device和host不一样  host是u32  目前taskinfo无法归一
    u16                 taskId;        // Stream Queue Entry ID

    // 1B 对齐字段
    u8  taskType;                    // 任务类型枚举值 (TaskParamType MAKE_ENUM 底层 uint8_t)
    u8  linkType;                     // 链路类型枚举值 (DfxLinkType MAKE_ENUM 底层 uint8_t)
    u8                  transportType; // 传输类型: 0=SDMA, 1=RDMA, 2=LOCAL (由remoteRank推导) 还有ubtransport写的ub
    // 尾部填充 1B 对齐到 64B

    bool IsTaskTypeValid() const
    {
        return taskType < static_cast<u8>(TaskParamTypeVal::TASK_PARAM_TYPE_COUNT);
    }
};
} // namespace Hccl
#endif  // RES_PUB_H