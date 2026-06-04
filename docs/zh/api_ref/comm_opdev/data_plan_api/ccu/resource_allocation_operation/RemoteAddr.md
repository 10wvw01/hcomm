# RemoteAddr

## 产品支持情况

<!-- npu="950" id1 -->
- Ascend 950PR/Ascend 950DT：支持
<!-- end id1 -->
<!-- npu="A3" id2 -->
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：不支持
<!-- end id2 -->
<!-- npu="910b" id3 -->
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：不支持
<!-- end id3 -->

## 功能说明

`ccu::RemoteAddr`是CCU kernel内对端HBM地址的C++包装类，是"地址（`Address`）+ token（`Variable`）"的复合对象，结构与[LocalAddr](LocalAddr.md)镜像。

- **构造即分配**：默认构造函数自动调用`CcuRemoteAddrAlloc`，一次性申请1个GSA（用于`addr`）和1个XN（用于`token`）。
- **析构不释放**：析构函数不释放硬件资源，资源在`HcommCcuKernelRegisterEnd`阶段统一回收。

`RemoteAddr`专供跨rank读写（`Read`/`Write`/`ReadReduce`/`WriteReduce`）使用，承载**对端rank**目标内存的物理地址与安全token。`addr`和`token`必须来自对端rank，不可与本端的`LocalAddr`字段混用。

## 类声明

```cpp
namespace AscendC {
namespace ccu {
class RemoteAddr final {
public:
    RemoteAddr();                        // 构造即Alloc（同时申请GSA + XN）
    Address addr;                        // 对端HBM地址字段（GSA寄存器）
    Variable token;                      // 对端安全token字段（XN寄存器）
    CcuRemoteAddrHandle handle{0};      // 复合句柄
};
} // namespace ccu
} // namespace AscendC
```

## 构造函数说明

| 构造形式 | 底层C API | 说明 |
| --- | --- | --- |
| `RemoteAddr ra;` | `CcuRemoteAddrAlloc` | 一次性申请1个GSA和1个XN，回填`ra.handle`/`ra.addr.handle`/`ra.token.handle`三个句柄。 |

构造失败时抛出`AscendC::ccu::detail::CcuException`（继承自`std::exception`，包含`CcuResult`错误码）。

## 字段说明

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `addr` | `Address` | 对端HBM目标地址。须由对端rank的VA与token（对端`HcommCcuGetMemToken`结果）来填充。运算符语义见[Address](Address.md)。 |
| `token` | `Variable` | 对端安全token值。须与`addr`配对，来自对端rank，不可与本端token混用。运算符语义见[Variable](Variable.md)。 |

## 约束说明

> [!CAUTION]注意
> `token`属于安全信息，host/device日志均不允许打印，禁止以明文形式跨rank透传。`addr`和`token`字段必须是**对端rank**目标内存的值，与本端`LocalAddr`字段来源完全不同。

- 只能在kernel注册阶段构造RemoteAddr。
- 析构不释放硬件资源，**不应**在kernel之外保存或比较`handle`值，翻译完成后句柄即失效。
- **不可**对内嵌的`addr`/`token`字段再单独调用`Address()`/`Variable()`构造新对象——`RemoteAddr()`已一次性完成所有子字段的分配。
- `RemoteAddr`必须与`ChannelHandle`配合使用，通过已建链的channel进行跨rank RDMA操作，脱离channel直接使用行为未定义。

## 调用示例

```cpp
using namespace AscendC::ccu;

// 对端rank的地址与token须通过进程间通信（如消息传递框架）从对端获取，
// 再通过kernelArg或taskArgs+LoadArg传入kernel。

CcuResult MyKernel(CcuKernelArg arg) {
    auto* params = static_cast<MyKernelArg*>(arg);

    RemoteAddr remote;
    // 从注册阶段的kernelArg赋值（固化为立即数）
    remote.addr = params->remoteAddr;
    remote.token = params->remoteToken;

    // 配合跨rank Read/Write接口使用
    ChannelHandle ch = params->channelHandle;
    LocalAddr local;
    local.addr = params->localAddr;
    local.token = params->localToken;
    Variable len;
    Event evt;
    len = 1024;

    Read(ch, local, remote, len, evt);   // 从对端HBM读取到本端HBM
    EventWait(evt);

    return CCU_SUCCESS;
}
```
