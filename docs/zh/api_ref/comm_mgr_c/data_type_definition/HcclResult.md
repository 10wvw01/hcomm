# HcclResult

## 功能说明

定义集合通信相关操作的返回值。

## 定义原型

```c
typedef enum {
    HCCL_SUCCESS = 0,               /* success */
    HCCL_E_PARA = 1,                /* parameter error */
    HCCL_E_PTR = 2,                 /* empty pointer */
    HCCL_E_MEMORY = 3,              /* memory error */
    HCCL_E_INTERNAL = 4,            /* internal error */
    HCCL_E_NOT_SUPPORT = 5,         /* not support feature */
    HCCL_E_NOT_FOUND = 6,           /* not found specific resource */
    HCCL_E_UNAVAIL = 7,             /* resource unavailable */
    HCCL_E_SYSCALL = 8,             /* call system interface error */
    HCCL_E_TIMEOUT = 9,             /* timeout */
    HCCL_E_OPEN_FILE_FAILURE = 10,  /* open file fail */
    HCCL_E_TCP_CONNECT = 11,        /* tcp connect fail */
    HCCL_E_ROCE_CONNECT = 12,       /* roce connect fail */
    HCCL_E_TCP_TRANSFER = 13,       /* tcp transfer fail */
    HCCL_E_ROCE_TRANSFER = 14,      /* roce transfer fail */
    HCCL_E_RUNTIME = 15,            /* call runtime api fail */
    HCCL_E_DRV = 16,                /* call driver api fail */
    HCCL_E_PROFILING = 17,          /* call profiling api fail */
    HCCL_E_CCE = 18,                /* call cce api fail */
    HCCL_E_NETWORK = 19,            /* call network api fail */
    HCCL_E_AGAIN = 20,              /* try again */
    HCCL_E_REMOTE = 21,             /* error cqe */
    HCCL_E_SUSPENDING = 22,         /* error communicator suspending */
    HCCL_E_OPRETRY_FAIL = 23,       /* retry constraint */
    HCCL_E_OOM = 24,                /* out of memory */
    HCCL_E_RESERVED                 /* reserved */
} HcclResult;
```

## 约束说明

- **有效值范围**：枚举值 0 ~ 24 及 `HCCL_E_RESERVED`（编译器自动递增，不应用于业务逻辑）。
- **取值说明**：
  - `HCCL_SUCCESS`（0）：操作成功。
  - `HCCL_E_PARA`（1）：参数错误。
  - `HCCL_E_PTR`（2）：空指针错误。
  - `HCCL_E_MEMORY`（3）：内存错误。
  - `HCCL_E_INTERNAL`（4）：内部错误。
  - `HCCL_E_NOT_SUPPORT`（5）：不支持的功能。
  - `HCCL_E_NOT_FOUND`（6）：未找到指定资源。
  - `HCCL_E_UNAVAIL`（7）：资源不可用。
  - `HCCL_E_SYSCALL`（8）：系统调用错误。
  - `HCCL_E_TIMEOUT`（9）：超时。
  - `HCCL_E_OPEN_FILE_FAILURE`（10）：打开文件失败。
  - `HCCL_E_TCP_CONNECT`（11）：TCP 连接失败。
  - `HCCL_E_ROCE_CONNECT`（12）：RoCE 连接失败。
  - `HCCL_E_TCP_TRANSFER`（13）：TCP 传输失败。
  - `HCCL_E_ROCE_TRANSFER`（14）：RoCE 传输失败。
  - `HCCL_E_RUNTIME`（15）：调用 Runtime API 失败。
  - `HCCL_E_DRV`（16）：调用 Driver API 失败。
  - `HCCL_E_PROFILING`（17）：调用 Profiling API 失败。
  - `HCCL_E_CCE`（18）：调用 CCE API 失败。
  - `HCCL_E_NETWORK`（19）：调用网络 API 失败。
  - `HCCL_E_AGAIN`（20）：需重试。
  - `HCCL_E_REMOTE`（21）：远端错误（error CQE）。
  - `HCCL_E_SUSPENDING`（22）：通信域正在挂起。
  - `HCCL_E_OPRETRY_FAIL`（23）：重试约束失败。
  - `HCCL_E_OOM`（24）：内存不足。
  - `HCCL_E_RESERVED`：保留值，不应使用。
