# HCOMM 日志打印排查汇总表

> 扫描范围：src/（含 experimental/）、include/、pkg_inc/、examples/（排除 test/）
> 扫描日期：2026-07-17（含补扫）

---

## CRITICAL（严重）— 可导致崩溃/安全漏洞

| 序号 | 文件 | 行号 | 日志语句 | 问题类型 | 问题描述 |
|------|------|------|----------|----------|----------|
| 1 | src/legacy/ascend950/framework/dfx/task_exception/task_exception_handler.cpp | 269 | HCCL_ERROR(flagStr.str().c_str()) | 格式串注入 | 用户数据直接作为 format 传入，含 % 将导致 UB/崩溃/信息泄露 |
| 2 | src/legacy/ascend950/framework/ccu/ccu_manager/ccu_transport_group_manager.cpp | 79 | HCCL_WARNING(msg.c_str()) | 格式串注入 | msg 含 % 将导致格式串注入 |
| 3 | src/base_comm/resources/hccp/netco/net_adapt/tbl_out/net_co_out_tbl.c | 561 | BKF_LOG_ERROR(BKF_LOG_HND, "ret(u%)\n", ret) | 格式说明符颠倒 | u% 非合法说明符，应为 %u；ret 永远不会被打印 |
| 4 | 同上 | 566 | 同上 | 同上 | 同上 |
| 5 | 同上 | 702 | 同上 | 同上 | 同上 |
| 6 | 同上 | 707 | 同上 | 同上 | 同上 |
| 7 | 同上 | 821 | 同上 | 同上 | 同上 |
| 8 | 同上 | 826 | 同上 | 同上 | 同上 |
| 9 | 同上 | 937 | 同上 | 同上 | 同上 |
| 10 | 同上 | 942 | 同上 | 同上 | 同上 |
| 11 | 同上 | 1067 | 同上 | 同上 | 同上 |
| 12 | 同上 | 1072 | 同上 | 同上 | 同上 |
| 13 | 同上 | 1180 | 同上 | 同上 | 同上 |
| 14 | 同上 | 1185 | 同上 | 同上 | 同上 |
| 15 | experimental/base_comm/channel/host_cpu_roce_channel.cc | 921 | HCCL_ERROR("[%s] recvCq[%u]", i, __func__) | 参数顺序颠倒 | %s 收到 i（uint32_t 当指针解引用）**将崩溃**；%u 收到 __func__ |
| 16 | 同上 | 922 | HCCL_ERROR("[%s] qp[%u]", i, __func__) | 参数顺序颠倒 | 同上，**将崩溃** |
| 17 | 同上 | 923 | HCCL_ERROR("[%s] recvCq[%u]->context", i, __func__) | 参数顺序颠倒 | 同上，**将崩溃** |
| 18 | experimental/base_comm/channel/host_cpu_roce_channel.cc | 1663 | HCCL_ERROR("timeout_=%lld", timeout) | 对象误用 %lld | timeout 是 std::chrono::seconds 对象，非整数，传入 %lld 是 UB |
| 19 | experimental/base_comm/channel/host_cpu_urma_channel.cc | 400 | HCCL_INFO("wqeNum[%u].", __func__) | 缺少参数 | 格式有 %u 但无对应参数，**读取栈垃圾**；应为 wqeNum_ |

---

## HIGH（高）— 类型不匹配/输出错误/UB

| 序号 | 文件 | 行号 | 日志语句 | 问题类型 | 问题描述 |
|------|------|------|----------|----------|----------|
| 20 | src/legacy/ascend950/unified_platform/resource/transport/transport_urma_mem.cc | 57 | buff[%lu] 打印 GetBuf()->GetAddr() | 指针用 %lu | GetAddr() 返回 void*，%lu 不可移植 |
| 21 | 同上 | 60 | 同上 | 同上 | 同上 |
| 22 | src/legacy/ascend910/platform/task/rtsq_interact/aicpu_hccl_sqcq.cc | 46 | outValue:%p 打印 outVal（u64） | 非指针用 %p | UB |
| 23 | src/base_comm/primitives/api_c_adpt/cpu_primitives_c_adpt.cc | 225 | key[0x%llx] 打印 key（char*） | char* 用 %llx | 指针用整数格式 |
| 24 | src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc | 263 | 同上 | 同上 | 同上 |
| 25 | src/base_comm/resources/ccu/ccu_transport/ccu_transport_.h | 57 | memInfo[%s] 打印 memInfo.data() | %s 越界读取 | std::array<char,N> 可能无 null 终止 |
| 26 | 同上 | 67 | 同上 | 同上 | 同上 |
| 27 | src/base_comm/resources/ccu/ccu_representation/context/ccu_rep_context.cc | 156 | deafultDieId[0] + 传入 dieId | 多余参数 | dieId 无对应说明符；deafult 拼写错误 |
| 28 | src/legacy/ascend950/framework/dfx/task_exception/task_exception_handler.cpp | 859 | "ccu runtime information is: %s", __func__ | 逻辑错误 | 应打印运行时信息，却传入函数名 |
| 29 | src/legacy/ascend910/platform/typical/interface_hccl.cc | 617 | "num[%u]...arrLen[%u]", num, arrLen | %u 用于指针 | num 是 uint32_t* 指针，应解引用 *num |
| 30 | src/legacy/ascend910/platform/typical/send_recv_executor.cc | 488 | dstAddr[%p], localAddr[%p] | uint64_t 用 %p | dstAddr/addr 是 uint64_t，不是指针，UB |
| 31 | src/legacy/ascend910/platform/typical/send_recv_executor.cc | 641 | "size[%u]", putMRInfo->size | uint64_t 用 %u | 64 位值截断为 32 位 |
| 32 | src/legacy/ascend910/framework/op_base/src/op_base_host.cc | 91 | "count[%d]", count | uint64_t 用 %d | 64 位值截断+有符号/无符号不匹配 |
| 33 | src/legacy/ascend910/platform/typical/typical_sync_mem.cc | 118 | "notifyTotalSize=0x%x", notifyTotalSize | u64 用 %x | 64 位值截断为 32 位 |
| 34 | experimental/base_comm/channel/host_cpu_roce_channel.cc | 1100 | "wrlen[0x%llx]", wrLen | uint32_t 用 %llx | 读 8 字节但值只有 4 字节，读栈垃圾 |
| 35 | 同上 | 1213 | 同上 | 同上 | 同上 |
| 36 | experimental/base_comm/channel/host_cpu_roce_channel.cc | 1560 | "size=%ld", exchangeDataTotalSize_ | uint64_t 用 %ld | 64 位无符号用有符号 long 格式 |
| 37 | experimental/base_comm/channel/host_cpu_roce_channel.cc | 1631 | "size=%lld", size | u64（无符号）用 %lld | 无符号用有符号格式 |
| 38 | src/base_comm/resources/hccp/rdma_service/rs_rdma.c | 2018 | "head_addr:%u tail_addr:%u", headAddr, tailAddr | unsigned long long 用 %u | 64 位地址截断为 32 位 |
| 39 | src/base_comm/resources/hccp/rdma_service/rs_rdma.c | 523 | "len[%lld]", len | unsigned long long 用 %lld | 无符号用有符号格式 |
| 40 | 同上 | 529 | 同上 | 同上 | 同上 |
| 41 | 同上 | 763 | 同上 | 同上 | 同上 |
| 42 | 同上 | 768 | 同上 | 同上 | 同上 |
| 43 | src/legacy/ascend950/unified_platform/external_system/orion_adapter_rts.cc | 536 | "value=0x%llx, count=0x%llx", value, count | int32_t/size_t 用 %llx | value 是 int32_t（4字节），%llx 读 8 字节；count 是 size_t 不匹配 |
| 44 | src/base_comm/resources/hccp/rdma_agent/peer/ra_peer_nda.c | 29 | "phyId:%d", phyId | unsigned int 用 %d | 9 处 phyId 用 %d，应为 %u |
| 45 | 同上 | 43 | 同上 | 同上 | 同上 |
| 46 | 同上 | 50 | 同上 | 同上 | 同上 |
| 47 | 同上 | 77 | 同上 | 同上 | 同上 |
| 48 | 同上 | 91 | 同上 | 同上 | 同上 |
| 49 | 同上 | 98 | 同上 | 同上 | 同上 |
| 50 | 同上 | 128 | 同上 | 同上 | 同上 |
| 51 | src/base_comm/resources/hccp/rdma_service/rs_rdma.c | 1450 | "phyId:%d", phyId | unsigned int 用 %d | 同上 |
| 52 | 同上 | 1487 | 同上 | 同上 | 同上 |
| 53 | experimental/base_comm/channel/host_cpu_roce_channel.cc | 72 | "type=%d, lkey:%d, access:%d" | uint32_t 用 %d | 多个 uint32_t 字段用 %d |
| 54 | 同上 | 81 | 同上 | 同上 | 同上 |
| 55 | experimental/base_comm/channel/host_rdma_connection.cc | 222 | "serviceLevel[%d], trafficClass[%d]..." | uint32_t 用 %d | 8 个 uint32_t 字段全部用 %d |
| 56 | experimental/base_comm/channel/host_cpu_urma_channel.cc | 295 | "size[%llu]", size | size_t 用 %llu | 类型不严格匹配 |
| 57 | src/base_comm/resources/hccp/rdma_service/rs_rdma.c | 1230 | "immData=[0x%lx]", ibWr.imm_data | __be32 用 %lx | 32 位值用 long 格式 |
| 58 | src/base_comm/resources/hccp/rdma_service/rs_rdma.c | 1234 | "size=[%d]", sg_list->length | uint32_t 用 %d | 有符号/无符号不匹配 |

---

## MEDIUM（中）— 类型不严格匹配/可移植性问题

| 序号 | 文件 | 行号 | 格式说明符 | 实际类型 | 问题描述 |
|------|------|------|------------|----------|----------|
| 59 | src/legacy/ascend950/unified_platform/resource/transport/ub_mem_transport.cc | 588 | %u | sizeof→size_t | 64 位截断 |
| 60 | 同上 | 607 | %u | size_t | 同上 |
| 61 | 同上 | 626 | %u | size_t | 同上 |
| 62 | src/legacy/ascend950/framework/topo/virtual_topo.h | 89 | %u | size_t | 同上 |
| 63 | src/legacy/ascend950/common/checkcrc.cc | 34 | %llu | size_t | 类型不严格匹配 |
| 64 | src/legacy/ascend950/unified_platform/resource/transport/p2p_transport.cc | 192 | %llu | size_t | 同上 |
| 65 | 同上 | 200 | %llu | size_t | 同上 |
| 66 | src/legacy/ascend950/unified_platform/resource/transport/ub_mem_transport.cc | 618 | %llu | size_t | 同上 |
| 67 | 同上 | 638 | %llu | size_t | 同上 |
| 68 | 同上 | 644 | %llu | size_t | 同上 |
| 69 | src/base_comm/resources/ccu/ccu_kernel/ccu_kernel.cc | 2223 | %lu | size_t | 同上 |
| 70 | 同上 | 2234 | %lu | size_t | 同上 |
| 71 | 同上 | 2253 | %lu | size_t | 同上 |
| 72 | 同上 | 2275 | %lu | uint32_t | %lu 期望 unsigned long |
| 73 | src/coll_communicator_mgr/dfx/hcclCommDfx.cc | 169 | %lu | u64 | 非 LP64 平台可能截断 |
| 74 | src/coll_communicator_mgr/dfx/hcclCommDfxLite.cc | 81 | %lu | u64 | 同上 |
| 75 | 同上 | 91 | %lu | u64 | 同上 |
| 76 | src/legacy/ascend950/framework/dfx/task_exception/task_exception_handler.cpp | 80 | %lu | size_t | 类型不严格匹配 |
| 77 | 同上 | 87 | %lu | size_t | 同上 |
| 78 | src/base_comm/resources/hccp/common/file_opt.c | 32 | %lu | strlen→size_t | 应使用 %zu |
| 79 | 同上 | 191 | %lu | size_t | 同上 |
| 80 | 同上 | 248 | %lu | size_t | 同上 |
| 81 | src/legacy/ascend910/platform/task/rtsq_interact/aicpu_hccl_sqcqv1.cc | 487 | %lu | uint64_t | 非 LP64 可能截断 |
| 82 | 同上 | 490 | %lu | uint64_t | 同上 |
| 83 | src/legacy/ascend910/platform/typical/typical_mr_manager.cc | 79 | %lu | uint64_t | 同上 |
| 84 | src/legacy/ascend910/pub_inc/aicpu/aicpu_hccl_sqcq.h | 670 | %lx | uint64_t | 同上 |
| 85 | src/coll_communicator_mgr/communicator/group_schedule_mgr/group_schedule_mgr.cc | 98 | %d | uint32_t | 有符号/无符号不匹配 |
| 86 | src/base_comm/resources/hccp/rdma_agent/hdc/async/ra_hdc_async.c | 124 | %lu | sizeof→size_t | 应使用 %zu |
| 87 | src/legacy/ascend910/platform/typical/typical_window_mem.cc | 42 | %lu | uint64_t | 非 LP64 可能截断 |
| 88 | src/legacy/ascend950/unified_platform/external_system/orion_adapter_rts.cc | 533 | %llu | size_t | 类型不严格匹配 |
| 89 | src/legacy/ascend910/platform/typical/interface_hccl.cc | 626 | %0d | uint32_t | %0d 是错误的格式说明符，应为 %02d；status/qpn 用 %d 应为 %u |
| 90 | src/legacy/ascend910/platform/typical/rdma_resource_manager.cc | 167 | %0d | uint32_t | 同上 |
| 91 | src/legacy/ascend910/framework/common/src/topo/topoinfo_detect.cc | 87 | %u | HcclResult（enum） | 有符号枚举用无符号格式 |
| 92 | src/base_comm/resources/hccp/rdma_service/rs.c | 2127 | %lx | uint64_t | 非 LP64 可能截断 |
| 93 | src/base_comm/resources/hccp/rdma_service/rs_rdma.c | 115 | %lx | uint64_t | 同上 |
| 94 | 同上 | 459 | %lx | uint64_t | 同上 |
| 95 | 同上 | 484 | %lx | uint64_t | 同上 |
| 96 | src/base_comm/resources/hccp/rdma_service/ctx/rs_ub.c | 1183 | %lx | unsigned long long | 同上 |
| 97 | src/base_comm/resources/hccp/rdma_agent/peer/ra_peer.c | 1167 | %lu | unsigned int | unsigned int 用 %lu，应使用 %u |
| 98 | 同上 | 1217 | %lu | unsigned long long | 应使用 %llu |
| 99 | src/base_comm/resources/hccp/rdma_service/rs_rdma.c | 211 | %d | sizeof→size_t | 应使用 %zu |
| 100 | 同上 | 243 | %u | sizeof→size_t | 应使用 %zu |
| 101 | 同上 | 479 | %ld | sizeof→size_t | 应使用 %zu |
| 102 | experimental/base_comm/comm_mem/urma_mem.cc | 176 | %llu | sizeof→size_t | 应使用 %zu |
| 103 | experimental/base_comm/comm_mem/roce_mem.cc | 165 | %llu | sizeof→size_t | 同上 |
| 104 | 同上 | 170 | %llu | sizeof→size_t | 同上 |
| 105 | src/base_comm/resources/hccp/rdma_service/rs_epoll.c | 424 | %llu | pthread_t | pthread_t 为不透明类型，%llu 不可移植 |
| 106 | 同上 | 426 | %llu | pthread_t | 同上 |
| 107 | src/base_comm/resources/hccp/rdma_agent/adapter/async/ra_adp_pool.c | 57 | %ld | pthread_t | 同上 |
| 108 | src/base_comm/resources/hccp/rdma_service/rs_ping.c | 86 | %lu | pthread_t | 同上 |
| 109 | 同上 | 87 | %lu | pthread_t | 同上 |
| 110 | 同上 | 155 | %lu | pthread_t | 同上 |
| 111 | 同上 | 251 | %lu | pthread_t（.tid 字段） | 同上 |
| 112 | src/base_comm/resources/hccp/rdma_service/rs_epoll.c | 518 | %lu | pthread_t | 同上 |
| 113 | 同上 | 523 | %lu | pthread_t | 同上 |
| 114 | 同上 | 534 | %lu | pthread_t | 同上 |
| 115 | 同上 | 576 | %lu | pthread_t | 同上 |
| 116 | 同上 | 654 | %lu | pthread_t | 同上 |
| 117 | 同上 | 656 | %lu | pthread_t | 同上 |
| 118 | 同上 | 711 | %lu | pthread_t | 同上 |
| 119 | src/base_comm/resources/hccp/rdma_agent/hdc/ra_hdc_lite.c | 496 | %lu | pthread_t（.tid 字段） | 同上 |
| 120 | 同上 | 1156 | %lu | pthread_t | 同上 |
| 121 | 同上 | 1158 | %lu | pthread_t | 同上 |
| 122 | 同上 | 1180 | %lu | pthread_t | 同上 |
| 123 | experimental/base_comm/comm_mem/urma_mem.cc | 130 | %u | size_t | 64 位截断 |
| 124 | experimental/base_comm/comm_mem/roce_mem.cc | 122 | %u | size_t | 同上 |

---

## LOW（低）— 拼写/风格问题

| 序号 | 文件 | 行号 | 问题类型 | 问题描述 |
|------|------|------|----------|----------|
| 125 | src/legacy/ascend910/platform/task/dispatcher.cc | 498 | 格式串拼写错误 | count[%llu]] 双 ]] |
| 126 | src/legacy/ascend910/pub_inc/sal_pub.h | 85 | 显式 \n | "over warning Time\n" 双换行 |
| 127 | src/legacy/ascend910/platform/task/rtsq_interact/aicpu_hccl_sqcq.cc | 40 | 显式 \n | "halSqCqQuery...sqid:%d\n" 双换行 |
| 128 | src/legacy/ascend950/unified_platform/external_system/orion_adapter_tsd.cc | 29 | 显式 \n | "TsdProcessOpen fail...%d\n" 双换行 |
| 129 | 同上 | 32 | 显式 \n | "TsdProcessOpen success\n" 双换行 |
| 130 | src/legacy/ascend950/unified_platform/trace/trace.cc | 54 | 拼写错误 | "Tracve" → "Trace" |
| 131 | 同上 | 77 | %d 用于 bool | bool 提升为 int 虽可工作，但语义不当 |
| 132 | 同上 | 83 | %d 用于 bool | 同上 |
| 133 | src/base_comm/resources/hccp/netco/net_adapt/init/net_slog.c | 45 | printf 缺 \n | 输出可能不刷新 |
| 134 | 同上 | 52 | printf 缺 \n | 同上 |
| 135 | src/legacy/ascend910/platform/common/sal.cc | 357 | printf 缺 \n | 同上 |
| 136 | src/legacy/ascend910/framework/common/src/json_utils.cc | 42 | printf 缺 \n | 同上 |
| 137 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 302 | LOG_INNER_ERR 缺 \n | 宏为 printf 别名，缺少换行 |
| 138 | 同上 | 354 | 同上 | 同上 |
| 139 | 同上 | 392 | 同上 | 同上 |
| 140 | 同上 | 398 | 同上 | 同上 |
| 141 | 同上 | 404 | 同上 | 同上 |
| 142 | 同上 | 496 | 同上 | 同上 |
| 143 | 同上 | 536 | 同上 | 同上 |
| 144 | 同上 | 542 | 同上 | 同上 |
| 145 | 同上 | 574 | 同上 | 同上 |
| 146 | 同上 | 1040 | 同上 | 同上 |
| 147 | 同上 | 1075 | 同上 | 同上 |
| 148 | 同上 | 1214 | 同上 | 同上 |
| 149 | 同上 | 1234 | 同上 | 同上 |
| 150 | 同上 | 1265 | 同上 | 同上 |
| 151 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_base_timer.c | 350 | LOG_INNER_ERR 缺 \n | 同上 |
| 152 | 同上 | 393 | 同上 | 同上 |
| 153 | 同上 | 399 | 同上 | 同上 |
| 154 | 同上 | 424 | 同上 | 同上 |
| 155 | src/base_comm/resources/ccu/ccu_representation/context/ccu_rep_context.cc | 156 | 拼写错误 | deafultDieId → defaultDieId |
| 156 | experimental/base_comm/channel/host_cpu_urma_channel.cc | 380 | %u 用于 bool | bool 用 %u，应使用 %d 或强制转换 |
| 157 | experimental/base_comm/channel/host_cpu_roce_channel.cc | 747 | %u 用于 enum | ibv_qp_state 是 C enum（int），%u 期望 unsigned |
| 158 | 同上 | 858 | 同上 | 同上 |
| 159 | 同上 | 1351 | %u 用于 int | wqeNums_[i] 是 int，%u 期望 unsigned |
| 160 | experimental/base_comm/comm_mem/urma_mem.cc | 264 | %d 用于 uint32_t | bufferCount 用 %d |
| 161 | experimental/base_comm/comm_mem/roce_mem.cc | 257 | %d 用于 uint32_t | bufferCount 用 %d |
| 162 | experimental/base_comm/endpoint/cpu_roce_endpoint.cc | 180 | %d 用于 uint32_t | ret 用 %d |

---

## 统计总览

| 严重度 | 数量 | 修复优先级 | 典型问题 |
|--------|------|------------|----------|
| CRITICAL | 19 | 立即修复 | 格式串注入（2）、格式说明符颠倒 u%（12）、参数顺序颠倒崩溃（3）、对象误用/缺少参数（2） |
| HIGH | 39 | 尽快修复 | uint64_t/%u 截断、指针/非指针格式错配、unsigned 用 %d、%s 越界、逻辑错误 |
| MEDIUM | 66 | 计划修复 | size_t/uint64_t/pthread_t 格式不匹配、sizeof 用 %d/%u、%0d 错误说明符 |
| LOW | 38 | 择机修复 | 双换行、拼写错误、printf 缺 \n、%d/%u 有符号无符号轻微软匹配问题 |
| **合计** | **162** | | |
