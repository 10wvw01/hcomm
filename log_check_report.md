# HCOMM 日志打印排查汇总表

> 扫描范围：src/ 目录（排除 test/）
> 扫描日期：2026-07-17

---

## CRITICAL（严重）

| 序号 | 文件 | 行号 | 日志语句 | 问题类型 | 问题描述 |
|------|------|------|----------|----------|----------|
| 1 | src/legacy/ascend950/framework/dfx/task_exception/task_exception_handler.cpp | 269 | HCCL_ERROR(flagStr.str().c_str()) | 格式串注入 | 用户数据直接作为 format 传入，含 % 将导致 UB/崩溃/信息泄露 |
| 2 | src/legacy/ascend950/framework/ccu/ccu_manager/ccu_transport_group_manager.cpp | 79 | HCCL_WARNING(msg.c_str()) | 格式串注入 | msg 含 % 将导致格式串注入 |
| 3 | src/base_comm/resources/hccp/netco/net_adapt/tbl_out/net_co_out_tbl.c | 561 | BKF_LOG_ERROR(BKF_LOG_HND, "ret(u%)\n", ret) | 格式说明符颠倒 | u% 非合法说明符，应为 %u；ret 永远不会被打印 |
| 4 | src/base_comm/resources/hccp/netco/net_adapt/tbl_out/net_co_out_tbl.c | 566 | BKF_LOG_ERROR(BKF_LOG_HND, "ret(u%)\n", ret) | 格式说明符颠倒 | 同上 |
| 5 | src/base_comm/resources/hccp/netco/net_adapt/tbl_out/net_co_out_tbl.c | 702 | BKF_LOG_ERROR(BKF_LOG_HND, "ret(u%)\n", ret) | 格式说明符颠倒 | 同上 |
| 6 | src/base_comm/resources/hccp/netco/net_adapt/tbl_out/net_co_out_tbl.c | 707 | BKF_LOG_ERROR(BKF_LOG_HND, "ret(u%)\n", ret) | 格式说明符颠倒 | 同上 |
| 7 | src/base_comm/resources/hccp/netco/net_adapt/tbl_out/net_co_out_tbl.c | 821 | BKF_LOG_ERROR(BKF_LOG_HND, "ret(u%)\n", ret) | 格式说明符颠倒 | 同上 |
| 8 | src/base_comm/resources/hccp/netco/net_adapt/tbl_out/net_co_out_tbl.c | 826 | BKF_LOG_ERROR(BKF_LOG_HND, "ret(u%)\n", ret) | 格式说明符颠倒 | 同上 |
| 9 | src/base_comm/resources/hccp/netco/net_adapt/tbl_out/net_co_out_tbl.c | 937 | BKF_LOG_ERROR(BKF_LOG_HND, "ret(u%)\n", ret) | 格式说明符颠倒 | 同上 |
| 10 | src/base_comm/resources/hccp/netco/net_adapt/tbl_out/net_co_out_tbl.c | 942 | BKF_LOG_ERROR(BKF_LOG_HND, "ret(u%)\n", ret) | 格式说明符颠倒 | 同上 |
| 11 | src/base_comm/resources/hccp/netco/net_adapt/tbl_out/net_co_out_tbl.c | 1067 | BKF_LOG_ERROR(BKF_LOG_HND, "ret(u%)\n", ret) | 格式说明符颠倒 | 同上 |
| 12 | src/base_comm/resources/hccp/netco/net_adapt/tbl_out/net_co_out_tbl.c | 1072 | BKF_LOG_ERROR(BKF_LOG_HND, "ret(u%)\n", ret) | 格式说明符颠倒 | 同上 |
| 13 | src/base_comm/resources/hccp/netco/net_adapt/tbl_out/net_co_out_tbl.c | 1180 | BKF_LOG_ERROR(BKF_LOG_HND, "ret(u%)\n", ret) | 格式说明符颠倒 | 同上 |
| 14 | src/base_comm/resources/hccp/netco/net_adapt/tbl_out/net_co_out_tbl.c | 1185 | BKF_LOG_ERROR(BKF_LOG_HND, "ret(u%)\n", ret) | 格式说明符颠倒 | 同上 |

---

## HIGH（高）

| 序号 | 文件 | 行号 | 日志语句 | 问题类型 | 问题描述 |
|------|------|------|----------|----------|----------|
| 15 | src/legacy/ascend950/unified_platform/resource/transport/transport_urma_mem.cc | 57 | buff[%lu] 打印 GetBuf()->GetAddr() | 指针用 %lu | GetAddr() 返回 void*，%lu 期望 unsigned long，不可移植 |
| 16 | src/legacy/ascend950/unified_platform/resource/transport/transport_urma_mem.cc | 60 | buff[%lu] 打印 GetBuf()->GetAddr() | 指针用 %lu | 同上 |
| 17 | src/legacy/ascend910/platform/task/rtsq_interact/aicpu_hccl_sqcq.cc | 46 | outValue:%p 打印 outVal（u64） | 非指针用 %p | u64 不是指针类型，用 %p 是 UB |
| 18 | src/base_comm/primitives/api_c_adpt/cpu_primitives_c_adpt.cc | 225 | key[0x%llx] 打印 key（char*） | char* 用 %llx | key 是字符串指针，%llx 期望 unsigned long long |
| 19 | src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc | 263 | key[0x%llx] 打印 key（char*） | char* 用 %llx | 同上 |
| 20 | src/base_comm/resources/ccu/ccu_transport/ccu_transport_.h | 57 | memInfo[%s] 打印 memInfo.data() | %s 越界读取 | std::array<char,N> 可能无 null 终止符，%s 越界 |
| 21 | src/base_comm/resources/ccu/ccu_transport/ccu_transport_.h | 67 | memInfo[%s] 打印 memInfo.data()（Unpack 函数） | %s 越界读取 | 同上 |
| 22 | src/base_comm/resources/ccu/ccu_representation/context/ccu_rep_context.cc | 156 | deafultDieId[0] + 传入 dieId 参数 | 多余参数 | [0] 是字面量，dieId 无对应说明符；deafult 拼写错误 |
| 23 | src/legacy/ascend950/framework/dfx/task_exception/task_exception_handler.cpp | 859 | "ccu runtime information is: %s", __func__ | 逻辑错误 | 应打印运行时信息，却传入 __func__（函数名） |

---

## MEDIUM（中）— size_t / uint64_t / pthread_t 格式不匹配

| 序号 | 文件 | 行号 | 格式说明符 | 实际类型 | 问题描述 |
|------|------|------|------------|----------|----------|
| 24 | src/legacy/ascend950/unified_platform/resource/transport/ub_mem_transport.cc | 588 | %u | sizeof→size_t | 64 位截断 |
| 25 | src/legacy/ascend950/unified_platform/resource/transport/ub_mem_transport.cc | 607 | %u | size_t | 64 位截断 |
| 26 | src/legacy/ascend950/unified_platform/resource/transport/ub_mem_transport.cc | 626 | %u | size_t | 64 位截断 |
| 27 | src/legacy/ascend950/framework/topo/virtual_topo.h | 89 | %u | size_t | 64 位截断 |
| 28 | src/legacy/ascend950/common/checkcrc.cc | 34 | %llu | size_t | 类型不严格匹配 |
| 29 | src/legacy/ascend950/unified_platform/resource/transport/p2p_transport.cc | 192 | %llu | size_t | 类型不严格匹配 |
| 30 | src/legacy/ascend950/unified_platform/resource/transport/p2p_transport.cc | 200 | %llu | size_t | 类型不严格匹配 |
| 31 | src/legacy/ascend950/unified_platform/resource/transport/ub_mem_transport.cc | 618 | %llu | size_t | 类型不严格匹配 |
| 32 | src/legacy/ascend950/unified_platform/resource/transport/ub_mem_transport.cc | 638 | %llu | size_t | 类型不严格匹配 |
| 33 | src/legacy/ascend950/unified_platform/resource/transport/ub_mem_transport.cc | 644 | %llu | size_t | 类型不严格匹配 |
| 34 | src/base_comm/resources/ccu/ccu_kernel/ccu_kernel.cc | 2223 | %lu | size_t | 类型不严格匹配 |
| 35 | src/base_comm/resources/ccu/ccu_kernel/ccu_kernel.cc | 2234 | %lu | size_t | 类型不严格匹配 |
| 36 | src/base_comm/resources/ccu/ccu_kernel/ccu_kernel.cc | 2253 | %lu | size_t | 类型不严格匹配 |
| 37 | src/base_comm/resources/ccu/ccu_kernel/ccu_kernel.cc | 2275 | %lu | uint32_t | %lu 期望 unsigned long，与 uint32_t 不匹配 |
| 38 | src/coll_communicator_mgr/dfx/hcclCommDfx.cc | 169 | %lu | u64 | 非 LP64 平台可能截断 |
| 39 | src/coll_communicator_mgr/dfx/hcclCommDfxLite.cc | 81 | %lu | u64 | 非 LP64 平台可能截断 |
| 40 | src/coll_communicator_mgr/dfx/hcclCommDfxLite.cc | 91 | %lu | u64 | 非 LP64 平台可能截断 |
| 41 | src/legacy/ascend950/framework/dfx/task_exception/task_exception_handler.cpp | 80 | %lu | size_t | 类型不严格匹配 |
| 42 | src/legacy/ascend950/framework/dfx/task_exception/task_exception_handler.cpp | 87 | %lu | size_t | 类型不严格匹配 |
| 43 | src/base_comm/resources/hccp/common/file_opt.c | 32 | %lu | strlen→size_t | 应使用 %zu |
| 44 | src/base_comm/resources/hccp/common/file_opt.c | 191 | %lu | size_t | 应使用 %zu |
| 45 | src/base_comm/resources/hccp/common/file_opt.c | 248 | %lu | size_t | 应使用 %zu |
| 46 | src/legacy/ascend910/platform/task/rtsq_interact/aicpu_hccl_sqcqv1.cc | 487 | %lu | uint64_t | 非 LP64 平台可能截断 |
| 47 | src/legacy/ascend910/platform/task/rtsq_interact/aicpu_hccl_sqcqv1.cc | 490 | %lu | uint64_t | 同上 |
| 48 | src/legacy/ascend910/platform/typical/typical_mr_manager.cc | 79 | %lu | uint64_t | 同上 |
| 49 | src/legacy/ascend910/pub_inc/aicpu/aicpu_hccl_sqcq.h | 670 | %lx | uint64_t | 非 LP64 平台可能截断 |
| 50 | src/coll_communicator_mgr/communicator/group_schedule_mgr/group_schedule_mgr.cc | 98 | %d | uint32_t（可能） | 有符号/无符号不匹配 |
| 51 | src/base_comm/resources/hccp/rdma_agent/hdc/async/ra_hdc_async.c | 124 | %lu | sizeof→size_t | 应使用 %zu |
| 52 | src/base_comm/resources/hccp/rdma_service/rs_ping.c | 86 | %lu | pthread_t | pthread_t 为不透明类型，%lu 不可移植 |
| 53 | src/base_comm/resources/hccp/rdma_service/rs_ping.c | 87 | %lu | pthread_t | 同上 |
| 54 | src/base_comm/resources/hccp/rdma_service/rs_ping.c | 155 | %lu | pthread_t | 同上 |
| 55 | src/base_comm/resources/hccp/rdma_service/rs_ping.c | 251 | %lu | pthread_t | 同上 |
| 56 | src/base_comm/resources/hccp/rdma_service/rs_epoll.c | 518 | %lu | pthread_t | 同上 |
| 57 | src/base_comm/resources/hccp/rdma_service/rs_epoll.c | 523 | %lu | pthread_t | 同上 |
| 58 | src/base_comm/resources/hccp/rdma_service/rs_epoll.c | 534 | %lu | pthread_t | 同上 |
| 59 | src/base_comm/resources/hccp/rdma_service/rs_epoll.c | 576 | %lu | pthread_t | 同上 |
| 60 | src/base_comm/resources/hccp/rdma_service/rs_epoll.c | 654 | %lu | pthread_t | 同上 |
| 61 | src/base_comm/resources/hccp/rdma_service/rs_epoll.c | 656 | %lu | pthread_t | 同上 |
| 62 | src/base_comm/resources/hccp/rdma_service/rs_epoll.c | 711 | %lu | pthread_t | 同上 |
| 63 | src/base_comm/resources/hccp/rdma_agent/hdc/ra_hdc_lite.c | 496 | %lu | pthread_t | 同上 |
| 64 | src/base_comm/resources/hccp/rdma_agent/hdc/ra_hdc_lite.c | 1156 | %lu | pthread_t | 同上 |
| 65 | src/base_comm/resources/hccp/rdma_agent/hdc/ra_hdc_lite.c | 1158 | %lu | pthread_t | 同上 |
| 66 | src/base_comm/resources/hccp/rdma_agent/hdc/ra_hdc_lite.c | 1180 | %lu | pthread_t | 同上 |

---

## LOW（低）— 格式串拼写/风格问题

| 序号 | 文件 | 行号 | 问题类型 | 问题描述 |
|------|------|------|----------|----------|
| 67 | src/legacy/ascend910/platform/task/dispatcher.cc | 498 | 格式串拼写错误 | count[%llu]] 双 ]] |
| 68 | src/legacy/ascend910/pub_inc/sal_pub.h | 85 | 显式 \n | "over warning Time\n" 日志框架自动换行，将产生双换行 |
| 69 | src/legacy/ascend910/platform/task/rtsq_interact/aicpu_hccl_sqcq.cc | 40 | 显式 \n | "halSqCqQuery base addr failed. ret = %d sqid:%d\n" 双换行 |
| 70 | src/base_comm/resources/hccp/netco/net_adapt/init/net_slog.c | 45 | printf 缺 \n | 输出可能不刷新 |
| 71 | src/base_comm/resources/hccp/netco/net_adapt/init/net_slog.c | 52 | printf 缺 \n | 同上 |
| 72 | src/legacy/ascend910/platform/common/sal.cc | 357 | printf 缺 \n | 同上 |
| 73 | src/legacy/ascend910/framework/common/src/json_utils.cc | 42 | printf 缺 \n | 同上 |
| 74 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 302 | LOG_INNER_ERR 缺 \n | 宏为 printf 别名，缺少换行 |
| 75 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 354 | LOG_INNER_ERR 缺 \n | 同上 |
| 76 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 392 | LOG_INNER_ERR 缺 \n | 同上 |
| 77 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 398 | LOG_INNER_ERR 缺 \n | 同上 |
| 78 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 404 | LOG_INNER_ERR 缺 \n | 同上 |
| 79 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 496 | LOG_INNER_ERR 缺 \n | 同上 |
| 80 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 536 | LOG_INNER_ERR 缺 \n | 同上 |
| 81 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 542 | LOG_INNER_ERR 缺 \n | 同上 |
| 82 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 574 | LOG_INNER_ERR 缺 \n | 同上 |
| 83 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 1040 | LOG_INNER_ERR 缺 \n | 同上 |
| 84 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 1075 | LOG_INNER_ERR 缺 \n | 同上 |
| 85 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 1214 | LOG_INNER_ERR 缺 \n | 同上 |
| 86 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 1234 | LOG_INNER_ERR 缺 \n | 同上 |
| 87 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_twl_timer.c | 1265 | LOG_INNER_ERR 缺 \n | 同上 |
| 88 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_base_timer.c | 350 | LOG_INNER_ERR 缺 \n | 同上 |
| 89 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_base_timer.c | 393 | LOG_INNER_ERR 缺 \n | 同上 |
| 90 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_base_timer.c | 399 | LOG_INNER_ERR 缺 \n | 同上 |
| 91 | src/base_comm/resources/hccp/netco/idl/src/plugin/twl_tmr/src/udf_base_timer.c | 424 | LOG_INNER_ERR 缺 \n | 同上 |
| 92 | src/base_comm/resources/ccu/ccu_representation/context/ccu_rep_context.cc | 156 | 拼写错误 | deafultDieId → defaultDieId |

---

## 统计总览

| 严重度 | 数量 | 修复优先级 | 典型问题 |
|--------|------|------------|----------|
| CRITICAL | 14 | 立即修复 | 格式串注入安全漏洞（2）、格式说明符颠倒 u%（12） |
| HIGH | 9 | 尽快修复 | 指针/非指针格式错配、%s 越界读取、多余参数、逻辑错误 |
| MEDIUM | 43 | 计划修复 | size_t/uint64_t/pthread_t 格式不匹配，当前 Linux AArch64 通常可运行但不可移植 |
| LOW | 26 | 择机修复 | 双换行、多余 ]、拼写错误、printf 缺 \n |
| **合计** | **92** | | |
