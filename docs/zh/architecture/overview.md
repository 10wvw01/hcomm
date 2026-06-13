# 系统概述

## 架构分层图

![](diagrams/arch.excalidraw.svg)

## 核心模块

| 模块 | 路径 | 职责 |
|------|------|------|
| base_comm（基础通信层） | src/base_comm/ | 封装底层硬件与协议，提供本地操作、通信原语、通信资源管理 |
| coll_communicator_mgr（集合通信域管理） | src/coll_communicator_mgr/ | 通信域创建/销毁、拓扑管理、资源分配、维测与故障恢复 |
| legacy（历史版本兼容） | src/legacy/ | A2/A3(ascend910)和A5旧流程(ascend950)兼容代码 |

## 数据流

控制面：拓扑信息查询 → 通信资源（endpoint/channel/thread）创建与分配 → 通信域初始化

数据面：通信原语调用 → 通信引擎资源调度 → DMA数据搬运（本地Copy/远端Read/Write）

## 模块依赖关系

base_comm ← coll_communicator_mgr（集合通信域依赖基础通信层的资源和原语）

coll_communicator_mgr ← legacy（旧流程通过集合通信域接口适配新架构）

