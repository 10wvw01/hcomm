#ifndef ASCEND_HAL_STUB_H
#define ASCEND_HAL_STUB_H

#include <sys/syscall.h>

#define SHM_KEY 0x1234ABCD
#define DRV_LOG_INFO(fmt, ...)
// #define DRV_LOG_INFO(fmt, ...) printf("[INFO][" LOG_SIDE "] " fmt "\n", ##__VA_ARGS__)
#define DRV_LOG_ERROR(fmt, ...) printf("[ERROR][" LOG_SIDE "][%s:%d]pid:%d,tid:%ld,%s :" fmt "\n", __FILE__, __LINE__, getpid(), syscall(SYS_gettid), __func__, ##__VA_ARGS__)

#ifndef container_of
#define container_of(ptr, type, member) ({          \
    const typeof( ((type *)0)->member ) *__mptr = (ptr); \
    (type *)( (char *)__mptr - offsetof(type, member) );})
#endif

#define LISTEN_BACKLOG      5
#define MAX_DEV_ID          64
/* ★host_id_ip: host OS 维度 (前向多机支持)。当前单 host OS, host_id 恒 HOST_ID_0=0。
 * h2d_info 段布局 1D[64] → 2D[HOST_OS_MAX][MAX_DEV_ID] (= [4][64]),
 * 段大小 1792→7168 (= sizeof(h2d_info_t)*MAX_DEV_ID*HOST_OS_MAX = 28*64*4)。
 * ★边界: host_id=0 且 hostphyid=0 → 127.0.0.{iface} 网段地址不可绑; 当前 hostphyid∈{1,5} 安全,
 * 未来 0-8 卡场景须 host_id≥1 或 hostphyid 偏移回避, 本工程仅注释标注不实现。 */
#define HOST_OS_MAX         4
#define HOST_ID_0           0               /* 当前单 host OS 常量, accessor host_id 形参全传此值 */

typedef struct {
    int sessionId;
    int conn_fd;
    unsigned int hostPhyId;
    unsigned int devPhyId;
    int lastRecvStatus;
    int isUsed;
    int peerNode;
    pid_t hostPid;
    pid_t devPid;
    pthread_mutex_t lock;
} HdcSessionT;

typedef struct ServerInfo {
    int listen_fd;
    unsigned int phyId;
    int port;
} ServerInfoT;

struct hdc_msg_head {
    bool freeBuf;
    struct drvHdcMsg msg;
};

static int GetPortByServiceType(int phyId)
{
    return 9999 + phyId; 
}

static int GetPeerPortByDevid(int peerDevid)
{
    return 9999 + peerDevid;
}

typedef struct h2d_info {
    pid_t hostPid;
    pid_t devPid;
    unsigned int hostLogicId;
    unsigned int devLogicId;
    unsigned int hostPhyId;
    unsigned int devPhyId;
    /* ★dev_ready_barrier: device 启动就绪标志 (h2d_info_t 24B→28B)。
     * device stub SendStartUpFinishMsg 在 HccpInit/RsInit 填 gRsCbList 之后写 1;
     * host fixture SpawnHostProcess.waitDevReady 轮询等 1 后才 RaInit (消除 SET_PID 竞态)。
     * InitHalStubForHost 在 spawn device 前 clear=0 (防用例间 stale 1)。
     * ★host_id_ip: 按 [hostId][phyId] 2D 索引 (host_id=HOST_ID_0=0 当前)。 */
    volatile unsigned int deviceReady;
} h2d_info_t;

#if defined(__cplusplus)
extern "C" {
#endif // __cplusplus

/* ★host_id_ip: accessor 加 host_id 维度 (全传 HOST_ID_0=0)。h2d_info 段 2D[HOST_OS_MAX][MAX_DEV_ID]。 */
void setHostPid(pid_t pid, int hostId, int phyId);
void setDevPid(pid_t pid, int hostId, int phyId);
void InitHdcId();
/* 返回 2D 行指针 (指向 [MAX_DEV_ID] 数组), 调用方按 [hostId][phyId] 索引。
 * host_id=HOST_ID_0 切片即段首 MAX_DEV_ID 条目 (flat [phyId] 等价 [0][phyId])。 */
h2d_info_t (*GetH2dInfo())[MAX_DEV_ID];
int AllocSessionId(void);
HdcSessionT **GetSession();
#if defined(__cplusplus)
}
#endif // __cplusplus

#endif // ASCEND_HAL_STUB_H