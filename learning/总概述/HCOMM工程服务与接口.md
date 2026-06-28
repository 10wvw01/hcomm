# HCOMM 工程提供的服务与接口

HCOMM 是 **HCCL（华为集合通信库）** 的底层通信基础库，面向 Ascend（昇腾）A2/A3/A5 硬件，提供**通信域管理 + 通信资源管理 + 集合通信算子**。采用控制面（拓扑查询/资源管理）与数据面（本地算子/同步/远端数据搬运）分离的分层设计。

## 一、对外两层 API 面

| API 面 | 头文件位置 | 面向用户 |
| --- | --- | --- |
| **HCCL C API**（传统集合通信 + 控制面资源） | [include/hccl/](../../include/hccl)、[pkg_inc/hccl/](../../pkg_inc/hccl) | 框架/最终用户 |
| **HCOMM 算子开发 API**（新控制面/数据面原语） | [hcomm_primitives.h](../../include/hcomm_primitives.h)、[hcomm_res.h](../../include/hcomm_res.h)、[include/ccu/](../../include/ccu) | 通信算子开发者 |

C→C++ 适配层位于 [src/coll_communicator_mgr/api_c_adpt/](../../src/coll_communicator_mgr/api_c_adpt)（含 [resource/](../../src/coll_communicator_mgr/api_c_adpt/resource)、[dev/](../../src/coll_communicator_mgr/api_c_adpt/dev)）与 [src/base_comm/primitives/api_c_adpt/](../../src/base_comm/primitives/api_c_adpt)。

## 二、按功能分类的接口

### 1. 通信域/Communicator 管理（[hccl_comm.h](../../include/hccl/hccl_comm.h)）
- [`HcclCommInitClusterInfo`](../../include/hccl/hccl_comm.h#L36)[`[Config]`](../../include/hccl/hccl_comm.h#L48) / [`HcclCommInitRootInfo`](../../include/hccl/hccl_comm.h#L85)[`[Config]`](../../include/hccl/hccl_comm.h#L98) / [`HcclCommInitAll`](../../include/hccl/hccl_comm.h#L175)：从集群信息/rootinfo/单进程多卡初始化 communicator
- [`HcclCreateSubCommConfig`](../../include/hccl/hccl_comm.h#L64)：切分子 communicator
- [`HcclCommDestroy`](../../include/hccl/hccl_comm.h#L164)、[`HcclGetRankSize`](../../include/hccl/hccl_comm.h#L138)/[`Id`](../../include/hccl/hccl_comm.h#L147)、[`HcclGetCommName`](../../include/hccl/hccl_comm.h#L120)、[`HcclCommGetHandleWithName`](../../include/hccl/hccl_comm.h#L129)
- [`HcclBarrier`](../../include/hccl/hccl_comm.h#L155)、[`HcclGroupStart`](../../include/hccl/hccl_comm.h#L306)/[`End`](../../include/hccl/hccl_comm.h#L312)
- [`HcclCommSuspend`](../../include/hccl/hccl_comm.h#L242)/[`Resume`](../../include/hccl/hccl_comm.h#L248)/[`GetStatus`](../../include/hccl/hccl_comm.h#L256)、[`HcclGetCommAsyncError`](../../include/hccl/hccl_comm.h#L182)、[`HcclGetErrorString`](../../include/hccl/hccl_comm.h#L188)
- [`HcclCommSetMemoryRange`](../../include/hccl/hccl_comm.h#L266)/[`UnsetMemoryRange`](../../include/hccl/hccl_comm.h#L273)/[`ActivateCommMemory`](../../include/hccl/hccl_comm.h#L284)/[`DeactivateCommMemory`](../../include/hccl/hccl_comm.h#L291)：虚拟内存段管理
- [`HcclSetConfig`](../../include/hccl/hccl_comm.h#L108)/[`GetConfig`](../../include/hccl/hccl_comm.h#L109)、[`HcclConfigGetInfo`](../../include/hccl/hccl_comm.h#L364)、[`HcclGetCommConfigCapability`](../../include/hccl/hccl_comm.h#L193)、[`HcclCommWorkingDevNicSet`](../../include/hccl/hccl_comm.h#L300)、[`HcclOpExpansionMode`](../../include/hccl/hccl_comm.h#L355)（[`AI_CPU`](../../include/hccl/hccl_comm.h#L348)/[`AIV`](../../include/hccl/hccl_comm.h#L349)/[`HOST`](../../include/hccl/hccl_comm.h#L350)/[`HOST_TS`](../../include/hccl/hccl_comm.h#L351)/[`CCU_MS`](../../include/hccl/hccl_comm.h#L352)/[`CCU_SCHED`](../../include/hccl/hccl_comm.h#L353)/[`AIV_ONLY`](../../include/hccl/hccl_comm.h#L354)）

### 2. 线程/通信引擎线程（[hccl_res.h](../../include/hccl/hccl_res.h)，[thread_c_adpt.cc](../../src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc)）
- [`HcclThreadAcquire`](../../src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc#L180) / [`HcclThreadAcquireWithConfig`](../../src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc#L118) / [`HcclThreadAcquireWithStream`](../../src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc#L274)：按引擎（[`CPU`](../../include/hcomm_res_defs.h#L112)/[`AICPU`](../../include/hcomm_res_defs.h#L114)/[`AIV`](../../include/hcomm_res_defs.h#L116)/[`CCU`](../../include/hcomm_res_defs.h#L117)）申请通信线程
- [`HcclThreadExportToCommEngine`](../../src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc#L399)、[`HcclThreadResGetInfo`](../../src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc#L436)
- [`HcclAllocNotify`](../../src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc#L313) / [`HcommFreeNotify`](../../src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc#L366)：分配/释放 notify
- [`HcclGetNotifyNumInThread`](../../src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc#L28)

### 3. Channel 管理（[hccl_res.h](../../include/hccl/hccl_res.h)，[channel_c_adpt.cc](../../src/coll_communicator_mgr/api_c_adpt/resource/channel_c_adpt.cc)）
- [`HcclChannelAcquire`](../../src/coll_communicator_mgr/api_c_adpt/coll_comm_res_c_adpt.cc#L437)：按 [`HcclChannelDesc`](../../include/hccl/hccl_res.h#L59) 创建 channel（支持 [`RoCE`](../../include/hcomm_res_defs.h#L126)/[`UB`](../../include/hcomm_res_defs.h#L131)/URMA）
- [`HcclChannelDescInit`](../../include/hccl/hccl_res.h#L73)、[`HcclChannelGetNotifyNum`](../../src/coll_communicator_mgr/api_c_adpt/resource/channel_c_adpt.cc#L22)、[`HcclChannelGetHcclBuffer`](../../src/coll_communicator_mgr/api_c_adpt/resource/channel_c_adpt.cc#L79)
- [`HcclChannelGetRemoteMems`](../../src/coll_communicator_mgr/api_c_adpt/resource/channel_c_adpt.cc#L124)、[`CommChannelDestroy`](../../src/coll_communicator_mgr/api_c_adpt/resource/channel_c_adpt.cc#L48)

### 4. 内存管理（[hccl_res.h](../../include/hccl/hccl_res.h)、[hccl_sym_win.h](../../include/hccl/hccl_sym_win.h)、[hccl_comm.h](../../include/hccl/hccl_comm.h)，[comm_mem_c_adpt.cc](../../src/coll_communicator_mgr/api_c_adpt/resource/comm_mem_c_adpt.cc)）
- [`HcclCommMemReg`](../../src/coll_communicator_mgr/api_c_adpt/resource/comm_mem_c_adpt.cc#L29) / [`HcclCommDeregMem`](../../src/coll_communicator_mgr/api_c_adpt/resource/comm_mem_c_adpt.cc#L73)：注册/注销通信内存
- [`HcclGetHcclBuffer`](../../src/coll_communicator_mgr/api_c_adpt/resource/comm_mem_c_adpt.cc#L122) / [`HcclGetHcclBufferCleared`](../../src/coll_communicator_mgr/api_c_adpt/resource/comm_mem_c_adpt.cc#L165)：库管 buffer
- [`HcclCommSymWinRegister`](../../include/hccl/hccl_comm.h#L324)/[`Deregister`](../../include/hccl/hccl_comm.h#L332)/[`Get`](../../include/hccl/hccl_comm.h#L344)、[`HcclSymWinGetPeerPointer`](../../include/hccl/hccl_sym_win.h#L33)：对称内存窗口
- [`HcclCommRegister`](../../pkg_inc/hccl/hccl_ex.h#L219)/[`Deregister`](../../pkg_inc/hccl/hccl_ex.h#L226)/[`ExchangeMem`](../../pkg_inc/hccl/hccl_ex.h#L235)（legacy [hccl_ex.h](../../pkg_inc/hccl/hccl_ex.h)）

### 5. Engine Context（[hccl_res.h](../../include/hccl/hccl_res.h)，[engine_ctx_c_adpt.cc](../../src/coll_communicator_mgr/api_c_adpt/resource/engine_ctx_c_adpt.cc)）
- [`HcclEngineCtxCreate`](../../src/coll_communicator_mgr/api_c_adpt/resource/engine_ctx_c_adpt.cc#L35)/[`Get`](../../src/coll_communicator_mgr/api_c_adpt/resource/engine_ctx_c_adpt.cc#L82)/[`Copy`](../../src/coll_communicator_mgr/api_c_adpt/resource/engine_ctx_c_adpt.cc#L127)/[`Destroy`](../../src/coll_communicator_mgr/api_c_adpt/resource/engine_ctx_c_adpt.cc#L175)：算子引擎上下文（存算子私有状态）

### 6. Rank Graph / 拓扑查询（[hccl_rank_graph.h](../../include/hccl/hccl_rank_graph.h)）
- [`HcclRankGraphGetLayers`](../../include/hccl/hccl_rank_graph.h#L132)、[`GetRanksByLayer`](../../include/hccl/hccl_rank_graph.h#L167)、[`GetRankSizeByLayer`](../../include/hccl/hccl_rank_graph.h#L187)
- [`HcclRankGraphGetTopoType`](../../include/hccl/hccl_rank_graph.h#L278)[`[ByLayer]`](../../include/hccl/hccl_rank_graph.h#L204)（[`CLOS`](../../include/hccl/hccl_rank_graph.h#L40)/[`1DMESH`](../../include/hccl/hccl_rank_graph.h#L41)/[`910_93`](../../include/hccl/hccl_rank_graph.h#L42)/[`310P`](../../include/hccl/hccl_rank_graph.h#L43)/[`A2AXSERVER`](../../include/hccl/hccl_rank_graph.h#L44)）
- [`HcclRankGraphGetLinks`](../../include/hccl/hccl_rank_graph.h#L243)、[`GetTopoInstsByLayer`](../../include/hccl/hccl_rank_graph.h#L260)、[`GetRanksByTopoInst`](../../include/hccl/hccl_rank_graph.h#L299)
- [`HcclRankGraphGetEndpointNum`](../../include/hccl/hccl_rank_graph.h#L340)/[`Desc`](../../include/hccl/hccl_rank_graph.h#L354)/[`Info`](../../include/hccl/hccl_rank_graph.h#L376)、[`HcclGetHeterogMode`](../../include/hccl/hccl_rank_graph.h#L328)

### 7. CCU 资源与 Kernel Launch（[hccl_ccu_res.h](../../include/hccl/hccl_ccu_res.h)、[ccu_res.h](../../include/ccu/ccu_res.h)、[ccu_launch.h](../../include/ccu/ccu_launch.h)）
- [`HcclCommQueryCcuIns`](../../src/coll_communicator_mgr/api_c_adpt/coll_comm_ccu_c_adpt.cc#L21)：查询 CCU 实例（A5/CCU 专用）
- [`HcommCcuGetMemToken`](../../include/ccu/ccu_res.h#L30)：算 CCU 访问 token
- [`HcommCcuKernelRegisterStart`](../../src/base_comm/primitives/api_c_adpt/ccu/ccu_launch.cc#L81)/[`Register`](../../src/base_comm/primitives/api_c_adpt/ccu/ccu_launch.cc#L92)/[`End`](../../src/base_comm/primitives/api_c_adpt/ccu/ccu_launch.cc#L130)、[`HcommCcuKernelLaunch`](../../src/base_comm/primitives/api_c_adpt/ccu/ccu_launch.cc#L285)：注册并下发 CCU kernel
- [`HcclAicpuKernelLaunch`](../../src/coll_communicator_mgr/resource_mgr/local/my_rank/comm_engine_reses/kernel_launch/hccl_kernel_launch_aicpu.cc#L240)：下发 AICPU kernel（P2P 任务）
- CCU 数据面原语：[`CcuLocalMemReduce`](../../pkg_inc/hcomm/ccu/ccu_primitives_impl.h#L81)、[`CcuLocalBufferReduce`](../../pkg_inc/hcomm/ccu/ccu_primitives_impl.h#L82)、[`CcuReadMemToMemReduce`](../../pkg_inc/hcomm/ccu/ccu_primitives_impl.h#L87)、[`CcuWriteMemToMemReduce`](../../pkg_inc/hcomm/ccu/ccu_primitives_impl.h#L90)（声明于 [ccu_primitives_impl.h](../../pkg_inc/hcomm/ccu/ccu_primitives_impl.h)，C++ 内联封装见 [ccu_primitives.hpp](../../include/ccu/ccu_primitives.hpp)）

### 8. 数据面原语（[hcomm_primitives.h](../../include/hcomm_primitives.h)，算子开发者用）
- **本地**：[`HcommLocalCopyOnThread`](../../include/hcomm_primitives.h#L147)、[`HcommLocalReduceOnThread`](../../include/hcomm_primitives.h#L159)
- **线程同步**：[`HcommThreadNotifyRecord`](../../include/hcomm_primitives.h#L176)/[`WaitOnThread`](../../include/hcomm_primitives.h#L186)（含 [`WithDefaultTimeout`](../../include/hcomm_primitives.h#L535)）、[`HcommAclrtNotifyRecord`](../../include/hcomm_primitives.h#L200)/[`WaitOnThread`](../../include/hcomm_primitives.h#L209)
- **单侧数据搬运**：[`HcommWriteOnThread`](../../include/hcomm_primitives.h#L226)、[`HcommWriteReduceOnThread`](../../include/hcomm_primitives.h#L240)、[`HcommReadOnThread`](../../include/hcomm_primitives.h#L285)、[`HcommReadReduceOnThread`](../../include/hcomm_primitives.h#L299)，含 [`Nbi`](../../include/hcomm_primitives.h#L311) 非阻塞变体与无 channel 实验变体（[`HcommWriteNbi`](../../include/hcomm_primitives.h#L323)/[`ReadNbi`](../../include/hcomm_primitives.h#L375)）
- **批量**：[`HcommBatchTransferOnThread`](../../include/hcomm_primitives.h#L385)（[`HcommBatchTransferDesc`](../../include/hcomm_primitives.h#L126) 联合体覆盖 write/read/reduce/notify）
- **Channel notify/fence/drain**：[`HcommChannelNotifyRecord`](../../include/hcomm_primitives.h#L413)[`[OnThread]`](../../include/hcomm_primitives.h#L403)、[`HcommChannelNotifyWait`](../../include/hcomm_primitives.h#L434)[`[OnThread]`](../../include/hcomm_primitives.h#L423)、[`HcommFenceOnThread`](../../include/hcomm_primitives.h#L485)、[`HcommChannelFenceOnThread`](../../include/hcomm_primitives.h#L493)、[`HcommChannelDrainOnThread`](../../include/hcomm_primitives.h#L543)
- **批量模式**：[`HcommBatchModeStart`](../../include/hcomm_primitives.h#L449)/[`End`](../../include/hcomm_primitives.h#L457)
- **Comm 获取**：[`HcommAcquireComm`](../../include/hcomm_primitives.h#L470)/[`ReleaseComm`](../../include/hcomm_primitives.h#L478)、[`HcommSetNotifyWaitTimeOut`](../../include/hcomm_primitives.h#L510)

### 9. 低层 HCOMM 资源 API（[hcomm_res.h](../../include/hcomm_res.h)，引擎无关）
- [`HcommEndpointCreate`](../../include/hcomm_res.h#L20)/[`Destroy`](../../include/hcomm_res.h#L22)、[`GetListenPort`](../../include/hcomm_res.h#L45)、[`CheckFeature`](../../include/hcomm_res.h#L47)（如 [`NDA`](../../include/hcomm_res_defs.h#L342)=NPU Direct RDMA Async）
- [`HcommMemReg`](../../include/hcomm_res.h#L24)/[`Unreg`](../../include/hcomm_res.h#L26)/[`Export`](../../include/hcomm_res.h#L28)/[`Import`](../../include/hcomm_res.h#L30)/[`Unimport`](../../include/hcomm_res.h#L32)
- [`HcommChannelCreate`](../../include/hcomm_res.h#L34)/[`GetStatus`](../../include/hcomm_res.h#L37)/[`Destroy`](../../include/hcomm_res.h#L39)
- [`HcommThreadAlloc`](../../include/hcomm_res.h#L41)/[`Free`](../../include/hcomm_res.h#L43)

### 10. Profiling / DFX / 交换信息
- [`HcclStreamProfilingReport`](../../src/coll_communicator_mgr/api_c_adpt/coll_comm_profiling.cc#L18)
- [`HcclCommAddExchangeInfo`](../../src/coll_communicator_mgr/api_c_adpt/exchange_info_c_adpt.cc#L17) / [`HcclCommGetExchangeInfo`](../../src/coll_communicator_mgr/api_c_adpt/exchange_info_c_adpt.cc#L31)（rank 间配置一致性交换）
- 控制面内部：[`CommGetLocalCCLBuf`](../../pkg_inc/hccl/hccl_ctrl_plane.h#L20)/[`RemoteCCLBuf`](../../pkg_inc/hccl/hccl_ctrl_plane.h#L21)/[`KFCWorkSpace`](../../pkg_inc/hccl/hccl_ctrl_plane.h#L22)/[`CCLBufSizeCfg`](../../pkg_inc/hccl/hccl_ctrl_plane.h#L23)（[hccl_ctrl_plane.h](../../pkg_inc/hccl/hccl_ctrl_plane.h)）

## 三、内部模块（[src/](../../src)）

| 模块 | 服务 |
| --- | --- |
| [base_comm/](../../src/base_comm) | 数据面 + 低层资源：原语（[AICPU](../../src/base_comm/primitives/aicpu)/[AIV](../../src/base_comm/primitives/aiv)/[CCU](../../src/base_comm/primitives/api_c_adpt/ccu)）、[endpoints](../../src/base_comm/resources/endpoints)（[`RoCE`](../../include/hcomm_res_defs.h#L126)/URMA/[`UB`](../../include/hcomm_res_defs.h#L131)/[`HCCS`](../../include/hcomm_res_defs.h#L125)）、[endpoint_pairs](../../src/base_comm/resources/endpoint_pairs)/channel、[hccp](../../src/base_comm/resources/hccp)（[`RoCE`](../../include/hcomm_res_defs.h#L126)/RDMA 传输）、[ccu](../../src/base_comm/resources/ccu) 硬件驱动、[reged_mems](../../src/base_comm/resources/reged_mems)、[southbound_adpt](../../src/base_comm/resources/southbound_adpt) 适配 |
| [coll_communicator_mgr/](../../src/coll_communicator_mgr) | 控制面：[api_c_adpt](../../src/coll_communicator_mgr/api_c_adpt)（C 适配）、[communicator](../../src/coll_communicator_mgr/communicator)（生命周期+group 调度）、[resource_mgr](../../src/coll_communicator_mgr/resource_mgr)（本 rank/远端资源）、[rank_graphs](../../src/coll_communicator_mgr/rank_graphs)（拓扑图）、[dfx](../../src/coll_communicator_mgr/dfx)（[profiling](../../src/coll_communicator_mgr/dfx/profiling)/[cluster_monitor](../../src/coll_communicator_mgr/dfx/cluster_monitor)/异常恢复） |
| [legacy/ascend910/](../../src/legacy/ascend910) | A2/A3 兼容：[algorithm](../../src/legacy/ascend910/algorithm)（各集合算子 executor + registry + topo_matcher + AIV host/device）、[platform](../../src/legacy/ascend910/platform)（[comm_primitive](../../src/legacy/ascend910/platform/comm_primitive)/[ping_mesh](../../src/legacy/ascend910/platform/ping_mesh)/[remote_access](../../src/legacy/ascend910/platform/remote_access)/[resource](../../src/legacy/ascend910/platform/resource)/[task](../../src/legacy/ascend910/platform/task)）、[hccd](../../src/legacy/ascend910/hccd)（进程间点对点） |
| [legacy/ascend950/](../../src/legacy/ascend950) | A5 旧流兼容：[framework](../../src/legacy/ascend950/framework)/[service](../../src/legacy/ascend950/service)/[interface](../../src/legacy/ascend950/interface)/[unified_platform](../../src/legacy/ascend950/unified_platform)（含 [orion_adapter_rts](../../src/legacy/ascend950/unified_platform/external_system/orion_adapter_rts.h)） |

## 四、支持的集合操作（[hccl_types.h](../../include/hccl/hccl_types.h) [`HcclCMDType`](../../include/hccl/hccl_types.h#L220)）

| 算子 | Hcom API（[hcom.h](../../pkg_inc/hccl/hcom.h)） | Executor 目录 |
| --- | --- | --- |
| AllReduce | [`HcomAllReduce`](../../pkg_inc/hccl/hcom.h#L298) | [coll_all_reduce/](../../src/legacy/ascend910/algorithm/impl/coll_executor/coll_all_reduce) |
| AllGather / AllGatherV | [`HcomAllGather`](../../pkg_inc/hccl/hcom.h#L294)[`[V]`](../../pkg_inc/hccl/hcom.h#L296) | [coll_all_gather/](../../src/legacy/ascend910/algorithm/impl/coll_executor/coll_all_gather)、[coll_all_gather_v/](../../src/legacy/ascend910/algorithm/impl/coll_executor/coll_all_gather_v) |
| ReduceScatter / ReduceScatterV | [`HcomReduceScatter`](../../pkg_inc/hccl/hcom.h#L304)[`[V]`](../../pkg_inc/hccl/hcom.h#L306) | [coll_reduce_scatter/](../../src/legacy/ascend910/algorithm/impl/coll_executor/coll_reduce_scatter)、[coll_reduce_scatter_v/](../../src/legacy/ascend910/algorithm/impl/coll_executor/coll_reduce_scatter_v) |
| Broadcast | [`HcomBroadcast`](../../pkg_inc/hccl/hcom.h#L302) | [coll_broadcast/](../../src/legacy/ascend910/algorithm/impl/coll_executor/coll_broadcast) |
| Reduce | [`HcomReduce`](../../pkg_inc/hccl/hcom.h#L300) | [coll_reduce/](../../src/legacy/ascend910/algorithm/impl/coll_executor/coll_reduce) |
| Scatter | [`HcomScatter`](../../pkg_inc/hccl/hcom.h#L113) | [coll_scatter/](../../src/legacy/ascend910/algorithm/impl/coll_executor/coll_scatter) |
| Send / Recv / BatchSendRecv | [`HcomSend`](../../pkg_inc/hccl/hcom.h#L308)/[`Receive`](../../pkg_inc/hccl/hcom.h#L310) | [coll_send_receive/](../../src/legacy/ascend910/algorithm/impl/coll_executor/coll_send_receive) |
| AlltoAll / V / VC | [`HcomAllToAll`](../../pkg_inc/hccl/hcom.h#L317)[`[V]`](../../pkg_inc/hccl/hcom.h#L121)[`[VC]`](../../pkg_inc/hccl/hcom.h#L122) | [coll_all_to_all/](../../src/legacy/ascend910/algorithm/impl/coll_executor/coll_all_to_all) |
| Barrier | [`HcclBarrier`](../../include/hccl/hccl_comm.h#L155) | — |

Reduce op：[`SUM`](../../include/hccl/hccl_types.h#L72)/[`PROD`](../../include/hccl/hccl_types.h#L73)/[`MAX`](../../include/hccl/hccl_types.h#L74)/[`MIN`](../../include/hccl/hccl_types.h#L75)（[`HcclReduceOp`](../../include/hccl/hccl_types.h#L77)）；数据类型（[`HcclDataType`](../../include/hccl/hccl_types.h#L101)）：int8~128、uint8~64、fp16/32/64、bfp16、hif8、fp8 系列变体。

## 五、运行时/外部依赖（Ascend/CANN 栈）

- **ACL RT**（`acl_rt`）：`aclrtStream/Notify/BinHandle`
- **Runtime/HAL**（`runtime`/`ascend_hal`）：`hrt*` API（设备/stream/notify）
- **TSD client**：设备侧通信
- **msprof/atrace**：profiling
- **securec/mmpa/unified_dlog/error_manager**：安全函数/内存映射/日志/错误管理
- **openssl**：socket/RDMA TLS
- **第三方**：nlohmann json、rdma-core（RoCEv2）、ubengine（UB 引擎）、boost/mockcpp/gtest（测试）
- **引擎**：[`CPU`](../../include/hcomm_res_defs.h#L112)/[`CPU_TS`](../../include/hcomm_res_defs.h#L113)/[`AICPU`](../../include/hcomm_res_defs.h#L114)/[`AICPU_TS`](../../include/hcomm_res_defs.h#L115)/[`AIV`](../../include/hcomm_res_defs.h#L116)/[`CCU`](../../include/hcomm_res_defs.h#L117)；**设备**：[`910B`](../../pkg_inc/hccl/dtype_common.h#L27)（A2/A3）、[`950`](../../pkg_inc/hccl/dtype_common.h#L31)（A5）
- **协议**：[`HCCS`](../../include/hcomm_res_defs.h#L125)/[`ROCE`](../../include/hcomm_res_defs.h#L126)/[`PCIE`](../../include/hcomm_res_defs.h#L127)/[`SIO`](../../include/hcomm_res_defs.h#L128)/[`UB`](../../include/hcomm_res_defs.h#L131)/[`UBOE`](../../include/hcomm_res_defs.h#L132)；**拓扑**：[`CLOS`](../../include/hccl/hccl_rank_graph.h#L40)/[`1DMESH`](../../include/hccl/hccl_rank_graph.h#L41)/[`910_93`](../../include/hccl/hccl_rank_graph.h#L42)/[`310P`](../../include/hccl/hccl_rank_graph.h#L43)/[`A2AXSERVER`](../../include/hccl/hccl_rank_graph.h#L44)

---

总结：HCOMM 是位于 **Ascend ACL/RTS/HAL 运行时 + RDMA/UB 传输** 之上的 host+device C/C++ 库，对外既提供传统集合通信 API（`Hccl*`/`Hcom*`），又提供新的算子开发 API（`Hcomm*` 原语 + `Hccl*` 资源/拓扑/CCU 控制面 API），用于在 Ascend A2/A3/A5 上构建集合通信算子。
