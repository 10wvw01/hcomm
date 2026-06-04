# Event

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

`ccu::Event`是CCU kernel内完成事件位（CKE）的C++包装类。

- **构造即分配**：默认构造函数自动调用`CcuEventAlloc`，申请1个CKE虚拟句柄。
- **析构不释放**：析构函数不释放硬件资源，资源在`HcommCcuKernelRegisterEnd`阶段统一回收。

Event用于标记异步操作（如数据搬运）的完成状态。数据搬运接口的末位参数`(event, mask)`由硬件在搬运完成时自动置位`event[mask]`，下游通过`EventWait(event, mask)`等待该位被置位。Event本身不持有`mask`字段，mask在每次`EventRecord`/`EventWait`调用时独立传入。

## 类声明

```cpp
namespace AscendC {
namespace ccu {
class Event final {
public:
    Event();                    // 构造即Alloc
    CcuEventHandle handle{0};  // 虚拟句柄
};
} // namespace ccu
} // namespace AscendC
```

## 构造函数说明

| 构造形式 | 底层C API | 说明 |
| --- | --- | --- |
| `Event e;` | `CcuEventAlloc` | 申请1个CKE虚拟句柄。只能在kernel注册阶段（`HcommCcuKernelRegister`执行的kernel函数体内）调用。 |

构造失败时抛出`AscendC::ccu::detail::CcuException`（继承自`std::exception`，包含`CcuResult`错误码）。

## 返回值

构造成功后，`e.handle`字段持有分配到的虚拟句柄（非0）。

## 约束说明

- 只能在kernel注册阶段构造Event。
- 析构不释放硬件资源，**不应**在kernel之外保存或比较`handle`值，翻译完成后句柄即失效。
- Event没有`mask`字段，mask在`EventRecord`/`EventWait`及数据搬运接口中以参数形式传入（C++默认值为`1`）。同一Event的不同bit（mask）相互独立，可承载多组配对。
- `CKE`资源有限，耗尽时构造抛出`CcuException(CCU_E_UNAVAIL)`。如需多个Event，可使用[`Array<Event>`](Array.md)批量申请。

## 调用示例

```cpp
using namespace AscendC::ccu;

CcuResult MyKernel(CcuKernelArg arg) {
    Event evt;    // 申请1个CKE

    // 配合数据搬运接口使用：硬件搬运完成时自动置位evt[0x1]
    LocalAddr src, dst;
    Variable len;
    LocalCopy(dst, src, len, evt);    // mask默认0x1
    EventWait(evt);                    // 等待bit0置位

    return CCU_SUCCESS;
}
```
