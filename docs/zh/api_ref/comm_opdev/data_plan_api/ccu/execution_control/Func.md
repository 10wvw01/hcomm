# Func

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

`ccu::Func`与`ccu::CallFunc<Obj>`共同构成CCU kernel内的FuncBlock机制，用于在kernel内将一段重复使用的逻辑只生成一份指令，多处调用均通过`Call`指令跳转，节省SRAM。

- **`ccu::Func`**：封装一个lambda为可复用的FuncBlock定义。lambda形参为零个或多个`ccu::Variable`，返回`void`。
- **`ccu::CallFunc<Obj>(args...)`**：调用点接口。首次调用时合成FuncBlock段并追加一条`Call`指令；后续调用直接追加`Call`指令，复用已有的FuncBlock段。

## 类定义与模板函数

```cpp
namespace AscendC {
namespace ccu {

class Func {
public:
    // Lambda 必须返回 void，形参必须全部为 ccu::Variable
    template <typename Lambda>
    explicit Func(Lambda body);

    Func(const Func &) = delete;             // 不可复制
    Func &operator=(const Func &) = delete;  // 不可赋值
};

// Obj 必须为 global 或 static 存储的 ccu::Func 对象（C++ NTTP 要求）
// Args 中每个参数必须为 ccu::Variable
template <Func &Obj, typename... Args>
CcuResult CallFunc(Args... args);

} // namespace ccu
} // namespace AscendC
```

## Func构造参数说明

| 参数名 | 说明 |
| --- | --- |
| body | lambda表达式，形参为零个或多个`ccu::Variable`，返回`void`。形参个数在编译期由lambda签名自动推导。 |

## CallFunc参数说明

| 参数名 | 说明 |
| --- | --- |
| Obj | 模板非类型参数（NTTP），必须为`global`或`static`存储的`ccu::Func`对象的引用。 |
| args... | 实参列表，个数必须与`Obj`的lambda形参个数一致，每个参数类型必须为`ccu::Variable`。 |

## 返回值（CallFunc）

`CcuResult`：接口成功返回`CCU_SUCCESS`，其他值表示失败。

| 返回值 | 说明 |
| --- | --- |
| `CCU_SUCCESS` | 操作成功。 |
| `CCU_E_PARA` | 实参个数与`Obj.NumIn()`不一致（该校验在最前，直接返回）。 |

## 异常（CallFunc）

`CallFunc`在底层调用失败时会抛出`ccu::CcuException`（包含`CcuResult`错误码），常见情形：

| 情形 | 异常携带的错误码 |
| --- | --- |
| 在LoopBlock内调用`CallFunc`，或在`Func`的lambda body内嵌套调用`CallFunc`（仅允许在顶层调用） | `CCU_E_INTERNAL` |
| 底层FuncBlock合成失败 | 对应底层错误码 |

## 约束说明

- **`ccu::Func`对象必须为`global`或`static`存储**，不可为局部变量。`CallFunc<Obj>`以`Obj`的地址作为FuncBlock的唯一标识（Key），局部变量地址每次运行可能变化，导致Key错乱、FuncBlock被重复合成或错误复用。
- **`ccu::Func`不可复制**（拷贝构造和赋值运算符已`= delete`），每个Func对象有唯一身份。
- **`ccu::Func`lambda形参类型必须全部为`ccu::Variable`**，否则编译期报错。
- **`ccu::Func`lambda必须返回`void`**，否则编译期报错。
- `CallFunc<F>`**不可在LoopBlock内调用**，否则抛出`ccu::CcuException`（错误码`CCU_E_INTERNAL`）。
- `CallFunc<F>`**不可嵌套**：lambda内不可再调用其他`CallFunc`，否则抛出`ccu::CcuException`（错误码`CCU_E_INTERNAL`）。
- 首次`CallFunc`时合成FuncBlock，对同一`Obj`的后续`CallFunc`仅追加`Call`指令，复用已有FuncBlock。不同的`ccu::Func`对象即使lambda内容相同，也各自合成独立的FuncBlock。

## 调用示例

```cpp
using namespace AscendC::ccu;

// 声明为 static，满足 CallFunc NTTP 要求
static Func MyAdd([](Variable x) {
    Variable tmp;
    tmp = x + x;   // 对 x 翻倍
});

CcuResult MyKernel(CcuKernelArg arg) {
    Variable a, b;
    a = 2;
    b = 5;

    // 首次调用：合成 FuncBlock 段 + 追加 Call 指令
    CcuResult ret = CallFunc<MyAdd>(a);
    if (ret != CCU_SUCCESS) { return ret; }

    // 第二次调用：仅追加 Call 指令，复用已有 FuncBlock
    return CallFunc<MyAdd>(b);
}
```
