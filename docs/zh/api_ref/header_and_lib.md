# HCOMM 对外头文件与库文件说明

## 概述

HCOMM（Huawei Communication，华为通信基础库）是 HCCL 的通信基础库，提供通信域与通信资源管理能力，是 CANN 集合通信栈的底层基座。HCCL 通过 `dlsym` 动态加载 HCOMM 接口，两仓独立编译、独立版本演进。

本文档列举 HCOMM **正式对外发布**的头文件与库文件。判定依据为 `CMakeLists.txt` 中安装到 `${INSTALL_INCLUDE_DIR}` 的 `install(FILES ...)` 规则：

- `include/` 目录下的头文件为对外稳定头文件，安装到 `${INSTALL_INCLUDE_DIR}` 下的 `hccl/`、`hcomm/`、`hcomm/ccu/` 子目录；
- `pkg_inc/` 目录为 HCOMM↔HCCL、GE 等包间接口，安装到 `${INSTALL_PKG_INCLUDE_DIR}`，**不对外承诺稳定，本文档不列出**。

头文件按对外 API 分层组织，分层关系与架构约束以 [架构简介](../architecture/architecture-brief.md) 3.3 节为权威来源。

## 头文件

### 通信域管理（L2-comm，面向 AI 框架层）

| 头文件 | 安装路径 | 功能描述 |
|--------|---------|---------|
| `hccl_comm.h` | `include/hccl/` | HCCL 通信域初始化与销毁等 C 接口（弱符号），用于单算子模式下的框架适配 |

### 资源与拓扑（L2-res，面向算子开发者）

| 头文件 | 安装路径 | 功能描述 |
|--------|---------|---------|
| `hccl_res.h` | `include/hccl/` | HCCL 通道描述、内存句柄等资源结构与常量定义 |
| `hccl_rank_graph.h` | `include/hccl/` | 通信拓扑、Endpoint 属性与异构组网枚举定义，用于拓扑查询 |
| `hccl_sym_win.h` | `include/hccl/` | 对称内存窗口（Symmetric Window）访问接口 |
| `hccl_ccu_res.h` | `include/hccl/` | 查询通信域内 CCU 实例句柄的 C 接口 |
| `hccl_types.h` | `include/hccl/` | HCCL 返回码枚举与基础类型定义 |
| `hccl_launch.h` | `include/hccl/` | P2P 算子描述与 Launch 相关结构定义 |

### 基础原语（L3-prim，面向算子/通信库开发者）

| 头文件 | 安装路径 | 功能描述 |
|--------|---------|---------|
| `hcomm_primitives.h` | `include/hcomm/` | 通道/线程句柄、规约算子等 HCOMM 基础原语类型，提供数据搬运与同步原语 |

### 基础资源（L3-res，面向通信库开发者）

| 头文件 | 安装路径 | 功能描述 |
|--------|---------|---------|
| `hcomm_res.h` | `include/hcomm/` | Endpoint/Channel/内存注册等 HCOMM 资源管理 C 接口 |
| `hcomm_res_defs.h` | `include/hcomm/` | HCOMM ABI 版本、句柄与资源描述结构定义 |

### CCU 算子开发（面向 CCU 算子开发者）

CCU（Compute Communication Unit）算子开发头文件共 15 个，安装到 `include/hcomm/ccu/`，提供 C++ RAII 风格的资源对象封装与 C 接口。

| 头文件 | 安装路径 | 功能描述 |
|--------|---------|---------|
| `ccu_primitives.hpp` | `include/hcomm/ccu/` | CCU 原语聚合头，含类型别名与资源创建入口 |
| `ccu_launch.h` | `include/hcomm/ccu/` | CCU Kernel 注册与 Launch 的 C 接口（弱符号） |
| `ccu_res.h` | `include/hcomm/ccu/` | 查询内存 CCU 访问 token 的 C 接口（`HcommCcuGetMemToken`） |
| `ccu_types.h` | `include/hcomm/ccu/` | CCU 返回码、条件类型等基础类型定义 |
| `ccu_control_flow_macro.h` | `include/hcomm/ccu/` | CCU `while` 循环等控制流宏定义 |
| `ccu_address.hpp` | `include/hcomm/ccu/` | CCU 地址对象封装（`Address` 类） |
| `ccu_local_addr.hpp` | `include/hcomm/ccu/` | CCU 本端地址对象封装（`LocalAddr` 类） |
| `ccu_remote_addr.hpp` | `include/hcomm/ccu/` | CCU 远端地址对象封装（`RemoteAddr` 类） |
| `ccu_buffer.hpp` | `include/hcomm/ccu/` | CCU Buffer 资源对象封装（`CcuBuffer` 类） |
| `ccu_array.hpp` | `include/hcomm/ccu/` | CCU 资源连续容器 `Array` 模板，用于批量分配 |
| `ccu_event.hpp` | `include/hcomm/ccu/` | CCU Event 资源对象封装（`Event` 类） |
| `ccu_variable.hpp` | `include/hcomm/ccu/` | CCU Variable 资源对象封装（`Variable` 类） |
| `ccu_loop.hpp` | `include/hcomm/ccu/` | CCU 循环（Loop）结构对象封装 |
| `ccu_func.hpp` | `include/hcomm/ccu/` | 将 lambda 包装为 CCU `Func` 的工具模板 |
| `ccu_utils.hpp` | `include/hcomm/ccu/` | CCU 异常类与算子工具等内部辅助定义 |

## 库文件

| 库文件 | 类型 | 说明 |
|--------|------|------|
| `libhcomm.so` | 动态库 | HCOMM 通信基础库，被 HCCL 通过 `dlsym` 动态加载，亦可供通信库/算子开发者直接链接 |
| `cann-hcomm_<version>_linux-<arch>.run` | 安装包 | 一键安装包，包含 `libhcomm.so`、对外头文件与 `cann-hcomm-compat.tar.gz` 兼容升级子包 |

- `<version>`：HCOMM 版本号，由 `version.cmake` 的 `set_cann_package(hcomm VERSION ...)` 决定。
- `<arch>`：目标架构，`x86_64` 或 `aarch64`。
- HCOMM 当前**不提供静态库**对外产物。

## 安装后目录结构

通过 `cann-hcomm_<version>_linux-<arch>.run` 安装后，对外头文件与库文件落入 CANN 安装路径下 `<arch>-linux/` 子目录（`${INSTALL_PATH}` 默认为 `/usr/local/Ascend/ascend-toolkit/<version>`，`<arch>` 为 `x86_64` 或 `aarch64`）：

```text
${INSTALL_PATH}/<arch>-linux/
├── include/
│   ├── hccl/                   # 通信域管理与资源/拓扑头文件（7 个）
│   │   ├── hccl_comm.h
│   │   ├── hccl_res.h
│   │   ├── hccl_rank_graph.h
│   │   ├── hccl_sym_win.h
│   │   ├── hccl_ccu_res.h
│   │   ├── hccl_types.h
│   │   └── hccl_launch.h
│   └── hcomm/                  # 基础原语、基础资源与 CCU 头文件（18 个）
│       ├── hcomm_primitives.h
│       ├── hcomm_res.h
│       ├── hcomm_res_defs.h
│       └── ccu/                # CCU 算子开发头文件（15 个）
│           ├── ccu_primitives.hpp
│           ├── ccu_launch.h
│           └── ...
└── lib64/
    └── libhcomm.so             # HCOMM 通信基础库
```

> 默认构建（`BUILD_OPEN_PROJECT=ON`）下 `hcomm_primitives.h` 安装到 `include/hcomm/`；仅内部构建场景（`BUILD_OPEN_PROJECT=OFF`）会额外安装到 `include/` 根目录，对外以 `include/hcomm/hcomm_primitives.h` 为准。

## 版本与依赖

- **当前版本**：9.1.0（见 `version.cmake`）
- **构建依赖**：`runtime`、`metadef`、`bisheng-compiler`、`asc-devkit`（与当前主次版本号对齐）
- **运行依赖**：`runtime`、`metadef`（与当前主次版本号对齐）

源码编译、安装与上板测试流程详见 [构建指南](../build/build.md)。
