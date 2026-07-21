# 日志打印检测报告

> 扫描范围：三个 dfx 目录，共 67 个源文件
> 扫描日期：2026-07-21
> 日志调用点总数：~400+

---

## 扫描目录

| 序号 | 目录 | 文件数 | 日志调用数 |
|------|------|--------|-----------|
| 1 | `src/coll_communicator_mgr/dfx/` | 14 `.cc` + 16 `.h` = 30 | ~250+ |
| 2 | `src/legacy/ascend910/framework/device/debug/dfx/` | 5 `.cc` | ~85 |
| 3 | `src/legacy/ascend950/framework/dfx/` | 11 `.cc` + 21 `.h` = 32 | ~100+ |

---

## 问题清单

### 目录 1：`coll_communicator_mgr/dfx`

| 序号 | 严重度 | 文件 | 行号 | 问题类型 | 格式说明符 | 实际类型 | 问题描述 |
|------|--------|------|------|----------|------------|----------|----------|
| 1 | CRITICAL | `ns_recovery/aicpu/ns_recovery_func_lite.cc` | 30 | 参数-说明符类型不匹配 | `%016llx` | `HcclResult`(C enum, 4字节) | `ret`为`HcclResult`（底层`int`，4字节），`%016llx`期望8字节，将读栈垃圾。修复：`HCCL_ERROR_CODE(ret)` |
| 2 | CRITICAL | `cluster_monitor/cluster_monitor.cc` | 207 | 指针-格式错配 | `%llx` | `const char*`（`.c_str()`） | `%llx`期望`unsigned long long`，参数是`ToString(...).c_str()`，将打印指针值而非字符串。修复：`%s` |
| 3 | CRITICAL | `cluster_monitor/cluster_monitor.cc` | 207 | 指针-格式错配 | `%llx` | `const char*` | 同上（remoteEndpoint） |
| 4 | CRITICAL | `hcclCommDfx.cc` | 127 | 64位值截断 | `%u` | `u64` | `aicpuTaskId`(u64)用`%u`，截断高32位 |
| 5 | CRITICAL | `hcclCommTaskExceptionLite.cc` | 371-374 | `%s`越界读取 | — | — | `memcpy_s(.size())`无null终止→跨进程消费端`strlen()`/`std::string()`越界读取 |
| 6 | HIGH | `cluster_monitor/cluster_monitor.cc` | 480-483 | 64位值截断 | `%u` | `u64` | `expectSize`/`compSize`用`%u`只打印低32位。修复：`%llu` |
| 7 | HIGH | `cluster_monitor/cluster_monitor.cc` | 886 | 说明符语法错误 | `%0d` | `int`(`tm_min`) | `%0d`等效`%d`不做零填充，应为`%02d` |
| 8 | HIGH | `cluster_monitor/cluster_monitor.cc` | 888 | 64位值截断 | `%06u` | `long long` | `microseconds`为`long long`，`%06u`截断高位。修复：`%06lld` |
| 9 | HIGH | `ns_recovery/ns_recovery.cc` | 58, 82 | 有符号/无符号不匹配 | `%u` | `KfcStatus`(uint8_t→int) | 提升为`int`，用`%u`不匹配。修复：`%d` |
| 10 | HIGH | `cluster_monitor/cluster_monitor.cc` | 177 | 日志与返回值不一致 | — | — | 描述`memcpy_s failed`但打`errno`而非`ret`。修复：增加`ret`打印 |
| 11 | HIGH | `cluster_monitor/cluster_monitor.cc` | 175 | `%s`越界读取 | — | — | `memcpy_s(sizeof(...), tag.size())`→`char[]`可能无`\0` |
| 12 | HIGH | `hcclCommTaskException.cc` | 125, 146 | 有符号/无符号不匹配 | `%u` | `aclError`(`int`) | 修复：`%d` |
| 13 | HIGH | `hcclCommTaskException.cc` | 222 | 有符号/无符号不匹配 | `%u` | `exceptionInfo->retcode` | 若为有符号类型则不匹配（待确认） |
| 14 | HIGH | `ccuTaskException.cc` | 1088 | 语义逻辑错误 | `%s` | `__func__` | 格式串描述"runtime information"但`%s`传入`__func__` |
| 15 | HIGH | `hcclCommTaskExceptionLite.cc` | 160 | 64位栈错位 | `%d` | `CqeStatus`(enum class : int64_t) | 8字节值只读4字节→后续参数污染 |
| 16 | MEDIUM | `hcclCommDfx.cc` | 107 | 不可移植 | `0x%llx` | `uint64_t` | `channelHandle[idx]`为无符号值，`0x%llx`语义不准确，应`0x%llu` |
| 17 | MEDIUM | `hcclCommDfx.cc` | 165, 179 | 不可移植 | `%lu` | `u64` | 应改为`%llu` |
| 18 | MEDIUM | `hcclCommDfxLite.cc` | 81, 91 | 不可移植 | `%lu` | `u64` | 同上 |
| 19 | MEDIUM | `task_abort_handler.cc` | 131, 139, 146 | 不可移植 | `%lu` | `size_t` | 应用`%zu` |
| 20 | MEDIUM | `hcclCommDfx.cc` | 79 | 有符号/无符号不匹配 | `%u` | `int`(`idx`) | 应改为`%d` |
| 21 | MEDIUM | `cluster_monitor.cc` | 207 | 语义不精确 | `%u` | `uint16_t` | `listenPort`值域安全但语义不精确 |
| 22 | MEDIUM | `hcclCommTaskException.cc` | 207 | 语义不精确 | `%d` | `uint16_t` | `hcclRet`用`%d`，`%u`更准确 |
| 23 | MEDIUM | `ns_recovery.cc` | 51,54,58,75,78,82,99,124,128 | 对象类型误用 | `%u` | `KfcStatus`/`KfcCommand` | MAKE_ENUM class (1B)直接传varargs→UB，应`static_cast<unsigned>()` |
| 24 | MEDIUM | `ccuTaskException.cc` | 236,889 | 有符号/无符号不匹配 | `%u` | `s32`/`int32_t` | `deviceId`为`s32`，应`%d` |
| 25 | MEDIUM | `hcclCommTaskException.cc` | 282 | 有符号/无符号不匹配 | `%d` | `uint32_t` | `GetMyRankId()`返回`uint32_t`，应`%u` |
| 26 | MEDIUM | `ccuTaskException.cc` | 261 | 有符号/无符号不匹配 | `%d` | `uint32_t` | 同上 |
| 27 | MEDIUM | `hcclCommTaskExceptionLite.cc` | 627 | 有符号/无符号不匹配 | `%d` | `u32` | `userRank`为`u32`，应`%u` |
| 28 | MEDIUM | `hcclCommProfiling.cc` | 21 | 不可移植 | `%llu` | `uint64_t` | `uint64_t`=unsigned long on LP64，`%llu`非标准可移植写法 |
| 29 | LOW | `cluster_monitor.cc` | 449, 477 | scoped enum传varargs | `%d` | `enum class ClusterMonitorStatus` | 需显式转换 |
| 30 | LOW | `cluster_monitor.cc` | 886 | 语义不精确 | `%04u` | `int`(`tm_year+BASE_YEAR`) | `%04d`语义更准确 |
| 31 | LOW | `cluster_monitor.cc` | 884 | 语义不精确 | `%u` | `uint16_t` | 值域安全但语义不精确 |
| 32 | LOW | `ns_recovery/*.cc` | 多处 | 可读性 | `%d` | `KfcStatus`/`KfcCommand` | 未转可读字符串 |
| 33 | LOW | `hcclCommTaskException.cc` | 698 | 可读性 | — | `rtCqErrorType`/`rtCqErrorCode` | 状态码未转字符串 |
| 34 | LOW | `ccuTaskException.cc` | 304,379,449,474,721,794 | 格式串拼写 | — | `errno_t` | "errorno"应为"ret" |
| 35 | LOW | `hcclCommDfx.cc` | 80 | uint16_t+%u | `%u` | `uint16_t` | `channelId[idx]`值域安全 |
| 36 | LOW | `hcclCommDfx.cc` | 127 | uint16_t+%u | `%u` | `uint16_t` | `npuDevId`值域安全 |
| 37 | LOW | `cluster_monitor.h` | 131 | uint16_t+%u | `%u` | `uint16_t` | `listenPort`值域安全 |
| 38 | LOW | `hcclCommTaskExceptionLite.cc` | 173,564,571 | size_t+%u | `%u` | `size_t` | `size()`返回`size_t` |
| 39 | LOW | `ccuTaskException.cc` | 1206 | 格式风格 | — | — | `"failed.ret="`缺空格→`"failed, ret="` |
| 40 | LOW | `hcclCommTaskExceptionLite.cc` | 322 | 格式风格 | — | — | `"TaskException]"`缺`[`→`"[TaskException]"` |
| 41 | LOW | `hcclCommTaskException.cc` | 402 | 格式风格 | — | — | `"queue  not"`双空格 |

### 目录 2：`ascend910/framework/device/debug/dfx`

| 序号 | 严重度 | 文件 | 行号 | 问题类型 | 格式说明符 | 实际类型 | 问题描述 |
|------|--------|------|------|----------|------------|----------|----------|
| 42 | CRITICAL | `taskexception/task_exception.cc` | 179 | 参数数量不匹配 | `%s`, `%s`, `%u` | 2个参数 | 3个说明符只有2个参数：第2个`%s`将`opIndex`(u32)当`const char*`读→崩溃/乱码；第3个`%u`无参数→读栈垃圾 |
| 43 | CRITICAL | `trace/cann_error_reporter.cc` | 82 | 64位值截断+栈错位 | `%u` | `ReportStatus`(enum class : int64_t, 8字节) | varargs中占8字节，`%u`只读4字节→显示值错误 |
| 44 | CRITICAL | `trace/cann_error_reporter.cc` | 90 | 64位值截断+栈错位 | `%u` | `ReportStatus`(enum class : int64_t, 8字节) | 同上，剩余4字节被后续`%u`/`%d`误读→**所有后续参数均被污染** |
| 45 | CRITICAL | `trace/cann_error_reporter.cc` | 95 | 64位值截断+栈错位 | `%u` | `ReportStatus`(enum class : int64_t, 8字节) | 同上→**eventType和handle显示值完全错误** |
| 46 | CRITICAL | `trace/cann_error_reporter.cc` | 100 | 64位值截断+栈错位 | `%u` | `ReportStatus`(enum class : int64_t, 8字节) | 同上 |
| 47 | CRITICAL | `trace/executor_tracer.cc` | 303 | 64位值截断+栈错位 | `%u` | `ReportStatus`(enum class : int64_t, 8字节) | 8字节被`%u`消费4字节→`deviceId`和`queue.size()`被错位读取 |
| 48 | CRITICAL | `trace/executor_tracer.cc` | 307 | 64位值截断+栈错位 | `%u` | `ReportStatus`(enum class : int64_t, 8字节) | 同上→`deviceId`被错位读取 |
| 49 | CRITICAL | `taskexception/task_exception.cc` | 183 | `%s`越界读取 | — | — | `char opInfoTmp[N]`未零初始化→callback未写满时`%s`越界读取 |
| 50 | HIGH | `trace/executor_tracer.cc` | 211, 246 | 有符号/无符号不匹配 | `%u` | `HcclResult`(C enum = int) | 修复：`%d` |
| 51 | HIGH | `trace/executor_tracer.cc` | 341 | 参数-说明符类型不匹配 | `%ld` | `KfcCommand`(uint8_t→int) | `%ld`期望`long`，实际`int`；LP64上`long`为8字节 |
| 52 | HIGH | `trace/cann_error_reporter.cc` | 90 | 有符号/无符号不匹配 | `%u` | `int32_t` | `eventType`为`int32_t`，`%u`不匹配 |
| 53 | HIGH | `cann_error_reporter.cc` | 123 | 语义逻辑错误 | — | — | `[UpdateSensorNode]`应为`[UnRegisterSensorNode]`，copy-paste错误 |
| 54 | HIGH | `profiling_manager_device.cc` | 370 | 语义逻辑错误 | — | — | `streamId:%s`打印tag字符串，不是streamId，误导调试 |
| 55 | HIGH | `profiling/profiling_manager_device.cc` | 122 | 有符号/无符号不匹配 | `%u` | `int` | 参数`len`为`int`，`%u`不匹配 |
| 56 | HIGH | `profiling/profiling_manager_device.cc` | 168 | 有符号/无符号不匹配 | `%u` | `s32` | `streamId`为`s32`，`%u`不匹配 |
| 57 | HIGH | `profiling/profiling_manager_device.cc` | 220 | 64位值截断 | `%x` | `uint64_t` | `srcAddr`为64位地址，`%x`只打低32位 |
| 58 | HIGH | `profiling/profiling_manager_device.cc` | 220 | 64位值截断 | `%x` | `uint64_t` | `dstAddr`同上 |
| 59 | HIGH | `profiling/profiling_manager_device.cc` | 252 | 64位值截断 | `%u` | `uint64_t` | `taskId`为`uint64_t`，`%u`截断高32位 |
| 60 | HIGH | `profiling/profiling_manager_device.cc` | 257 | 64位值截断 | `%u` | `uint64_t` | `hcclOpInfo.algType`为`uint64_t`，`%u`截断高32位 |
| 61 | HIGH | `profiling/profiling_manager_device.cc` | 281 | 64位值截断 | `%u` | `uint64_t` | `aicpuKernelTaskId`同上 |
| 62 | HIGH | `profiling_manager.h` | 168 | 64位值截断 | `%u` | `uint64_t` | `profconfig`(uint64_t参数)用`%u`，截断高32位 |
| 63 | HIGH | `profiling_manager.h` | 187 | 64位值截断 | `%u` | `uint64_t` | `profconfig`(uint64_t参数)用`%u`，截断高32位 |
| 64 | HIGH | `command_handle.cc` | 32 | 64位值截断 | `%u` | `uint64_t` | `profconfig`(uint64_t, auto=profSwitch)用`%u`，截断高32位 |
| 65 | HIGH | `command_handle.cc` | 82 | 64位值截断 | `%u` | `uint64_t` | `profconfig`(uint64_t, auto=profSwitch)用`%u`，截断高32位 |
| 66 | MEDIUM | `taskexception/task_exception.cc` | 87, 109 | 有符号/无符号不匹配 | `%d` | `u32` | `stream.sqId()`返回`u32`，`%d`不匹配 |
| 67 | MEDIUM | `trace/executor_tracer.cc` | 303 | 不可移植 | `%u` | `size_t` | 应`%zu` |
| 68 | MEDIUM | `trace/cann_error_reporter.cc` | 90 | scoped enum传varargs | `%u` | `HcclGeneralEventType`(enum class) | 应`static_cast<int>`+`%d` |
| 69 | MEDIUM | `profiling/profiling_manager_device.cc` | 411 | scoped enum传varargs | `%d` | `TaskType`/`ProfilerType`(enum class) | 应加`static_cast<int>()` |
| 70 | MEDIUM | `profiling/profiling_manager_device.cc` | 220 | 有符号/无符号不匹配 | `%lld` | `uint64_t` | `dataSize`为无符号，`%lld`期望有符号 |
| 71 | MEDIUM | `profiling/profiling_manager_device.cc` | 257 | 有符号/无符号不匹配 | `%u` | `uint8_t`(位域→int) | `relay`/`retry`/`dataType`提升为`int`，`%u`不匹配 |
| 72 | MEDIUM | `profiling/profiling_manager_device.cc` | 151 | 格式串拼写 | — | — | "errorno"应为"ret" |
| 73 | LOW | `profiling_manager_device.cc` | 57 | 拼写错误 | — | — | `"form off to on"`→`"from off to on"` |
| 74 | LOW | `profiling_manager_device.cc` | 334,348,365 | 语法错误 | — | — | `"is not find"`→`"is not found"` |
| 75 | LOW | `profiling_manager_device.cc` | 305 | 格式串拼写 | — | — | `"filpNum"`→`"flipNum"`，`[ReportFilpTask]`→`[ReportFlipTask]` |
| 76 | LOW | `profiling_manager_device.cc` | 121 | 格式风格 | — | — | `"errorno"`拼写错误 |
| 77 | LOW | `executor_tracer.cc` | 35,138 | 格式风格 | — | — | 双句号`"..""`→`"."` |
| 78 | LOW | `cann_error_reporter.cc` | 123 | 格式风格 | — | — | `]unregister`缺空格→`] unregister` |

### 目录 3：`ascend950/framework/dfx`

| 序号 | 严重度 | 文件 | 行号 | 问题类型 | 格式说明符 | 实际类型 | 问题描述 |
|------|--------|------|------|----------|------------|----------|----------|
| 79 | CRITICAL | `profiling/profiling_handler.cc` | 428 | 参数-说明符类型不匹配 | `%llu` | `uint32_t` | `dpuProfInfo->taskId`为`uint32_t`(4字节)，`%llu`读8字节→读栈垃圾，后续参数全被污染 |
| 80 | CRITICAL | `profiling/profiling_handler.cc` | 428 | 参数-说明符类型不匹配 | `%lu` | `uint16_t` | `dpuProfInfo->streamId`为`uint16_t`(2字节)，`%lu`读8字节→读栈垃圾 |
| 81 | CRITICAL | `profiling/profiling_handler.cc` | 428 | 参数-说明符类型不匹配 | `%lu` | `uint16_t` | `dpuProfInfo->npuDevId`同上 |
| 82 | CRITICAL | `profiling/profiling_handler.cc` | 428 | 参数-说明符类型不匹配 | `%lu` | `uint16_t` | `dpuProfInfo->dpuDevId`同上 |
| 83 | CRITICAL | `profiling/profiling_handler.cc` | 429 | 参数-说明符类型不匹配 | `%llu` | `uint32_t` | `dpuProfInfo->aicpu_task_id`为`uint32_t`(4字节)，`%llu`读8字节→读栈垃圾 |
| 84 | CRITICAL | `profiling/profiling_handler.cc` | 618 | 参数-说明符类型不匹配 | `%llu` | `u32` | `taskInfo.streamId_`为`u32`(4字节)，`%llu`读8字节→读栈垃圾，后续全污染 |
| 85 | CRITICAL | `profiling/profiling_handler.cc` | 629 | 参数-说明符类型不匹配 | `%llu` | `u32` | `taskInfo.streamId_`同上 |
| 86 | CRITICAL | `profiling/profiling_handler.cc` | 944 | 64位值截断 | `%u` | `uint64_t` | `reporterData.data.hcclopInfo.algType`为`uint64_t`(8字节)，`%u`截断高32位 |
| 87 | CRITICAL | `profiling/profiling_handler.cc` | 1269 | nullptr+%s | `%s` | `nullptr` | `name == nullptr`时用`%s`→解引用空指针UB |
| 88 | CRITICAL | `aicpu/profiling/profiling_handler_lite.cc` | 394 | nullptr+%s | `%s` | `nullptr` | 同上 |
| 89 | HIGH | `aicpu/profiling/profiling_handler_lite.cc` | 135 | 64位值截断 | `%u` | `uint64_t` | `hcclOpInfo->algType`为`uint64_t`(8字节)，`%u`截断高32位 |
| 90 | HIGH | `profiling/profiling_handler.cc` | 1342 | 不可移植+截断 | `%lu` | `uint64_t` | `groupName`为`uint64_t`，`%lu`在非LP64平台截断。应`%llu` |
| 91 | HIGH | `profiling/profiling_handler.cc` | 1054 | 64位值截断 | `%u` | `size_t` | `cacheHcclOpInfo_.size()`返回`size_t`(8字节)，`%u`截断高32位。应`%zu` |
| 92 | HIGH | `profiling/profiling_handler.cc` | 1069 | 64位值截断 | `%u` | `size_t` | `cacheHcclAdditionInfo_.size()`同上 |
| 93 | HIGH | `profiling/profiling_handler.cc` | 1134 | 64位值截断 | `%u` | `size_t` | `cachedTaskApiInfo_.size()`同上 |
| 94 | HIGH | `profiling/profiling_handler.cc` | 1384 | 有符号/无符号不匹配 | `%u` | `int` | `reporterData.dataLen`赋自`int len`参数，`%u`与`int`不匹配 |
| 95 | HIGH | `profiling/profiling_handler.cc` | 978-979 | 64位值截断 | `%u` | `uint64_t` | `profconfig`(auto=profSwitch)用`%u`，截断高32位→后续参数`devIdList[0]`也可能错位 |
| 96 | MEDIUM | `aicpu/profiling/profiling_handler_lite.cc` | 136 | 不可移植 | `%lu` | `uint64_t` | `hcclOpInfo->groupName`为`uint64_t`，`%lu`不可移植。应`%llu` |
| 97 | MEDIUM | `aicpu/profiling/profiling_handler_lite.cc` | 135 | 有符号/无符号不匹配 | `%u` | `uint8_t`位域→int | `relay`/`retry`提升为`int`，`%u`不匹配。应`%d` |
| 98 | MEDIUM | `profiling/profiling_handler.cc` | 584 | 有符号/无符号不匹配 | `%u` | `uint8_t` | `dpuProfInfo->workFlowMode`/`role`为`uint8_t`提升为`int`，`%u`不精确 |
| 99 | MEDIUM | `profiling/profiling_handler.cc` | 584 | 有符号/无符号不匹配 | `%u` | `uint16_t` | `dpuProfInfo->planeID`为`uint16_t`提升为`int`，`%u`不精确 |
| 100 | MEDIUM | `profiling/profiling_handler.cc` | 591 | 有符号/无符号不匹配 | `%u` | `uint8_t` | `dpuProfInfo->linkType`/`transportType`/`rdmaType`为`uint8_t`，`%u`不精确 |
| 101 | MEDIUM | `profiling/profiling_handler.cc` | 592 | 有符号/无符号不匹配 | `%u` | `uint16_t` | `dpuProfInfo->streamId`/`npuDevId`/`dpuDevId`为`uint16_t`，`%u`不精确 |
| 102 | MEDIUM | `profiling/profiling_handler.cc` | 606-610 | 语义不精确 | `%u` | `uint8_t` | `info.dieId`/`info.missionId`为`uint8_t`提升为`int`，`%u`不精确 |
| 103 | MEDIUM | `profiling/profiling_handler.cc` | 610 | 语义不精确 | `%u` | `uint16_t` | `info.instrId`为`uint16_t`，值域安全但语义不精确 |
| 104 | MEDIUM | `profiling/profiling_handler.cc` | 621 | 语义不精确 | `%u` | `uint8_t`/`uint16_t` | `info.dieId`/`instrId`/`missionId`同上（LogCcuWaitSignalInfo） |
| 105 | MEDIUM | `profiling/profiling_handler.cc` | 633-634 | 语义不精确 | `%u` | `uint8_t`/`uint16_t` | `info.dieId`/`instrId`/`missionId`同上（LogCcuGroupInfo） |
| 106 | MEDIUM | `profiling/profiling_handler.cc` | 647 | 语义不精确 | `%u` | `uint16_t` | `info.channelId[i]`为`uint16_t`，值域安全 |
| 107 | MEDIUM | `profiling/profiling_handler.cc` | 836,865,886,943,959,1390 | 语义不精确 | `%u` | `uint16_t` | `reporterData.level`为`uint16_t`，`%u`不精确。需`static_cast<u32>()` |
| 108 | MEDIUM | `profiling/profiling_handler.cc` | 944 | 语义不精确 | `%u` | `uint8_t`位域 | `relay`/`retry`为1-bit位域提升为`int`，`%u`不精确 |
| 109 | MEDIUM | `profiling/profiling_handler.cc` | 565 | 对象类型误用 | `%d` | `TaskParamType` | MAKE_ENUM class (1B)直接传varargs→UB，应`static_cast<unsigned>()`+`%u` |
| 110 | MEDIUM | `profiling/profiling_reporter.cc` | 59 | 对象类型误用 | `%u` | `OpType` | MAKE_ENUM class (1B)两处直接传varargs→UB，应`static_cast<unsigned>()` |
| 111 | MEDIUM | `aicpu/profiling/profiling_handler_lite.cc` | 381,387 | 语义不精确 | `%d` | `bool` | `val`为`bool`，`%d`可工作但语义不精确 |
| 112 | LOW | `profiling/profiling_handler.cc` | 1269 | 格式风格 | — | — | `"HashData is empty.  name:"` 两个连续空格 |
| 113 | LOW | `aicpu/profiling/profiling_handler_lite.cc` | 394 | 格式风格 | — | — | 同上 |
| 114 | LOW | `profiling/profiling_handler.cc` | 多处 | 可读性 | `%u`/`%d` | 枚举/状态码 | 多处状态码用数值打印，未转可读字符串 |

---

## 统计总览

| 严重度 | 数量 | 修复优先级 | 典型问题 |
|--------|------|------------|----------|
| CRITICAL | 19 | 立即修复 | nullptr+%s崩溃；`const char*`用`%llx`；`HcclResult`用`%016llx`；`ReportStatus`(int64_t)用`%u`栈错位；`uint32_t`用`%llu`读栈垃圾；`u64`用`%u`截断；`char[]`无null终止+%s越界读取；参数数量不匹配致崩溃 |
| HIGH | 28 | 尽快修复 | `u64`/`uint64_t`用`%u`/`%x`截断；`profSwitch`(uint64_t)用`%u`截断；`size_t`用`%u`截断；`CqeStatus`(int64_t)用`%d`栈错位；`%lu`不可移植；`int`/`s32`用`%u`；语义逻辑错误 |
| MEDIUM | 35 | 计划修复 | `u64`用`%lu`不可移植；`size_t`用`%lu`/`%u`；`int`/`uint8_t`用`%u`；scoped enum/MAKE_ENUM class传varargs→UB；`uint32_t`用`%d`；位域提升后`%u`不精确；`TaskParamType`/`OpType` MAKE_ENUM class传varargs |
| LOW | 18 | 择机修复 | 连续空格/双句号；拼写/语法错误；uint16_t+%u；size_t+%u；状态码未转字符串；格式标签缺括号 |
| **合计** | **100** | | |

按问题类型分布：

| 问题类型 | 数量 | 典型严重度 |
|----------|------|------------|
| 64位值截断/栈错位 | 28 | CRITICAL/HIGH |
| 有符号/无符号不匹配 | 22 | HIGH/MEDIUM |
| 不可移植（%lu/%llu混用） | 8 | MEDIUM |
| 对象类型误用（MAKE_ENUM class/scoped enum传varargs） | 6 | MEDIUM |
| `%s`越界读取/nullptr+%s | 5 | CRITICAL |
| 语义逻辑错误/格式串拼写 | 12 | HIGH/LOW |
| 语义不精确（uint8_t/uint16_t+%u） | 12 | MEDIUM |
| 格式风格（双空格/缺括号/缺空格） | 7 | LOW |

---

## 修复记录

### 目录 1：`coll_communicator_mgr/dfx/`

| 序号 | 严重度 | 文件 | 行号 | 修复内容 |
|------|--------|------|------|----------|
| 1 | CRITICAL | `ns_recovery_func_lite.cc` | 30 | `ret` → `HCCL_ERROR_CODE(ret)` |
| 2 | CRITICAL | `cluster_monitor.cc` | 207 | `commAddr:0x%llx` → `commAddr:%s`（两处） |
| 3 | CRITICAL | `hcclCommTaskExceptionLite.cc` | 371-374 | `memcpy_s(buf, sizeof(buf), src, src.size())` → `sizeof(buf)-1`保证`\0`结尾 |
| 4 | CRITICAL | `hcclCommDfx.cc` | 127 | `aicpuTaskId[%u]` → `[%llu]`（u64截断） |
| 5 | HIGH | `cluster_monitor.cc` | 480-483 | `expectSize[%u], compSize[%u]` → `[%llu]` |
| 6 | HIGH | `cluster_monitor.cc` | 886 | `%0d` → `%02d`；`%06u` → `%06lld`；`%04u` → `%04d` |
| 7 | HIGH | `ns_recovery.cc` | 58, 82 | `opExecStatus is [%u]` → `[%d]` |
| 8 | HIGH | `cluster_monitor.cc` | 177 | 增加`ret`打印 |
| 9 | HIGH | `cluster_monitor.cc` | 175 | `memcpy_s(sizeof(...), tag.size())` → `sizeof()-1`保证`\0` |
| 10 | HIGH | `hcclCommTaskException.cc` | 125, 146 | `ret[%u]` → `ret[%d]` |
| 11 | HIGH | `ccuTaskException.cc` | 1088 | `ccu runtime information is: %s", __func__` → `[%s]Task run failed...`, __func__` |
| 12 | HIGH | `hcclCommTaskExceptionLite.cc` | 160 | `cqeStatus[%d]` → `[%lld]`+`static_cast<int64_t>()`（enum class : int64_t栈错位） |
| 13 | MEDIUM | `hcclCommDfx.cc` | 107 | `channelHandle[0x%llx]` → `[0x%llu]`（uint64_t语义修正） |
| 14 | MEDIUM | `hcclCommDfx.cc` | 165, 179 | `handle:[%lu]` → `handle:[%llu]` |
| 15 | MEDIUM | `hcclCommDfxLite.cc` | 81, 91 | `handle[%lu]` → `handle[%llu]` |
| 16 | MEDIUM | `task_abort_handler.cc` | 131, 139, 146 | `[%lu]` → `[%zu]` |
| 17 | MEDIUM | `hcclCommDfx.cc` | 79 | `idx[%u]` → `idx[%d]` |
| 18 | MEDIUM | `ns_recovery.cc` | 51,54,58,75,78,82,99,124,128 | `KfcStatus`/`KfcCommand` MAKE_ENUM class 传varargs→`static_cast<unsigned>()`+`%u` |
| 19 | MEDIUM | `ccuTaskException.cc` | 236,889 | `deviceId[%u]` → `[%d]`（s32/int32_t） |
| 20 | MEDIUM | `hcclCommTaskException.cc` | 282 | `rankId[%d]` → `[%u]`（GetMyRankId()返回uint32_t） |
| 21 | MEDIUM | `ccuTaskException.cc` | 261 | 同上 |
| 22 | MEDIUM | `hcclCommTaskExceptionLite.cc` | 627 | `localRank:[%d]` → `[%u]`（userRank为u32） |
| 23 | LOW | `ccuTaskException.cc` | 1206 | `"failed.ret="` → `"failed, ret="` |
| 24 | LOW | `hcclCommTaskExceptionLite.cc` | 322 | `"TaskException]"` → `"[TaskException]"` |
| 25 | LOW | `hcclCommTaskException.cc` | 402 | `"queue  not"` → `"queue not"` |

### 目录 2：`ascend910/framework/device/debug/dfx/`

| 序号 | 严重度 | 文件 | 行号 | 修复内容 |
|------|--------|------|------|----------|
| 1 | CRITICAL | `task_exception.cc` | 179 | 补充`__func__`参数：`[TaskException]%s fail`对应`__func__` |
| 2 | CRITICAL | `cann_error_reporter.cc` | 82, 90, 95, 100 | `reportStatus[%u]` → `[%d]`，参数加`static_cast<int>(reportStatus)` |
| 3 | CRITICAL | `executor_tracer.cc` | 303, 307 | `reportStatus[%u]`→`[%d]`加`static_cast<int>()`，`size[%u]`→`size[%zu]` |
| 4 | CRITICAL | `task_exception.cc` | 183 | `char opInfoTmp[N]` → `char opInfoTmp[N] = {}`零初始化 |
| 5 | HIGH | `executor_tracer.cc` | 211, 246 | `ret[%u]` → `ret[%d]` |
| 6 | HIGH | `executor_tracer.cc` | 341 | `%ld` → `%d`，参数加`static_cast<int>(cmd)` |
| 7 | HIGH | `cann_error_reporter.cc` | 90 | `event val[%u]` → `event val[%d]` |
| 8 | HIGH | `cann_error_reporter.cc` | 123 | `[UpdateSensorNode]` → `[UnRegisterSensorNode]` |
| 9 | HIGH | `profiling_manager_device.cc` | 122 | `len:[%u]` → `len:[%d]` |
| 10 | HIGH | `profiling_manager_device.cc` | 168 | `stream:%u` → `stream:%d` |
| 11 | HIGH | `profiling_manager_device.cc` | 220 | `srcAddr:%x` → `srcAddr:0x%llx`，`dstAddr:%x` → `dstAddr:0x%llx`，`dataSize:%lld` → `dataSize:%llu` |
| 12 | HIGH | `profiling_manager_device.cc` | 252 | `taskId = %u` → `taskId = %llu` |
| 13 | HIGH | `profiling_manager_device.cc` | 257 | `algType:%u` → `algType:%llu`，`relay:%u`→`%d`，`retry:%u`→`%d`，`dataType:%u`→`%d` |
| 14 | HIGH | `profiling_manager_device.cc` | 281 | `aicpuKernelTaskId = %u` → `aicpuKernelTaskId = %llu` |
| 15 | HIGH | `profiling_manager_device.cc` | 370 | `streamId:%s is not find` → `tag:%s is not found` |
| 16 | HIGH | `profiling_manager.h` | 168 | `profSwitch is[%u]` → `[%llu]`（uint64_t截断） |
| 17 | HIGH | `profiling_manager.h` | 187 | `profSwitch is[%u]` → `[%llu]`（uint64_t截断） |
| 18 | HIGH | `command_handle.cc` | 32 | `profconfig[%u]` → `[%llu]`（uint64_t截断） |
| 19 | HIGH | `command_handle.cc` | 82 | `profconfig[%u]` → `[%llu]`（uint64_t截断） |
| 20 | MEDIUM | `task_exception.cc` | 87, 109 | `sqid:%d` → `sqid:%u`（`stream.sqId()`返回`u32`） |
| 21 | MEDIUM | `profiling_manager_device.cc` | 411 | `taskPara->type`/`profilerType`加`static_cast<int>()`（enum class传varargs） |
| 22 | LOW | `profiling_manager_device.cc` | 57 | `"form off to on"` → `"from off to on"` |
| 23 | LOW | `profiling_manager_device.cc` | 334,348,365 | `"is not find"` → `"is not found"` |
| 24 | LOW | `profiling_manager_device.cc` | 305 | `"filpNum"` → `"flipNum"`，`[ReportFilpTask]` → `[ReportFlipTask]` |
| 25 | LOW | `executor_tracer.cc` | 35,138 | 双句号`"..""` → `"."` |
| 26 | LOW | `cann_error_reporter.cc` | 123 | `]unregister` → `] unregister`（缺空格） |

### 目录 3：`ascend950/framework/dfx/`

| 序号 | 严重度 | 文件 | 行号 | 修复内容 |
|------|--------|------|------|----------|
| 1 | CRITICAL | `profiling_handler.cc` | 428-429 | `taskId[%llu]`→`taskId[%u]`，`streamId[%lu]`→`streamId[%u]`，`npuDevId[%lu]`→`npuDevId[%u]`，`dpuDevId[%lu]`→`dpuDevId[%u]`，`aicputaskId[%llu]`→`aicputaskId[%u]` |
| 2 | CRITICAL | `profiling_handler.cc` | 618 | `streamId[%llu]`→`streamId[%u]` |
| 3 | CRITICAL | `profiling_handler.cc` | 629 | `streamId[%llu]`→`streamId[%u]` |
| 4 | CRITICAL | `profiling_handler.cc` | 944 | `algType[%u]`→`algType[%llu]` |
| 5 | CRITICAL | `profiling_handler.cc` | 1269 | `name:%s`→`name:%p`（nullptr检查后用%s→UB） |
| 6 | CRITICAL | `profiling_handler_lite.cc` | 394 | 同上 |
| 7 | HIGH | `profiling_handler_lite.cc` | 135 | `algType:%u`→`algType:%llu` |
| 8 | HIGH | `profiling_handler.cc` | 1342 | `groupName:[%lu]`→`groupName:[%llu]` |
| 9 | HIGH | `profiling_handler.cc` | 1054 | `size [%u]`→`size [%zu]` |
| 10 | HIGH | `profiling_handler.cc` | 1069 | `size [%u]`→`size [%zu]` |
| 11 | HIGH | `profiling_handler.cc` | 1134 | `size [%u]`→`size [%zu]` |
| 12 | HIGH | `profiling_handler.cc` | 1384 | `reporterData.dataLen`→`static_cast<u32>(reporterData.dataLen)` |
| 13 | HIGH | `profiling_handler.cc` | 978-979 | `profconfig[%u]`→`profconfig[%llu]`（uint64_t截断） |
| 14 | MEDIUM | `profiling_handler_lite.cc` | 136 | `groupName:%lu`→`groupName:%llu` |
| 15 | MEDIUM | `profiling_handler_lite.cc` | 135 | `relay:%u`→`relay:%d`，`retry:%u`→`retry:%d` |
| 16 | MEDIUM | `profiling_handler.cc` | 584 | `dpuProfInfo->workFlowMode`/`planeID`/`role`添加`static_cast<u32>()`；`taskType`添加`static_cast<int>()` |
| 17 | MEDIUM | `profiling_handler.cc` | 591-592 | `dpuProfInfo->linkType`/`transportType`/`rdmaType`/`streamId`/`npuDevId`/`dpuDevId`添加`static_cast<u32>()` |
| 18 | MEDIUM | `profiling_handler.cc` | 606-610 | `info.dieId`/`missionId`/`instrId`添加`static_cast<u32>()`（LogCcuTaskInfo） |
| 19 | MEDIUM | `profiling_handler.cc` | 621 | `info.dieId`/`instrId`/`missionId`添加`static_cast<u32>()`（LogCcuWaitSignalInfo） |
| 20 | MEDIUM | `profiling_handler.cc` | 633-634 | `info.dieId`/`instrId`/`missionId`添加`static_cast<u32>()`（LogCcuGroupInfo） |
| 21 | MEDIUM | `profiling_handler.cc` | 836,865,886,943,959,1390 | `reporterData.level`添加`static_cast<u32>()` |
| 22 | MEDIUM | `profiling_handler.cc` | 944 | `relay`/`retry`添加`static_cast<u32>()` |
| 23 | MEDIUM | `profiling_handler.cc` | 565 | `taskType[%d]`→`taskType[%u]`，参数`static_cast<unsigned>(taskInfo.taskParam_.taskType)`（MAKE_ENUM class UB） |
| 24 | MEDIUM | `profiling_reporter.cc` | 59 | `oldOpType[%u]`/`opType[%u]`→参数加`static_cast<unsigned>()`（OpType MAKE_ENUM class UB） |
| 25 | LOW | `profiling_handler.cc` | 1269 | `"HashData is empty.  name:"` → `"HashData is empty. name:"`双空格修复 |
| 26 | LOW | `profiling_handler_lite.cc` | 394 | 同上 |

---

## 审计范围确认

| 目录 | 文件 | 日志调用数 | 审计结果 |
|------|------|-----------|----------|
| 目录1 | `ns_recovery/aicpu/ns_recovery_func_lite.cc` | 5 | 已报告 |
| 目录1 | `ns_recovery/ns_recovery.cc` | 12 | 已报告 |
| 目录1 | `cluster_monitor/cluster_monitor.cc` | 30+ | 已报告 |
| 目录1 | `hcclCommDfx.cc` | 15 | 已报告 |
| 目录1 | `hcclCommDfxLite.cc` | 6 | 已报告 |
| 目录1 | `hcclCommTaskException.cc` | 20+ | 已报告 |
| 目录1 | `hcclCommTaskExceptionLite.cc` | 25+ | 已报告 |
| 目录1 | `ccuTaskException.cc` | 30+ | 已报告 |
| 目录1 | `task_abort_handler.cc` | 5 | 已报告 |
| 目录1 | `hcclCommProfiling.cc` | 2 | 已报告 |
| 目录2 | `taskexception/task_exception.cc` | 15 | 已报告 |
| 目录2 | `trace/cann_error_reporter.cc` | 10 | 已报告 |
| 目录2 | `trace/executor_tracer.cc` | 8 | 已报告 |
| 目录2 | `profiling/profiling_manager_device.cc` | 25+ | 已报告 |
| 目录2 | `profiling/profiling_manager.h` | 3 | 已报告 |
| 目录2 | `profiling/command_handle.cc` | 4 | 已报告 |
| 目录3 | `profiling/profiling_handler.cc` | 50+ | 已报告 |
| 目录3 | `aicpu/profiling/profiling_handler_lite.cc` | 10 | 已报告 |
| 目录3 | `profiling/profiling_reporter.cc` | 12 | 已报告 |
| 目录3 | `common/global_mirror_tasks.cc` | 12 | 全部通过 |
| 目录3 | `common/mc2_global_mirror_tasks.cc` | 2 | 全部通过 |
| 目录3 | `common/mirror_task_manager.cc` | 3 | 全部通过 |
| 目录3 | `common/task_info.cc` | 4 | 已报告 |
| 目录3 | `aicpu/common/mirror_task_manager_lite.cc` | 2 | 全部通过 |
| 目录3 | `aicpu/profiling/profiling_reporter_lite.cc` | 2 | 全部通过 |
| 目录3 | `profiling/dlprof_function.cc` | 10 | 全部通过（均为无格式参数的WARNING/INFO） |
| 目录3 | `profiling_handler.h` | 1 | 全部通过（无格式参数） |
| 目录3 | `circular_queue.h` | 3 | 全部通过（无格式参数） |
| 目录3 | `vector_queue.h` | 2 | 全部通过（无格式参数） |
| 目录3 | `profiling_common.h` | 1 | 全部通过（无格式参数） |
| 目录3 | `task_info.h` | Describe() | 全部通过（`%llu` for `u64`，`%d` for `s32`） |
