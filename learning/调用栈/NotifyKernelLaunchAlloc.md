# NotifyKernelLaunchAlloc 调用栈

## 调用栈（自顶向下）

```
HcclAllocNotify (C API 入口)
  src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc:313
  ├─ 参数校验（comm / commEngine / notifyType / notifyNum）
  └─ 根据 communicator 类型分派：
     ├─ V2:  engineResMgr->HcclAllocNotify(...)   (thread_c_adpt.cc:349)
     └─ V1:  engineResMgr.HcclAllocNotify(...)    (thread_c_adpt.cc:353)

CommEngineResMgr::HcclAllocNotify
  src/legacy/ascend910/framework/communicator/impl/independent_op/resource/engine/comm_engine_res_manager.cc:66
  └─ notifyMgr_->HcclAllocNotify(...)

NotifyManager::HcclAllocNotify
  src/legacy/ascend910/framework/communicator/impl/independent_op/resource/engine/notify_manager.cc:108
  ├─ NotifyTypeToNotifyLoadType 转换
  ├─ 循环构建 LocalNotify（Init/SetIpc）
  ├─ isAicpu 分支：
  │   ├─ callbacks_.kernelLaunchAicpuCommInit()  (首次初始化 AICPU 通信)
  │   └─ AicpuLaunchMgr::NotifyKernelLaunchAlloc(newNotifys, commId_, handles, binHandle_)
  │                                                   notify_manager.cc:140
  └─ 注册到 notifysInfo_ / notifys_ / handleBlocks_

AicpuLaunchMgr::NotifyKernelLaunchAlloc        ← 目标函数
  src/legacy/ascend910/.../engine/aicpu_launch_manager.cc:297
  ├─ DeviceMem::alloc(handleLen)               分配 device 侧 NotifyHandle 缓冲
  ├─ PrepareAicpuNotifyParam(opParam, ...)      填充 NotifyMgrAicpuParam
  │     aicpu_launch_manager.cc:263
  ├─ NotifyManager::GetBinNotifys(...)          获取 notify unique id
  │     notify_manager.cc:64
  ├─ memcpy_s -> opParam.notifyParam            拷贝 uid
  ├─ LaunchNotifyKernel(opParam, binCustomHandle)
  │     aicpu_launch_manager.cc:280
  │     ├─ hrtStreamSetMode(AICPU stream)
  │     ├─ DeviceMem::alloc + hrtMemSyncCopy(H2D) 拷贝 opParam 到 device
  │     ├─ KernelLaunchAicpuCustom("RunAicpuIndOpNotify", ...)
  │     │     aicpu_launch_manager.cc:28   ← 实际下发 AICPU kernel
  │     └─ hcclStreamSynchronize
  └─ hrtMemSyncCopy(D2H) 把 deviceHandle 回拷到 hostHandle
```

## 关键点

- **入口**: `HcclAllocNotify` 是对外 C API（`thread_c_adpt.cc:313`），区分 V2/V1 communicator 走 `CommEngineResMgr`。
- **核心条件**: 仅当 `commEngine == COMM_ENGINE_AICPU(_TS)` 时才会进入 `NotifyKernelLaunchAlloc`（`notify_manager.cc:118,133`），并保证 `kernelLaunchAicpuCommInit` 已执行一次。
- **AICPU kernel 下发**: `NotifyKernelLaunchAlloc` → `LaunchNotifyKernel` → `KernelLaunchAicpuCustom`，kernel 名为 `RunAicpuIndOpNotify`，在 AICPU stream 上同步执行。
- **数据回流**: kernel 执行完后通过 `hrtMemSyncCopy` 把 device 侧分配的 `NotifyHandle` 拷回 host，供后续 notify wait/record 使用。
- **对称释放**: 对应的 free 链路是 `HcommFreeNotify` → `NotifyKernelLaunchFree`（`aicpu_launch_manager.cc:335`）。

## 涉及源文件

| 文件 | 角色 |
| --- | --- |
| `src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc` | C API 入口 |
| `src/legacy/ascend910/framework/communicator/impl/independent_op/resource/engine/comm_engine_res_manager.cc` | 资源管理转发层 |
| `src/legacy/ascend910/framework/communicator/impl/independent_op/resource/engine/notify_manager.cc` | Notify 管理器，区分 AICPU/Host 分支 |
| `src/legacy/ascend910/framework/communicator/impl/independent_op/resource/engine/aicpu_launch_manager.cc` | AICPU kernel 下发与回拷实现 |
