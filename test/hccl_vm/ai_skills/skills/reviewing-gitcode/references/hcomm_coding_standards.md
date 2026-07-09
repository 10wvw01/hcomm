# Hcomm 项目编码规范

本文档定义 Hcomm 项目的特定编码规范，基于华为 C++ 编码规范，并补充项目特定的要求。

## 概述

Hcomm 项目遵循华为 C++ 编码规范（见 `huawei_cpp_coding_standards.md`），同时补充以下项目特定的编码要求。

## 项目特定编码规范

### 结构体初始化（禁止未初始化结构体）

**规则**：所有结构体在使用前必须初始化，禁止使用未初始化的结构体。

**说明**：
- 未初始化的结构体成员可能包含随机值，导致未定义行为
- 必须在声明时或使用前显式初始化结构体
- 支持的初始化方式：
  - 使用 `{}` 进行值初始化（推荐）
  - 使用 `= {}` 进行零初始化
  - 使用构造函数初始化
  - 逐个成员初始化

**正确示例**：
```cpp
// 方式1：值初始化（推荐）
HcclCommInfo commInfo = {};

// 方式2：零初始化
HcclCommInfo commInfo{};
HcclCommInfo commInfo = {0};

// 方式3：构造函数初始化
HcclCommInfo commInfo(rank_id, device_id);

// 方式4：逐个成员初始化
HcclCommInfo commInfo;
commInfo.rankId = 0;
commInfo.deviceId = 0;
commInfo.commId = nullptr;
```

**错误示例**：
```cpp
// 错误：未初始化结构体
HcclCommInfo commInfo;
commInfo.rankId = 0;  // 其他成员未初始化，包含随机值

// 错误：局部结构体未初始化
void Function() {
    HcclCommInfo commInfo;  // 未初始化
    // 使用 commInfo 可能导致未定义行为
}
```

**例外情况**：
- 结构体作为类成员时，可以在类的构造函数初始化列表中初始化
- 如果结构体定义了默认构造函数且该构造函数初始化了所有成员，则可以使用默认构造

**检视要点**：
- 检查所有结构体声明，确保在使用前已初始化
- 检查函数参数中的结构体，确保调用方传递了已初始化的结构体
- 检查返回值中的结构体，确保返回前已初始化
- 检查结构体数组，确保每个元素都已初始化

**风险等级**：**高风险**（可能导致未定义行为、数据错误、崩溃）

## 导入顺序

**规则**：头文件包含必须按照以下顺序组织：

1. **C 标准库头文件**（如 `<stdio.h>`、`<stdlib.h>`、`<string.h>`）
2. **C++ 标准库头文件**（如 `<vector>`、`<string>`、`<map>`）
3. **第三方库头文件**（如 `glog`、`gtest`）
4. **项目内部头文件**（pkg_inc、include）
5. **模块内部头文件**（当前模块的头文件）

**示例**：
```cpp
// C 标准库
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// C++ 标准库
#include <vector>
#include <string>
#include <map>
#include <memory>

// 第三方库
#include <glog/logging.h>
#include <gtest/gtest.h>

// 项目内部
#include "hccl_comm.h"
#include "hccl_op.h"

// 模块内部
#include "my_module_internal.h"
```

**说明**：
- 每个类别之间用空行分隔
- 同一类别的头文件按字母顺序排列
- 对应的源文件（.cc）应首先包含对应的头文件（.h）

## 命名约定

### 类名
- 使用大驼峰命名法（PascalCase）
- 示例：`HcclComm`、`HcclOpBase`、`HcclResourceManager`

### 函数名
- 使用小写 + 下划线
- 示例：`hccl_all_reduce`、`hccl_broadcast`、`hccl_comm_create`

### 变量名
- 使用小写 + 下划线
- 示例：`rank_id`、`device_id`、`comm_handle`

### 常量
- 使用大写 + 下划线
- 示例：`MAX_RANK_NUM`、`HCCL_SUCCESS`、`HCCL_ERROR`

### 成员变量
- 使用小写 + 下划线，通常以 `m_` 或 `u_` 开头
- 示例：`m_rankId`、`m_deviceId`、`u_commHandle`

### 宏定义
- 使用全大写 + 下划线
- 示例：`HCCL_SUCCESS`、`HCCL_ERROR_LOG`、`HCCL_CHECK`

## 类型使用

### 标准类型
- 优先使用 C++ 标准类型（如 `int32_t`、`uint64_t`）
- 示例：
  ```cpp
  int32_t rank_id;
  uint64_t buffer_size;
  ```

### 字符串
- 使用 `std::string` 而非 `char*`
- 示例：
  ```cpp
  std::string device_name;
  ```

### 智能指针
- 使用智能指针（`std::shared_ptr`、`std::unique_ptr`）管理资源
- 示例：
  ```cpp
  std::shared_ptr<HcclComm> comm;
  std::unique_ptr<HcclOpBase> op;
  ```

### 标准容器
- 使用 `std::vector`、`std::map` 等标准容器
- 示例：
  ```cpp
  std::vector<int32_t> rank_list;
  std::map<int32_t, std::string> rank_info;
  ```

## 错误处理

### 错误码
- 使用错误码而非异常（遵循华为编码规范）
- 常见错误码：`HCCL_SUCCESS`、`HCCL_ERROR` 等
- 示例：
  ```cpp
  int32_t ret = hccl_comm_create(&comm);
  if (ret != HCCL_SUCCESS) {
      HCCL_ERROR_LOG("Failed to create comm: %d", ret);
      return ret;
  }
  ```

### 错误检查
- 函数返回值应检查错误状态
- 示例：
  ```cpp
  int32_t ret = function_call();
  if (ret != HCCL_SUCCESS) {
      return ret;
  }
  ```

### 错误日志
- 使用 `HCCL_ERROR_LOG` 或类似宏记录错误
- 示例：
  ```cpp
  HCCL_ERROR_LOG("Failed to initialize device: %d", device_id);
  ```

## 注释规范

### 注释风格
- 使用 Doxygen 风格的注释
- 示例：
  ```cpp
  /**
   * @brief 创建通信域
   * @param rank_id 通信域内的 rank ID
   * @param device_id 设备 ID
   * @param comm 输出参数，返回创建的通信域句柄
   * @return HCCL_SUCCESS 成功，其他值表示失败
   */
  int32_t hccl_comm_create(int32_t rank_id, int32_t device_id, HcclComm** comm);
  ```

### 注释要求
- 类和公共函数必须有注释说明
- 复杂逻辑需要行内注释
- 注释使用中文或英文，保持一致性

## 格式化

### 缩进
- 使用 4 空格缩进
- 禁止使用 tab

### 行长度
- 行长度限制为 120 字符

### 大括号
- 大括号另起一行（K&R 风格）
- 示例：
  ```cpp
  if (condition) {
      // code
  }
  ```

### 函数参数
- 函数参数过多时换行对齐
- 示例：
  ```cpp
  int32_t function_name(int32_t param1, int32_t param2,
                        int32_t param3, int32_t param4);
  ```

## 内存管理

### RAII 模式
- 使用 RAII 模式管理资源
- 示例：
  ```cpp
  class ResourceGuard {
  public:
      ResourceGuard(Resource* res) : resource_(res) {}
      ~ResourceGuard() { resource_release(resource_); }
  private:
      Resource* resource_;
  };
  ```

### 智能指针
- 避免手动 `new`/`delete`，优先使用智能指针
- 示例：
  ```cpp
  auto comm = std::make_unique<HcclComm>();
  ```

### 手动内存管理
- 需要手动管理内存时，确保成对出现 `new`/`delete` 或 `malloc`/`free`
- 示例：
  ```cpp
  void* buffer = malloc(size);
  if (buffer == nullptr) {
      return HCCL_ERROR;
  }
  // 使用 buffer
  free(buffer);
  ```

## 线程安全

### 共享资源
- 共享资源必须使用锁保护
- 示例：
  ```cpp
  std::mutex mutex_;
  std::lock_guard<std::mutex> lock(mutex_);
  ```

### 同步原语
- 使用 `std::mutex`、`std::lock_guard` 等同步原语

### 死锁预防
- 避免死锁，锁的获取顺序应一致

## 编码规范

### 遵循规范
- 遵循 [CANN 社区编码规范](https://gitcode.com/cann/community/tree/master/contributor/coding-standards)

### const 使用
- 使用 `const` 修饰不应修改的参数和成员变量
- 示例：
  ```cpp
  int32_t function_name(const std::string& param) const;
  ```

### enum 使用
- 优先使用 `enum class` 而非 `enum`
- 示例：
  ```cpp
  enum class CommType { RING, TREE, MESH };
  ```

### 全局变量
- 避免使用全局变量

## 项目结构

### 目录组织
```
src/
├── algorithm/          # 通信算法实现
│   ├── base/          # 算法基类
│   ├── impl/          # 具体算法实现
│   └── pub_inc/       # 算法模块头文件
├── framework/         # 通信框架
│   ├── communicator/   # 通信域管理
│   ├── hcom/          # hcomm 接口实现
│   └── op_base/       # 算子接口
├── platform/          # 通信平台
│   ├── comm_primitive/# 通信原语
│   ├── hccp/          # HCCP 协议栈
│   └── resource/      # 资源管理
└── legacy/            # 遗留代码

include/               # 对外头文件
pkg_inc/              # 包间接口头文件
test/
├── ut/               # 单元测试
└── st/               # 系统测试
```

## 测试指南

### 单元测试
- 使用 GoogleTest 框架
- 测试文件命名：`<module>_test.cpp`
- 测试用例命名：`<TestSuite>.<TestCase>`
- 使用 mockcpp 进行 mock

### 系统测试
- 测试真实通信场景
- 需要多机多卡环境
- 测试文件位于 `test/st/` 目录

## 重要提示

1. 修改代码前必须先运行相关测试确保通过
2. 新增功能必须添加对应的单元测试
3. 修改公共接口需要更新头文件和文档
4. 遵循现有的代码风格和模式
5. 提交前确保编译无警告

## 代码检视清单

### 结构体初始化
- [ ] 所有结构体在使用前已初始化
- [ ] 结构体声明使用值初始化或构造函数初始化
- [ ] 函数参数中的结构体已初始化
- [ ] 返回值中的结构体已初始化
- [ ] 结构体数组的每个元素都已初始化

### 导入顺序
- [ ] 头文件包含顺序正确
- [ ] 每个类别之间有空行分隔
- [ ] 同一类别的头文件按字母顺序排列

### 命名规范
- [ ] 类名使用大驼峰命名法
- [ ] 函数名使用小写 + 下划线
- [ ] 变量名使用小写 + 下划线
- [ ] 常量使用大写 + 下划线
- [ ] 成员变量以 `m_` 或 `u_` 开头
- [ ] 宏定义使用全大写 + 下划线

### 类型使用
- [ ] 使用 C++ 标准类型（int32_t、uint64_t）
- [ ] 使用 std::string 而非 char*
- [ ] 使用智能指针管理资源
- [ ] 使用标准容器（vector、map）

### 错误处理
- [ ] 使用错误码而非异常
- [ ] 函数返回值检查错误状态
- [ ] 使用 HCCL_ERROR_LOG 记录错误

### 注释规范
- [ ] 类和公共函数有注释说明
- [ ] 复杂逻辑有行内注释
- [ ] 注释使用 Doxygen 风格

### 格式化
- [ ] 使用 4 空格缩进
- [ ] 行长度 ≤ 120 字符
- [ ] 大括号使用 K&R 风格
- [ ] 函数参数过多时换行对齐

### 内存管理
- [ ] 使用 RAII 模式管理资源
- [ ] 优先使用智能指针
- [ ] 手动内存管理确保成对出现 new/delete 或 malloc/free

### 线程安全
- [ ] 共享资源使用锁保护
- [ ] 使用 std::mutex、std::lock_guard 等同步原语
- [ ] 锁的获取顺序一致，避免死锁

### 编码规范
- [ ] 使用 const 修饰不应修改的参数和成员变量
- [ ] 优先使用 enum class 而非 enum
- [ ] 避免使用全局变量

## 阻塞性问题

以下问题被视为阻塞性问题，必须在合入前修复：

：

1. **未初始化的结构体**：高风险，可能导致未定义行为
2. **内存泄漏**：高风险，可能导致资源耗尽
3. **空指针解引用**：高风险，可能导致崩溃
4. **线程安全问题**：高风险，可能导致数据竞争或死锁
5. **违反华为编码规范的核心原则**：
   - 使用禁止的构造（C风格转换、goto 等）
   - 命名规范严重违规
   - 内存管理不当（使用 raw new/delete）
   - 不符合现代 C++ 最佳实践
6. **缺少必要的错误处理**：中高风险，可能导致功能异常

## 参考文档

- 华为 C++ 编码规范：`huawei_cpp_coding_standards.md`
- CANN 社区编码规范：https://gitcode.com/cann/community/tree/master/contributor/coding-standards
- 项目代码示例：`src/` 目录下的现有代码
