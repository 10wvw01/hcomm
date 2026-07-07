# 概述

HCOMM（Huawei Communication，华为通信基础库）是 HCCL 的通信基础库，提供通信域与通信资源管理能力，是 CANN 集合通信栈的底层基座。HCCL 通过 `dlsym` 动态加载 HCOMM 接口，两仓独立编译、独立版本演进。

本章节介绍 HCOMM 对外接口的头文件与库文件说明。

## 头文件和库文件说明

### 接口分类

HCOMM 对外接口按 API 分层组织，分层关系与架构约束以 [架构简介](../architecture/architecture-brief.md) 3.3 节为权威来源：

**表 1** 接口分类

| 接口类别 | 面向 | 描述 |
| --- | --- | --- |
| 通信域管理（L2-comm） | AI 框架层 | 通信域初始化与销毁接口。 |
| 资源与拓扑（L2-res） | 算子开发者 | 通道、内存、拓扑、Endpoint 等资源与拓扑查询接口。 |
| 基础原语（L3-prim） | 算子/通信库开发者 | 数据搬运与同步原语类型。 |
| 基础资源（L3-res） | 通信库开发者 | Endpoint/Channel/内存注册等资源管理接口。 |
| CCU 算子开发 | CCU 算子开发者 | CCU（Compute Communication Unit）资源对象封装与 Kernel Launch 接口。 |

### 调用接口依赖的头文件和库文件说明

安装固件、驱动及 CANN 软件包后，编译、运行应用程序时才能引用到 HCOMM 接口的头文件、库文件。

您需要根据实际使用的 HCOMM 接口来 include 依赖的文件，各头文件的用途如下表所示。

HCOMM 对外头文件在 `${INSTALL_DIR}/include/` 目录下的 `hccl/`、`hcomm/`、`hcomm/ccu/` 子目录中，库文件在 `${INSTALL_DIR}/lib64/` 目录下。`${INSTALL_DIR}` 请替换为 CANN 软件安装后文件存储路径下对应架构的子目录（`<arch>-linux/`，`<arch>` 为 `x86_64` 或 `aarch64`）。以 root 用户安装为例，默认存储路径为：`/usr/local/Ascend/ascend-toolkit/<version>/<arch>-linux/`。

> **须知：**
> `include/` 目录下的头文件为对外稳定头文件；`pkg_inc/` 目录为 HCOMM↔HCCL、GE 等包间接口，安装到单独的包间目录，不对外承诺稳定，请勿在对外业务中直接引用。编译接口程序时，请按照 include 的头文件依赖对应的库文件，如果引用多余的 so 文件，可能导致版本功能异常或后续版本升级时存在兼容性问题。

**表 2** 头文件列表

| 定义接口的头文件 | 用途 | 对应的库文件 |
| --- | --- | --- |
| hccl/hccl_comm.h | 用于定义通信域初始化与销毁等 C 接口（弱符号）。 | libhcomm.so |
| hccl/hccl_res.h | 用于定义 HCCL 通道描述、内存句柄等资源结构与常量。 | libhcomm.so |
| hccl/hccl_rank_graph.h | 用于定义通信拓扑、Endpoint 属性与异构组网枚举。 | libhcomm.so |
| hccl/hccl_sym_win.h | 用于定义对称内存窗口（Symmetric Window）访问接口。 | libhcomm.so |
| hccl/hccl_ccu_res.h | 用于定义查询通信域内 CCU 实例句柄的 C 接口。 | libhcomm.so |
| hccl/hccl_types.h | 用于定义 HCCL 返回码枚举与基础类型。 | libhcomm.so |
| hccl/hccl_launch.h | 用于定义 P2P 算子描述与 Launch 相关结构。 | libhcomm.so |
| hcomm/hcomm_primitives.h | 用于定义通道/线程句柄、规约算子等基础原语类型，提供数据搬运与同步原语。 | libhcomm.so |
| hcomm/hcomm_res.h | 用于定义 Endpoint/Channel/内存注册等资源管理 C 接口。 | libhcomm.so |
| hcomm/hcomm_res_defs.h | 用于定义 HCOMM ABI 版本、句柄与资源描述结构。 | libhcomm.so |
| hcomm/ccu/ccu_primitives.hpp | CCU 原语聚合头，含类型别名与资源创建入口。 | libhcomm.so |
| hcomm/ccu/ccu_launch.h | 用于定义 CCU Kernel 注册与 Launch 的 C 接口（弱符号）。 | libhcomm.so |
| hcomm/ccu/ccu_res.h | 用于定义查询内存 CCU 访问 token 的 C 接口（HcommCcuGetMemToken）。 | libhcomm.so |
| hcomm/ccu/ccu_types.h | 用于定义 CCU 返回码、条件类型等基础类型。 | libhcomm.so |
| hcomm/ccu/ccu_control_flow_macro.h | 用于定义 CCU while 循环等控制流宏。 | libhcomm.so |
| hcomm/ccu/ccu_address.hpp | CCU 地址对象封装（Address 类）。 | libhcomm.so |
| hcomm/ccu/ccu_local_addr.hpp | CCU 本端地址对象封装（LocalAddr 类）。 | libhcomm.so |
| hcomm/ccu/ccu_remote_addr.hpp | CCU 远端地址对象封装（RemoteAddr 类）。 | libhcomm.so |
| hcomm/ccu/ccu_buffer.hpp | CCU Buffer 资源对象封装（CcuBuffer 类）。 | libhcomm.so |
| hcomm/ccu/ccu_array.hpp | CCU 资源连续容器 Array 模板，用于批量分配。 | libhcomm.so |
| hcomm/ccu/ccu_event.hpp | CCU Event 资源对象封装（Event 类）。 | libhcomm.so |
| hcomm/ccu/ccu_variable.hpp | CCU Variable 资源对象封装（Variable 类）。 | libhcomm.so |
| hcomm/ccu/ccu_loop.hpp | CCU 循环（Loop）结构对象封装。 | libhcomm.so |
| hcomm/ccu/ccu_func.hpp | 将 lambda 包装为 CCU Func 的工具模板。 | libhcomm.so |
| hcomm/ccu/ccu_utils.hpp | CCU 异常类与算子工具等内部辅助定义。 | libhcomm.so |

HCOMM 以 `cann-hcomm_<version>_linux-<arch>.run` 安装包形式发布，包含 `libhcomm.so`、对外头文件与 `cann-hcomm-compat.tar.gz` 兼容升级子包。HCOMM 当前不提供静态库对外产物。

## 版本与依赖

- **当前版本**：9.1.0（见 `version.cmake`）
- **构建依赖**：`runtime`、`metadef`、`bisheng-compiler`、`asc-devkit`（与当前主次版本号对齐）
- **运行依赖**：`runtime`、`metadef`（与当前主次版本号对齐）

源码编译与安装流程详见 [构建指南](../build/build.md)；通信域管理与算子开发接口的函数原型、参数与约束详见 [通信域创建与管理接口（C 语言）](./comm_mgr_c/README.md)、[通信算子开发接口](./comm_opdev/README.md)。
