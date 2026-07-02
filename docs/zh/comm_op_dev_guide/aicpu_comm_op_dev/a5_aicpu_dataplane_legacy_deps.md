# A5 AICPU 数据面迁移依赖分析（整仓范围）

## 1. 目标与方法

本文档面向 **把 hcomm 仓中的 A5 AICPU 数据面代码单独迁出** 这一目标，梳理迁移需要带走或处理的全部依赖：文件、代码、数据结构。分析范围覆盖整个 hcomm 仓（不限于 `src/legacy/`）。

- **A5**：Ascend 950PR/950DT（`DevType::DEV_TYPE_950`），数据面接口中由 `threadPtr->IsDeviceA5()` 判定进入的分支。
- **AICPU 数据面**：Device 侧 AICPU 上执行的通信原语（本地拷贝/归约、同步 Notify、跨 rank Read/Write、批量传输），声明于 `include/hcomm_primitives.h`。

**方法**：以 A5 数据面真实实现文件为种子（seed），用脚本对 `#include "..."` 做**传递闭包**（BFS），在整仓（排除 `third_party`/`build`/`test`）内解析每个 include 的落点，从而得到精确的依赖集合，而非人工推断。

> **种子选择说明**：C 适配层 `aicpu_ts_primitives_c_adpt.cc` 同时包含 A5 与非 A5（A2/A3 dispatcher）两条分支，若以它为种子会把整条旧路径（algorithm/framework/dispatcher）拉进闭包，形成大量与 A5 无关的冗余。因此种子取 **A5 专属实现文件**：A5 Thread 实现 + `ascend950` 的 stream/transport/interface 核心。

## 2. A5 AICPU 数据面模块边界

迁移主体按调用层次自顶向下由以下部分构成：

| 层次 | 代码位置 | 说明 |
| --- | --- | --- |
| 数据面原语声明 | `include/hcomm_primitives.h` | 对外 C 接口，稳定契约 |
| C 适配层（**仅 A5 分支**） | `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` | `IsDeviceA5()` 为真的分支；非 A5 分支不随迁 |
| Launch/Batch 状态机 | `src/base_comm/primitives/launch_context.{h,cc}` | eager/batch 编排 |
| Thread 抽象 + A5 实现 | `src/base_comm/resources/comm_engine_res/threads/{thread.h, aicpu_ts_thread.{h,cc}}` | `AicpuTsThread` |
| A5 Thread 接口层（pImpl） | `src/legacy/ascend950/interface/aicpu_ts_thread_interface.{h,cc}` | `IAicpuTsThread` |
| A5 流/队列/SQE | `src/legacy/ascend950/unified_platform/resource/stream/aicpu/` | StreamLite/RtsqA5/RtsqBase/sqe_build_a5/sqe_v82/sqe_mgr/hccl_sqe* |
| A5 传输层 | `src/legacy/ascend950/unified_platform/resource/transport/aicpu/` | base/p2p/roce/ub transport lite、mem_transport_lite |
| A5 连接/缓冲/Notify 资源 | `src/legacy/ascend950/unified_platform/resource/{connection,buffer,notify}/aicpu/` | RmaConn/RmaBuffer/NotifyLite 等 |
| A5 通用工具/类型 | `src/legacy/ascend950/common/` | 异常类、类型、字符串/STL 工具 |

## 3. 依赖闭包分析结果

以第 2 节的 A5 专属实现文件为种子，头文件传递闭包共 **192 个头文件**，按目录分布：

| 落点 | 数量 | 迁移处置 |
| --- | ---: | --- |
| `src/legacy/ascend950` | 148 | **A5 模块本体，随迁** |
| `src/legacy/ascend910` | 22 | **需处理的历史依赖**（详见 3.2） |
| `src/base_comm` | 13 | 适配层/Thread/环境（随迁或下沉） |
| `include/` | 5 | 对外公开头，稳定契约 |
| `pkg_inc/` | 4 | 对外公开类型（`dtype_common.h` 等） |

对比：若以混合分支的 C 适配层为种子，闭包内 ascend910 头达 107 个（含 algorithm/framework/dispatcher 整条非 A5 旧路径）。**纯 A5 路径仅依赖 22 个 ascend910 头**，且集中在 `pub_inc/`（公共头目录，58 个 .h、0 个 .cc）。这说明 A5 数据面对旧基座的耦合很浅。

### 3.1 需随迁的 ascend950 实现文件（.cc）

头闭包只覆盖声明，迁移还需带走对应实现。A5 相关 `ascend950` 目录的 `.cc` 规模：

| 目录 | .cc 数 | 内容 |
| --- | ---: | --- |
| `interface/` | 2 | `aicpu_ts_thread_interface`、`rank_graph_interface` |
| `unified_platform/resource/stream/aicpu/` | 7 | RtsqA5/RtsqBase/StreamLite/sqe_build_a5/sqe_mgr/hccl_sqe* |
| `unified_platform/resource/transport/aicpu/` | 4 | p2p/roce/ub/mem transport lite |
| `unified_platform/resource/connection/aicpu/` | 4 | rma/rdma/ub 连接 |
| `unified_platform/resource/buffer/aicpu/` | 4 | rma buffer/slice |
| `unified_platform/resource/notify/aicpu/` | 3 | notify lite |
| `common/` | 7 | 异常/工具类实现 |

加上 base_comm 侧的 `aicpu_ts_thread.cc`、`launch_context.cc` 及适配层 A5 分支，构成迁移的实现文件主体。

### 3.2 A5 对 ascend910 的 22 个依赖头（迁移需处理）

全部位于 `src/legacy/ascend910/pub_inc/`（公共头目录）。按是否带 `.cc` 实现分两类——这决定处置方式：

**A 类：纯头（类型/宏/声明），迁移时提供等价头即可，无需链接实现**（17 个）：

| 头文件 | 行数 | 提供的关键内容 |
| --- | ---: | --- |
| `hccl_common.h` | 435 | `HcclSignalInfo`、`HcclComStreamInfo` 等核心结构 |
| `dispatcher_task_types.h` | 355 | 任务类型定义 |
| `hccl_ip_address.h`（另见 B 类实现） | 215 | IP 地址类型 |
| `stream_pub.h` | 210 | `class Stream` 定义 |
| `sal_pub.h` | 160 | 系统抽象层声明 |
| `task_logic_info_pub.h` | 155 | 任务逻辑信息 |
| `adapter_rts_common.h` | 125 | runtime 适配公共 |
| `mem_device_pub.h` | 105 | `DeviceMem` 等设备内存类型 |
| `mem_host_pub.h` | 104 | 主机内存类型 |
| `adapter_hccp_common.h` | 89 | HCCP 适配公共 |
| `hccl_mem_defs.h` | 70 | `HcclBuf` 内存描述 |
| `adapter_hal_pub.h` | 41 | HAL 适配声明 |
| `workflow_pub.h` | 21 | workflow 声明 |
| `adapter_pub.h` | 18 | 适配公共 |
| `aicpu/aicpu_hccl_sqcq.h` | — | AICPU SQ/CQ 定义 |
| `dispatcher.h`（另见 B 类实现） | 97 | dispatcher 公共类型 |
| （其余小头） | — | — |

**B 类：带 `.cc` 实现，迁移需一并搬运或重写实现**（5 个，实现在 `ascend910/platform/`）：

| 头文件 | 实现 .cc | 提供内容 | 迁移建议 |
| --- | --- | --- | --- |
| `log.h` | `platform/common/log.cc` | `CHK_PTR_NULL`/`CHK_RET`/`CHK_PRT_RET`/`EXCEPTION_CATCH` 宏、`HCCL_ERROR/INFO` 日志 | 全链路必用；宏部分在头，实现可薄封装 |
| `local_notify.h` | `platform/resource/notify/local_notify.cc` | `LocalNotify` 类、`notifyId_(=resId)` | Notify 核心，随迁 |
| `device_capacity.h` | `platform/common/device_capacity.cc` | `SDMA_SEND_MAX_SIZE=4GB` 等能力常量 | 分片依赖，随迁 |
| `dispatcher.h` | `platform/task/dispatcher.cc` | dispatcher 公共类型/基类 | A5 主要用其类型；实现按需裁剪 |
| `hccl_ip_address.h` | `platform/common/hccl_ip_address.cc` | IP 地址工具 | 建链用，随迁 |

### 3.3 仓外依赖（系统/SDK，不迁移）

闭包解析中落在仓外的头（由 CANN/驱动/系统提供，迁移时保持外部链接即可），高频者：

| 头 | 来源 | 用途 |
| --- | --- | --- |
| `acl_rt.h`（37） | CANN ACL Runtime | 流/内存/notify runtime |
| `ascend_hal.h`（22）、`ascend_hal_define.h` | 驱动 HAL | `halSqCqConfig`/`halSqCqQuery` 等 SQ 下发 |
| `rt_external.h`（21）、`rt_error_codes.h` | Runtime | 底层 runtime |
| `prof_common.h`（14）、`aprof_pub.h`、`atrace_pub.h` | Profiling | 维测 |
| `mmpa_api.h`（14） | MMPA | 平台适配 |
| `securec.h`（10） | 安全 C 库 | `memcpy_s` 等 |
| `json.hpp`（12） | 第三方 | 配置解析 |

## 4. A5 数据面关键数据结构

迁移必须一并处理的核心数据结构及其定义位置：

| 数据结构 | 定义位置 | 作用 |
| --- | --- | --- |
| `LocalNotify`（`notifyId_`=resId） | `ascend910/pub_inc/local_notify.h` | 同步 Notify 对象；A5 用 `InitNotifyLite` 只存 id |
| `HcclSignalInfo`（resId/tsId/devId） | `ascend910/pub_inc/hccl_common.h` | Notify 序列化信息 |
| `HcclComStreamInfo` | `ascend910/pub_inc/hccl_common.h` | 流信息（actualStreamId 等） |
| `Stream` / `StreamLite` | `ascend910/pub_inc/stream_pub.h` / `ascend950/.../stream/aicpu/stream_lite.h` | 传统流 / A5 轻量流 |
| `RtsqA5`/`RtsqBase` | `ascend950/.../stream/aicpu/rtsq_a5.h`、`rtsq_base.h` | A5 SQ 队列，SQE 编排与下发 |
| `Rt91095StarsSqeHeader`/`...NotifySqe`/`...MemcpySqe` | `ascend950/.../stream/aicpu/sqe_v82.h` | 64B SQE 内存布局 |
| `HcclBuf` / `DeviceMem` | `ascend910/pub_inc/{hccl_mem_defs.h, mem_device_pub.h}` | 内存缓冲描述 |
| `AicpuTsThread` / `IAicpuTsThread` | `base_comm/.../threads/aicpu_ts_thread.h` / `ascend950/interface/aicpu_ts_thread_interface.h` | A5 Thread 及 pImpl |
| `LaunchContext`（`HcommLaunchMode`） | `base_comm/primitives/launch_context.h`（枚举在 `ascend910/framework/inc/hccl_api_data.h`） | eager/batch 状态机 |
| `SIZE_TABLE`/`DevType`/`HcommDataType`/`HcommReduceOp` | `pkg_inc/hccl/dtype_common.h`、`include/hcomm_primitives.h` | 类型查表与枚举（对外契约，不迁） |

## 5. 迁移工作量评估与建议

1. **随迁本体（ascend950）**：`interface` + `unified_platform/resource/{stream,transport,connection,buffer,notify}/aicpu` + `common`，约 148 个头、30+ 个 .cc。这些同属 A5，内部自洽，是迁移的主体，成本主要在工程搬运与 CMake 重组。
2. **base_comm 上层（13 头 + 少量 .cc）**：`AicpuTsThread`、`launch_context`、适配层 A5 分支。适配层需**剥离非 A5 分支**后迁出，否则会带入 A2/A3 旧路径。
3. **ascend910 依赖处理（22 头，仅 5 个带实现）**：
   - A 类 17 个纯头：把 `HcclSignalInfo`/`HcclComStreamInfo`/`Stream`/`HcclBuf`/`DeviceMem` 等类型定义整理为独立的公共头（或兼容头），随迁移目标一起提供。
   - B 类 5 个带实现：`log`/`local_notify`/`device_capacity`/`dispatcher`/`hccl_ip_address` 的 `.cc` 需一并搬运或重写；其中 `log`（CHK 宏、全链路）、`local_notify`（Notify 核心）、`device_capacity`（分片常量）优先级最高。
4. **仓外依赖（CANN/HAL/系统）**：保持外部链接，迁移目标需能访问 `acl_rt.h`/`ascend_hal.h`/`securec.h` 等 SDK 头，无需搬运。
5. **对外契约（include/pkg_inc）**：`hcomm_primitives.h`、`dtype_common.h` 属稳定 API，迁移不改。

**总体判断**：A5 数据面对 hcomm 旧代码（ascend910）的耦合面很窄——仅 22 个 `pub_inc` 头、5 个带实现，且多为类型/宏/工具，无深层业务纠缠。迁移的主要工作量在于**搬运自洽的 ascend950 A5 子树**与**剥离适配层的非 A5 分支**，而非解耦复杂逻辑。

## 6. 关键源码位置速查

| 角色 | 路径 |
| --- | --- |
| 数据面原语声明 | `include/hcomm_primitives.h` |
| C 适配层（A5 分支） | `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` |
| Launch/Batch 状态机 | `src/base_comm/primitives/launch_context.{h,cc}` |
| Thread 抽象 / A5 实现 | `src/base_comm/resources/comm_engine_res/threads/{thread.h, aicpu_ts_thread.cc}` |
| A5 Thread 接口（pImpl） | `src/legacy/ascend950/interface/aicpu_ts_thread_interface.{h,cc}` |
| A5 流/队列/SQE | `src/legacy/ascend950/unified_platform/resource/stream/aicpu/` |
| A5 传输/连接/缓冲/Notify | `src/legacy/ascend950/unified_platform/resource/{transport,connection,buffer,notify}/aicpu/` |
| A5 通用工具/类型 | `src/legacy/ascend950/common/` |
| ascend910 依赖（22 头，5 带实现） | `src/legacy/ascend910/pub_inc/`（头）、`ascend910/platform/{common,task,resource/notify}/`（实现） |
| 对外类型契约 | `pkg_inc/hccl/dtype_common.h`、`include/hcomm_primitives.h` |
