# UBG 公共方法放入 Channel 基类方案的问题分析

## 提议方案

将 `AicpuTsUrmaChannel` 和 `AicpuTsUbgChannel` 的公共方法提到 `Channel` 基类中，用虚函数实现，URMA 和 UBG 都直接继承 `Channel`，其他子类覆盖 `Channel` 基类。

```
Channel (基类，放入 URMA/UBG 公共方法)
  ├── AicpuTsUrmaChannel
  ├── AicpuTsUbgChannel
  ├── AicpuTsUboeChannel
  ├── AicpuTsRoceChannel
  ├── AicpuTsRoceChannelV2
  ├── AicpuTsHccsChannel
  ├── AicpuTsP2pChannel
  ├── AivUrmaChannel
  ├── AivUbMemChannel
  ├── AivHccsChannel
  ├── HostCpuUrmaChannel
  ├── HostCpuRoceChannel
  ├── CpuRoceChannel
  └── CcuUrmaChannel
```

---

## 问题 1: 头文件依赖污染（最严重）

`channel.h` 是所有 13 个 Channel 子类的公共头文件。如果要把 URMA/UBG 的公共方法放进去，必须引入 UB 专有头文件：

```cpp
// channel.h 需要新增的 include
#include "ub_mem_transport.h"     // UbMemTransport
#include "dev_ub_connection.h"   // DevUbConnection
#include "ub_local_notify.h"     // UbLocalNotify
#include "rma_connection.h"      // RdmaHandle
#include "socket.h"              // Socket
#include "socket_manager.h"      // SocketMgr
```

这意味着 `AicpuTsRoceChannel`、`AicpuTsHccsChannel`、`AicpuTsP2pChannel`、`AivUrmaChannel`、`CcuUrmaChannel` 等 **11 个不相关的子类**都会被迫引入这些 UB 头文件及其传递依赖，增加编译时间和耦合。

---

## 问题 2: 成员变量污染

URMA/UBG 公共逻辑依赖约 15 个 UB 专有成员变量：

```cpp
// 这些都得放到 Channel 里
std::unique_ptr<Hccl::UbMemTransport>           memTransport_;
Hccl::BaseMemTransport::Attribution             attr_;
Hccl::BaseMemTransport::CommonLocRes            commonRes_;
std::vector<std::unique_ptr<Hccl::DevUbConnection>>  connections_;
std::vector<std::unique_ptr<Hccl::UbLocalNotify>>    localNotifies_;
std::vector<std::unique_ptr<Hccl::LocalUbRmaBuffer>> localRmaBuffers_;
Hccl::Socket*                                   socket_;
RdmaHandle                                      rdmaHandle_;
// ... 还有 6-7 个
```

11 个不相关的子类会继承这些**完全用不到的成员**，每个对象多占几十字节，且语义上完全错误——比如 `AicpuTsRoceChannel` 里有个 `memTransport_` 成员但永远是 nullptr。

---

## 问题 3: 方法接口膨胀

`Channel` 当前接口干净清晰（控制面 8 个 + 数据面 6 个纯虚函数）。加入 UB 公共方法后会多出约 10 个：

```cpp
// 这些会进入 Channel
virtual HcclResult BuildConnection();
virtual HcclResult BuildSocket();
virtual HcclResult BuildNotify();
virtual HcclResult BuildBuffer();
virtual HcclResult BuildUbMemTransport();
virtual HcclResult BuildAttr();
virtual HcclResult ParseInputParam();
virtual HcclResult StartListen();
virtual HcclResult Makebufs();
virtual HcclResult PackOpData();
```

其他子类（RoCE/HCCS/P2P/AIV）不需要这些方法，但又必须面对它们的存在，违反接口隔离。

---

## 问题 4: 现有子类不需要覆盖这些方法

URMA/UBG 的公共方法（`BuildSocket`/`BuildUbMemTransport`/`BuildNotify` 等）对其他 11 个子类没有意义。现有子类的内部实现完全不同：

- `AicpuTsUboeChannel`：自管状态机，无 `UbMemTransport`
- `AicpuTsRoceChannel`：RoCE 传输，无 UB 连接
- `AicpuTsHccsChannel`：HCCS 传输
- `AicpuTsP2pChannel`：PCIe 传输
- `AivUrmaChannel`/`AivUbMemChannel`：AIV 侧传输
- `CcuUrmaChannel`：CCU 侧传输

它们不需要 `BuildSocket`/`BuildUbMemTransport`/`BuildNotify` 这些方法，覆盖了也是空实现或 NOT_SUPPORT。

---

## 建议方案：中间基类

```
Channel (保持不变，干净接口)
  └── AicpuTsUbChannelBase (新增，承载 URMA/UBG 公共代码)
        ├── AicpuTsUrmaChannel  (override BuildConnection → TP/CTP)
        └── AicpuTsUbgChannel   (override BuildConnection → UBG)
```

### 优势

| 维度 | 放入 Channel 基类 | 中间基类方案 |
|------|------------------|------------|
| Channel 接口 | 膨胀 10+ 方法，污染 13 个子类 | 不变，零影响 |
| 头文件依赖 | 11 个不相关子类被迫引入 UB 头文件 | UB 头文件只在中间基类 |
| 成员变量 | 11 个子类继承无用成员 | 只在中间基类 |
| 改动量 | 大（需改 Channel + 11 个子类） | 小（新增 1 个基类，搬代码） |
| 代码风格 | 违反现有扁平继承风格 | 与 `DevAicpuTsChannel` 模式一致 |

### 改动内容

- 新增 `AicpuTsUbChannelBase`（从 `AicpuTsUrmaChannel` 搬出 ~400 行公共代码）
- `AicpuTsUrmaChannel` 改为继承 `AicpuTsUbChannelBase`，仅保留 `BuildConnection`（TP/CTP）+ `GetChannelKind`
- `AicpuTsUbgChannel` 继承 `AicpuTsUbChannelBase`，仅实现 `BuildConnection`（UBG）+ `GetChannelKind`
- `Channel` 及其他 11 个子类**零改动**
