# A5 AICPU 数据面与控制面边界梳理

## 1. 目标方案

A5 AICPU 通信链路拆成两个独立开发面：

- **控制面**：仍归属 hcomm 仓，负责 host 侧通信域、资源、算法选择、AICPU kernel 加载与下发。
- **数据面**：迁移到 asc-comm 仓，独立编译 AICPU 执行态 so，当前产物保持为 `libccl_kernel.so` 和 `ccl_kernel.json`，以兼容 hcomm 侧现有加载逻辑。

开发者使用时：

- 控制面开发依赖 hcomm 仓。
- 数据面开发依赖 asc-comm 仓。
- hcomm 不再通过 submodule/include 方式反向依赖 asc-comm 源码；运行时仅通过 AICPU kernel so/json 产物发生耦合。

## 2. 当前实现

asc-comm 新增独立 AICPU 数据面构建入口：

- `CMakeLists.txt`：定义 `ccl_kernel` 和 `ccl_kernel_json`。
- `cmake/aicpu_data_plane_sources.cmake`：A5 AICPU data plane 的显式 source list，不包含非 A5/KFC 源码实现和独立 CCU/AIV 实现。
- `build.sh`：默认构建 AICPU 数据面 so；`--test` 仍可构建原 UT；`--no-aicpu-data-plane` 可跳过数据面。
- `include/aicpu`：AICPU 数据面所需头文件根目录，只保留当前编译闭包实际 include 的 `hccl`、`tsch` 和 `hcomm_*` ABI 头；不再保留 `pkg_inc`、`externel_depends` 目录形态。
- `src/aicpu`：AICPU 数据面实现根目录，包含 `base_comm`、`coll_communicator_mgr`、`legacy/ascend950`，以及当前 A5 编译闭包仍直接 include 的历史 HCCL 兼容头 `common/hccl_compat`。

hcomm 侧新增控制面/数据面构建解耦开关：

- `ENABLE_HCOMM_AICPU_DATA_PLANE`：默认 `OFF`，hcomm device 构建不再构建 `ccl_kernel`、`ccl_kernel_plf`、`aicpu_custom` 和 `aicpu_hcomm.tar.gz`。
- 兼容旧流程时可显式配置 `-DENABLE_HCOMM_AICPU_DATA_PLANE=ON`，临时恢复 hcomm 内原数据面目标构建。

asc-comm 独立构建产物：

- `build/aicpu-data-plane/libccl_kernel.so`
- `build/aicpu-data-plane/ccl_kernel.json`

## 3. 迁移范围核查

本次 asc-comm 只保留 A5 AICPU data plane 独立构建需要的最小闭包。核查原则：

- 实现源码以 `cmake/aicpu_data_plane_sources.cmake` 为准，必须参与 `ccl_kernel` 编译。
- `include/aicpu` 下头文件必须至少被 AICPU 编译闭包 include 命中，或作为共同 ABI 被控制面和数据面消费。
- 仅按目录名无法判断是否应删除，例如当前已经删除独立 CCU/AIV 实现目录，但仍保留 A5 算法模板头直接依赖的 7 个 CCU 数据结构头。

实现源码核查结果：

| 项目 | 数量 | 结论 |
| --- | ---: | --- |
| `src/aicpu` 下 `.cc/.cpp/.c` 文件 | 209 | 全部出现在 `cmake/aicpu_data_plane_sources.cmake` |
| CMake 显式 source list | 209 | 与当前源码树中的编译源完全一致，差集为 0 |
| `src/aicpu` 与 `include/aicpu` 总文件数 | 697 | 当前 A5 AICPU data plane 编译闭包和必要 ABI 头 |
| 非源码配置文件 | 1 | 仅保留 `src/aicpu/legacy/ascend950/framework/communicator/aicpu/ccl_kernel.ini`，用于生成 `ccl_kernel.json` |

已删除的无引用迁移内容：

| 文件 | 删除原因 |
| --- | --- |
| `include/aicpu/hccl/hccl_ctrl_plane.h` | AICPU 编译闭包无 include 命中 |
| `include/aicpu/hccl/hccl_ex.h` | AICPU 编译闭包无 include 命中 |
| `include/aicpu/hccl/hccl_res_expt.h` | AICPU 编译闭包无 include 命中 |
| `include/aicpu/hccl/hccl_ccu_res.h` | AICPU 编译闭包无 include 命中；独立公开 CCU 入口不属于本次迁移范围 |
| `include/aicpu/hcomm_primitives_expt.h` | AICPU 编译闭包无 include 命中 |
| `include/aicpu/pkg_inc` | 目录形态来自 hcomm 包路径，命中文件已收敛到 `include/aicpu/hccl`，无引用内容删除 |
| `include/aicpu/externel_depends` | 目录形态来自外部依赖路径，命中文件已收敛到 `include/aicpu/tsch`，无引用内容删除 |
| `src/aicpu/legacy/ascend910` | 原路径命名误导，142 个被 A5 数据面命中的历史公共头已收敛到 `src/aicpu/common/hccl_compat`，目录删除 |
| `src/aicpu/legacy/ascend950/framework/communicator/hostdpu/ccl_dpu.ini` | DPU/hostdpu 配置不属于 A5 AICPU data plane 当前构建闭包 |
| `src/aicpu/legacy/ascend950/framework/aiv` | AIV 控制/执行实现不属于 A5 AICPU data plane 当前构建闭包 |
| `src/aicpu/legacy/ascend950/unified_platform/aiv` | AIV unified platform 实现不属于 A5 AICPU data plane 当前构建闭包 |
| `src/aicpu/base_comm/primitives/aiv` | AIV primitive 目录未被当前 A5 AICPU 编译闭包引用 |
| `src/aicpu/base_comm/resources/ccu` | 独立 CCU resource 实现未被当前 A5 AICPU 编译闭包引用 |
| `src/aicpu/base_comm/resources/endpoint_pairs/channels/aiv` | AIV channel 实现未被当前 A5 AICPU 编译闭包引用 |
| `src/aicpu/base_comm/resources/endpoint_pairs/channels/ccu` | CCU channel 实现未被当前 A5 AICPU 编译闭包引用 |
| `src/aicpu/legacy/ascend950/unified_platform/ccu` | 独立 CCU unified platform 实现未被当前 A5 AICPU 编译闭包引用 |
| `src/aicpu/legacy/ascend950/unified_platform/resource/ccu_transport` | 独立 CCU transport 实现未被当前 A5 AICPU 编译闭包引用 |
| `.arts`、`.claude` | 工具缓存/技能目录，不属于 A5 AICPU 数据面源码 |

`include/aicpu` 保留头文件清单：

| 文件 | 保留原因 |
| --- | --- |
| `include/aicpu/hcomm_primitives.h` | AICPU primitive C ABI，数据面 batch transfer、notify、thread/channel 操作依赖 |
| `include/aicpu/hcomm_res_defs.h` | Thread/Channel/CommMem/Endpoint 等共同 ABI，控制面序列化、数据面解析都依赖 |
| `include/aicpu/hccl/hccl_types.h` | HcclResult、HcclComm、datatype/reduce op 等 HCCL 基础类型，引用最广 |
| `include/aicpu/hccl/hccl_comm.h` | AICPU comm 适配代码通过 `hccl/hccl_comm.h` include |
| `include/aicpu/hccl/hccl_launch.h` | `group_schedule_mgr` 等 AICPU 调度路径引用 launch 参数定义 |
| `include/aicpu/hccl/hccl_rank_graph.h` | rank graph/topo 查询 ABI，AICPU rank graph 和 HCOM 头依赖 |
| `include/aicpu/hccl/hccl_res.h` | HcclThread/Channel/EngineCtx/CommMem 资源 ABI，AICPU channel/resource 代码依赖 |
| `include/aicpu/hccl/base.h` | `u32/u64`、`HcclResult` 等基础定义入口，大量历史公共代码以 `hccl/base.h` include |
| `include/aicpu/hccl/dtype_common.h` | dtype/size 映射，`hccl_common.h`、adapter、AICPU process 代码直接 include |
| `include/aicpu/hccl/hccl_diag.h` | AICPU diag/DFX 适配代码直接 include |
| `include/aicpu/hccl/hccl_inner.h` | `global_net_dev_manager`、op base、one-sided memory 管理等路径依赖 |
| `include/aicpu/hccl/hcom.h` | `hccl_common.h`、`workflow_pub.h` 和 HCOM 入口兼容头依赖 |
| `include/aicpu/hccl/hcomm_diag.h` | AICPU diag/task exception 适配代码直接 include |
| `include/aicpu/hccl/workflow.h` | `hcom.h`、`workflow_pub.h`、AICPU cache 管理路径依赖 |
| `include/aicpu/tsch/hcomm_task_scheduler_error.h` | TSCH error code，AICPU SQE/RTSQ 任务描述依赖 |

`src/aicpu` 保留实现范围：

| 目录 | 保留原因 |
| --- | --- |
| `src/aicpu/base_comm/common` | AICPU data plane 依赖的公共类型、动态库适配、TP/EID/adapter 工具 |
| `src/aicpu/base_comm/common/device` | AICPU independent op 执行态环境 |
| `src/aicpu/base_comm/primitives` | 数据面 primitive launch context 和 AICPU C API 适配；`aiv` 子目录已删除 |
| `src/aicpu/base_comm/resources/comm_engine_res` | AICPU thread/device thread 执行态资源 |
| `src/aicpu/base_comm/resources/endpoint_pairs/channels/aicpu` | AICPU TS channel device 侧实现 |
| `src/aicpu/base_comm/resources/hccp/inc/network` | 当前 AICPU channel 头直接 include 的网络基础头 |
| `src/aicpu/coll_communicator_mgr/api_c_adpt` | AICPU comm/rank graph/device C 适配入口 |
| `src/aicpu/coll_communicator_mgr/communicator/device` | AICPU comm lite 管理、destroy、HDC handler |
| `src/aicpu/coll_communicator_mgr/dfx/*/aicpu` | AICPU profiling、task exception、NS recovery |
| `src/aicpu/coll_communicator_mgr/rank_graphs` | 数据面 rank graph/topo 查询 |
| `src/aicpu/legacy/ascend950/framework/communicator/aicpu` | A5 AICPU kernel 入口、communicator lite、daemon、HDC/MC2 handler |
| `src/aicpu/legacy/ascend950/framework/service/aicpu` | AICPU instruction 执行和 SQE 生成规则 |
| `src/aicpu/legacy/ascend950/framework/resource_manager/*/aicpu` | A5 lite buffer/notify/stream/transport manager |
| `src/aicpu/legacy/ascend950/framework/dfx/aicpu` | AICPU profiling/task exception 执行态 |
| `src/aicpu/legacy/ascend950/interface` | AICPU thread/rank graph 设备侧接口 |
| `src/aicpu/legacy/ascend950/service/collective` | A5 collective instruction、primitive、算法模板和 topo match |
| `src/aicpu/legacy/ascend950/unified_platform/resource/*/aicpu` | A5 lite buffer/connection/notify/stream/transport 执行资源 |
| `src/aicpu/legacy/ascend950/framework/ccu` | 仅保留 `ccu_ins.h`、`ccu_ins_group.h`、`ccu_rank_group.h` 三个被 A5 算法 executor 头直接 include 的数据结构头 |
| `src/aicpu/legacy/ascend950/unified_platform/pub_inc/ccu` | 仅保留 `ccu_ctx_arg.h`、`ccu_ctx_signature.h`、`ccu_task_arg.h`、`ccu_task_param.h` 四个 CCU 数据结构头 |
| `src/aicpu/common/hccl_compat` | 仅保留 142 个被当前 A5 AICPU 代码直接 include 的历史 HCCL 公共头；无 `.cc/.cpp/.c` 进入 `libccl_kernel.so` |

### 3.1 数据面头文件是否 A5 AICPU 专用

asc-comm 当前保留的 487 个头文件是 `libccl_kernel.so` 的 A5 AICPU 数据面编译闭包，不等价于“全部仅 A5 AICPU 使用”。其中一部分来自 hcomm 原有公共头、历史 HCCL 兼容头和网络基础头，hcomm 当前控制面/网络运行时构建仍会使用对应原始文件。

统计口径：

- asc-comm 侧统计 `include/aicpu` 和 `src/aicpu` 下全部 `.h/.hpp/.hh`。
- hcomm 侧使用 `build/device_build_control` 中 `ENABLE_HCOMM_AICPU_DATA_PLANE=OFF` 的 `.d` 依赖文件反查，避免把旧 `ccl_kernel/aicpu_custom` 数据面构建残留计入控制面使用。
- “当前仅数据面独立 so 需要”表示在上述 hcomm 控制面 OFF 构建依赖中未命中；不代表头文件语义上不能被其他目标复用。

分类结果：

| asc-comm 头文件来源 | 头文件数 | 当前 hcomm 控制面/网络构建仍命中 | 当前仅 asc-comm A5 AICPU 数据面独立 so 命中 | 说明 |
| --- | ---: | ---: | ---: | --- |
| `include/aicpu` | 15 | 9 | 6 | HCCL/HCOMM ABI 和兼容 include；`hccl_comm.h`、`hccl_diag.h`、`hccl_inner.h`、`hccl_launch.h`、`hcomm_diag.h`、`tsch/hcomm_task_scheduler_error.h` 当前只在数据面闭包命中 |
| `src/aicpu/common/hccl_compat` | 142 | 92 | 50 | 历史 HCCL 公共/算法/资源头；hcomm `hccd` 和 legacy 910 控制逻辑仍直接或间接依赖其中较大一部分 |
| `src/aicpu/legacy/ascend950` | 289 | 34 | 255 | A5 相关公共类型、异常、binary stream、少量 control/common 头仍被 hcomm 控制面命中；大多数 framework/service/unified_platform AICPU lite 头当前仅数据面 so 使用 |
| `src/aicpu/base_comm` | 26 | 11 | 15 | AICPU thread/channel 头主要为数据面使用；`hccp/inc/network` 下部分网络基础头仍被 hcomm `ra/rs/hccp_service.bin` 等网络运行时使用 |
| `src/aicpu/coll_communicator_mgr` | 15 | 3 | 12 | rank graph 基础头仍被 hcomm `hccd` 使用；comm lite/DFX AICPU 头当前主要为数据面使用 |
| **合计** | **487** | **149** | **338** | 当前数据面迁移保留的是 A5 AICPU 编译闭包，其中 149 个不是数据面专用头 |

按模块看，其他 hcomm 模块仍使用的典型头文件如下：

| hcomm 使用方 | 代表头文件 | 说明 |
| --- | --- | --- |
| `hccd` 控制面 / legacy 910 控制逻辑 | `hccl/base.h`、`hccl/hccl_types.h`、`hccl/hccl_res.h`、`hcomm_primitives.h`、`hcomm_res_defs.h` | 控制面资源描述、rank graph、HCOMM handle/primitive ABI 仍使用 |
| `hccd` 控制面 / legacy 910 控制逻辑 | `common/hccl_compat/algorithm/...`、`common/hccl_compat/framework/...` | 历史 HCCL 算法、参数检查、resource manager、independent op 兼容头仍被原仓控制逻辑复用 |
| hcomm 网络运行时 `ra/rs/ra_hdc/ra_adp/hccp_service.bin` | `base_comm/resources/hccp/inc/network/hccp*.h` | HCCP/RA/RS 网络基础协议头，不是 AICPU 专用语义；asc-comm 保留是因为 AICPU channel 数据面也 include |
| hcomm `hccd` rank graph 路径 | `coll_communicator_mgr/rank_graphs/*.h` | rank graph/topo 查询既服务控制面，也被 AICPU 数据面恢复通信上下文时使用 |
| A5 common/control 路径 | `legacy/ascend950/common/*`、`legacy/ascend950/common/exception/*` | 异常、基础类型、binary stream 等 A5 公共头，数据面和部分控制面都会间接 include |

因此，迁移后的 asc-comm 保留这些头的原因是“数据面独立编译必须自带完整头文件闭包”。其中：

- **数据面专用或近似专用**：AICPU lite communicator、kernel entrance、AICPU notify/stream/transport/resource、instruction/primitive/algorithm template 的大部分头，当前不被 hcomm 控制面 OFF 构建命中。
- **跨控制面/数据面共同依赖**：HCOMM handle/primitive ABI、kernel 参数、rank graph、HCCL 基础类型等。
- **非 AICPU 专用公共依赖**：HCCP 网络基础头、历史 HCCL 算法/资源/公共类型头。它们因为数据面源码 include 而被复制到 asc-comm，但语义上并不是 A5 AICPU 独占。

## 4. 控制面边界

控制面负责“准备、描述、下发、等待”，不直接执行 AICPU 数据搬运。

主要职责：

- 创建通信域、rank/topo、算法选择和 op 参数。
- 创建 Thread、Channel、Notify、Buffer、HDC 等资源。
- 生成 `HcclKernelParamLite`，填入通信域、算法、buffer、HDC、环境配置等信息。
- 加载 `ccl_kernel.json` 和 `libccl_kernel.so`，解析 `HcclKernelEntrance` / `HcclUpdateCommKernelEntrance`。
- 通过 `aclrtLaunchKernelWithHostArgs` / `aclrtLaunchKernelWithConfig` 下发 AICPU kernel。
- 使用 host/device notify 做启动和完成同步。

典型控制面文件仍保留在 hcomm：

| 模块 | 代表文件 | 说明 |
| --- | --- | --- |
| kernel 加载 | `src/legacy/ascend950/framework/communicator/aicpu/launch_device.cc` | 解析 json，加载 so，获取入口符号 |
| kernel 下发 | `src/legacy/ascend950/framework/device_mode/aicpu_kernel_launcher.cpp` | 组装 `HcclKernelLaunchParam` 并下发 |
| 资源申请 | `src/base_comm/primitives/api_c_adpt/hcomm_c_adpt.cc` | Thread/Channel/EngineCtx host 侧资源 API |
| A5 独立 op 资源管理 | `src/legacy/ascend910/framework/communicator/impl/independent_op/*` | AICPU thread/channel/resource 初始化 |
| host 侧同步 | `src/coll_communicator_mgr/resource_mgr/local/my_rank/comm_engine_reses/kernel_launch/hccl_kernel_launch_aicpu.cc` | H2D/D2H notify 包装 |

## 5. 数据面边界

数据面负责“在 AICPU 执行态消费控制面下发的上下文并编排任务队列”。

主要职责：

- 导出 AICPU kernel 入口：`HcclKernelEntrance`、`HcclUpdateCommKernelEntrance`。
- 在 device 侧读取 `HcclKernelParamLite`。
- 根据 `commIdIndex` 找到 `CommunicatorImplLite`。
- 在 AICPU 侧恢复/访问 communicator lite、thread/channel/entity 等执行资源。
- 将 collective op 转换为 instruction/primitive 队列。
- 使用 Hcomm 数据面原语和 A5 lite resource 构造 SQE/RTSQ 任务。
- 驱动本地 copy/reduce、RDMA read/write、notify、fence、batch transfer 等数据面动作。
- 处理 profiling、task exception、NS recovery 等 AICPU 执行态逻辑。

迁入 asc-comm 的数据面源码闭包包括：

| 模块 | 说明 |
| --- | --- |
| `src/aicpu/legacy/ascend950/framework/communicator/aicpu` | A5 AICPU kernel 入口、lite communicator、HDC lite、NS recovery、daemon |
| `src/aicpu/legacy/ascend950/framework/service/aicpu` | AICPU instruction 执行与 SQE 规则 |
| `src/aicpu/legacy/ascend950/unified_platform/resource/*/aicpu` | A5 lite buffer/connection/notify/stream/transport |
| `src/aicpu/base_comm/primitives/api_c_adpt/aicpu_ts_*` | AICPU TS 数据面 Hcomm primitive 实现 |
| `src/aicpu/base_comm/resources/comm_engine_res/threads/*aicpu*` | AICPU thread/device thread 执行态 |
| `src/aicpu/base_comm/resources/endpoint_pairs/channels/aicpu` | AICPU channel device 侧实现 |
| `src/aicpu/coll_communicator_mgr/communicator/device` | AICPU comm/device 管理 |
| `src/aicpu/coll_communicator_mgr/dfx/*/aicpu` | AICPU profiling、task exception、NS recovery |
| `src/aicpu/legacy/ascend950/service/collective` | A5 AICPU collective instruction、primitive、算法模板和 topo match |
| `src/aicpu/common/hccl_compat` | 仅作为历史 HCCL 公共头兼容闭包保留，不迁入任何非 A5 数据面实现源码 |

CCU 相关目录的处理原则：

- 不迁移独立公开 CCU 入口，asc-comm 根目录不保留 `include/ccu`、`pkg_inc/hcomm/ccu`、根级 `pkg_inc` 或根级 `externel_depends`；`include/aicpu` 下也不保留 `pkg_inc`、`externel_depends` 目录形态。
- 已删除独立 CCU/AIV 实现目录，包括 `base_comm/resources/ccu`、`endpoint_pairs/channels/ccu`、`legacy/ascend950/unified_platform/ccu`、`legacy/ascend950/unified_platform/resource/ccu_transport`、`legacy/ascend950/framework/aiv`、`legacy/ascend950/unified_platform/aiv`。
- 当前仅保留 7 个被 A5 算法 executor 头直接 include 的 CCU 数据结构头：`ccu_ins.h`、`ccu_ins_group.h`、`ccu_rank_group.h`、`ccu_ctx_arg.h`、`ccu_ctx_signature.h`、`ccu_task_arg.h`、`ccu_task_param.h`。
- 后续若要彻底剥离这些 CCU 头，需要先在 A5 AICPU 算法侧拆分 `CcuInstruction`、`RankGroup`、`CcuTaskParam` 等直接 include 的接口，不能只按目录名删除。

## 6. 运行时耦合点

| 耦合点 | 控制面 | 数据面 | 约束 |
| --- | --- | --- | --- |
| so/json 名称 | `HcclKernelLaunchParam::soName` 默认 `libccl_kernel.so` | asc-comm 产出同名 so/json | 名称变更必须同步 hcomm 加载逻辑 |
| 入口符号 | 加载 `HcclKernelEntrance` / `HcclUpdateCommKernelEntrance` | 导出这两个 C ABI 符号 | 函数签名必须保持 `uint32_t(void *)` |
| kernel 参数 | 填充 `HcclKernelParamLite` | reinterpret 并消费该结构 | 结构体布局、字段含义、对齐必须保持一致 |
| 通信域索引 | 写入 `comm.idIndex`、`comm.commId` | 通过 `CommunicatorImplLiteMgr` 查找执行态 comm | id 分配与生命周期必须一致 |
| Thread/Channel 句柄 | 控制面创建并序列化资源 | 数据面把句柄映射为 AICPU thread/channel 对象 | 句柄类型和资源实体布局必须稳定 |
| HDC | 控制面填 `HDCommunicateParams` | 数据面 `HDCommunicateLite` 使用 | H2D/D2H cache/flag 地址语义必须一致 |
| Host/device notify | 控制面 record/wait | 数据面 wait/record | notify ID、timeout、顺序必须一致 |
| op 描述 | 控制面从 `CollOperator` 填 op 字段 | 数据面按 `CollAlgOperator` 编排 | opType/dataType/reduceOp/count/root 等枚举值必须一致 |
| batch/变长参数 | 控制面准备 alltoallv、batchSendRecv 等描述 | 数据面解析变长描述 | 指针所指 device buffer 布局必须一致 |

## 7. 共同依赖的数据结构

这些结构是控制面和数据面共同 ABI，后续修改需要同时评审 hcomm 与 asc-comm。

| 数据结构 | 所在文件 | 作用 |
| --- | --- | --- |
| `HcclKernelLaunchParam` | hcomm: `src/legacy/ascend950/framework/communicator/aicpu/kernel_param_lite.h`；asc-comm: `src/aicpu/legacy/ascend950/framework/communicator/aicpu/kernel_param_lite.h` | 控制面下发 kernel 时的外层参数，包含 so/kernel/op 名称 |
| `HcclKernelParamLite` | 同上 | A5 AICPU kernel 主 ABI，承载 binary resource、comm、op、HDC、env |
| `HcclAicpuCommunicatorLite` | 同上 | 通信域 lite 描述，含 idIndex、rank、device、opBaseScratch、opCounter |
| `HcclAicpuOpLite` | 同上 | 单次 collective op 描述，含 `CollAlgOperator`、input/output/scratch、batch 地址 |
| `HcclAicpuLocBufLite` | 同上 | AICPU 可访问 buffer 描述，含 addr/size/token |
| `HcclDeviceEnvConfigLite` | 同上 | AICPU 执行超时和 task exception 开关 |
| `HDCommunicateParams` | hcomm: `src/legacy/ascend950/framework/communicator/hdc_param.h`；asc-comm: `src/aicpu/legacy/ascend950/framework/communicator/hdc_param.h` | host/device HDC 通信 buffer 和 flag 地址 |
| `CollAlgOperator` / `BaseCollOperator` | hcomm: `src/legacy/ascend950/service/collective/coll_operator.h`；asc-comm: `src/aicpu/legacy/ascend950/service/collective/coll_operator.h` | 数据面算法编排使用的 collective op 统一描述 |
| `ThreadHandle` / `ChannelHandle` | hcomm: `include/hcomm_res_defs.h`、`include/hcomm_primitives.h`；asc-comm: `include/aicpu/hcomm_res_defs.h`、`include/aicpu/hcomm_primitives.h` | 控制面分配、数据面消费的线程/通道句柄 |
| `ThreadConfig` | hcomm: `include/hcomm_res_defs.h`；asc-comm: `include/aicpu/hcomm_res_defs.h` | Thread 资源 ABI，含 notify 数 |
| `HcommChannelDesc` | hcomm: `include/hcomm_res_defs.h`；asc-comm: `include/aicpu/hcomm_res_defs.h` | Channel 建链控制面输入，影响数据面 channel entity |
| `CommEngine` / `CommProtocol` / `EndpointDesc` / `CommMem` | hcomm: `include/hcomm_res_defs.h`；asc-comm: `include/aicpu/hcomm_res_defs.h` | 通信引擎、协议、端点、内存元数据 |
| `HcommBatchTransferDesc` | hcomm: `include/hcomm_primitives.h`；asc-comm: `include/aicpu/hcomm_primitives.h` | 数据面 batch transfer ABI |
| `RdmaSqContextLite` / `RdmaCqContextLite` | hcomm: 控制面打包到资源二进制；asc-comm: `src/aicpu/legacy/ascend950/unified_platform/resource/connection/aicpu/rdma_conn_lite_v2.h` | 数据面解析 RDMA SQ/CQ lite 上下文 |

## 8. 边界原则

- 控制面可以持有资源管理和下发逻辑，hcomm 默认构建不再产出数据面 so。
- 数据面可以复制/维护执行态所需的 ABI 头和算法/资源闭包，但不能反向依赖 hcomm 路径。
- 运行时接口优先保持 C ABI 和显式 POD 结构，避免跨仓 C++ 对象生命周期耦合。
- 共同 ABI 修改需要版本化或兼容处理，例如 `CommAbiHeader`、`HCOMM_CHANNEL_VERSION` 这种模式。
- `libccl_kernel.so` 名称和入口符号是当前兼容 hcomm 控制面的关键，不建议在本次迁移中改名。

## 9. 本次构建验证

- asc-comm：`bash build.sh`，生成 `libccl_kernel.so` 和 `ccl_kernel.json`。
- hcomm：`cmake -S cmake/device -B build/device_build ... -DENABLE_HCOMM_AICPU_DATA_PLANE=OFF` 后执行 `cmake --build build/device_build -j8`，默认只构建控制面/兼容包目标，生成 `libhccd.so`。
