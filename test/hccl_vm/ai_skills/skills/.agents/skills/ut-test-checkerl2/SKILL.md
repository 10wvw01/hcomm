---
name: ut-test-checkerl2
description: 本 skill 为 CheckerL2 仓库生成 UT 用例和运行报告。
---

# UT 工作流：为 CheckerL2 生成单元测试

> **适用范围：** 本工作流仅适配 **CheckerL2** 仓库（路径：`/home/q30033976/Checker_0409/CheckerL2`）。

本 skill 负责为指定接口执行完整的单元测试工作流，包括：
1. 验证当前仓库为 CheckerL2
2. 根据 STC 文档生成单元测试代码
3. 临时修改 CMakeLists.txt 以仅编译目标测试组
4. 运行单元测试
5. 修复编译/运行期错误
6. 输出测试报告 markdown 文件

---

## 第零步：验证仓库

**必须先完成本步骤。**

**首先向用户提问获取代码仓路径：**

> 请提供 CheckerL2 代码仓的完整路径（例如：`/home/q30033976/Checker_0409/CheckerL2`）。

获取用户输入的路径后，检查当前工作目录是否为该路径：

```bash
pwd
```

**若当前目录与用户提供的路径一致：** 继续检查仓库是否为 CheckerL2（确认存在 `README.md` 且内容与 CheckerL2 项目相关）。确认后告知用户"已确认为 CheckerL2 仓库，继续执行工作流"，然后进入第一步。

**若当前目录不是用户提供的路径：** 告知用户：

> 当前目录不是 CheckerL2 仓库。请切换到具体的 CheckerL2 路径，例如：`cd <用户提供的路径>` 后再请求生成 UT。

在用户切换目录之前，不得执行后续步骤。

---

## 第一步：收集信息

**1.1 询问 STC 文档路径**

向用户提问：

> 请问您是否有已有的 STC 单元测试设计文档（csv / xlsx / md 格式均可）？
> 如有，请提供文件路径；如无，请告知被测试接口的名称和所在源码路径，我将协助您设计测试用例。

读取 STC 文档（若提供）。若文档格式为 csv，逐行解析每个测试用例的：
- 测试用例编号
- 测试用例标题（即测试函数名）
- 预置条件（需打桩的函数/类）
- 输入
- 操作步骤
- 预期结果

**1.2 确认被测试代码路径**

确认被测接口所在的源码文件路径（相对于仓库根目录，例如 `src/cmd/base/cmd_base.cpp`）。

---

## 第二步：确定单元测试放置路径

按照约定，新单元测试路径应放在 `test/` 下，与被测源码在 `src/` 下的相对路径对应。

例如：
- 被测代码：`src/cmd/base/cmd_base.cpp`
- 对应 UT 路径：`test/cmd/base/`

**注意：** 新 UT 代码放在 `test/` 目录下，与被测源码在 `src/` 下的路径对应。

---

## 第三步：编写单元测试

**3.1 参考已有 UT 代码**

在正式编写前，先阅读 `test/` 下相似路径的现有测试文件，了解：
- 文件头/include 惯用写法
- 测试套件（TEST_F / TEST）结构
- CMakeLists.txt 的写法（target_sources、target_link_libraries 等）

**3.2 生成测试文件**

按 STC 文档中每个测试用例生成对应的测试代码。命名规范：

```cpp
// 测试套件名：[接口名]Test 或与文件名对应
// 测试函数名：直接使用 STC 文档"测试用例标题"列的值
TEST_F(XxxTest, Ut_XxxFunc_When_Normal_Expect_ReturnSuccess)
{
    // 预置条件
    // 输入：构造参数
    // 执行：调用被测接口
    // 验证：EXPECT_EQ / ASSERT_* 等
}
```

**3.3 更新 CMakeLists.txt**

在 `test/` 目录下创建测试目录，并在 `test/CMakeLists.txt` 中添加对应的 add_subdirectory。

若 `test/CMakeLists.txt` 不存在，需创建：

```cmake
cmake_minimum_required(VERSION 3.14)
project(hcc_vm_test)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -pthread -D_GLIBCXX_USE_CXX11_ABI=0")

# 添加子目录
add_subdirectory(<测试模块名>)
```

---

## 第四步：临时注释其他测试组（加速编译）

**目的：** 只编译目标测试组，加速编译。

**⚠️ 重要：备份原文件**

在修改任何 CMakeLists.txt 之前，先备份原文件：

```bash
cp test/CMakeLists.txt /tmp/test_CMakeLists.txt.bak
```

> **注意**：如果工作流中途失败/中断，执行以下命令恢复：
> ```bash
> cp /tmp/test_CMakeLists.txt.bak test/CMakeLists.txt
> ```

**4.1 修改 `test/CMakeLists.txt`**

如有需要，临时注释掉不需要的测试组。

**4.2 修改 `test/CMakeLists.txt`**

确保只编译目标测试组。

---

## 第五步：运行单元测试

**5.1 检查环境变量**

运行前检查 Ascend CANN 环境：

```bash
source /usr/local/Ascend/cann/set_env.sh
```

如果该文件不存在，询问用户 Ascend 的安装路径。

**5.2 执行构建**

```bash
cd /home/q30033976/Checker_0409/CheckerL2
mkdir -p build
cd build
cmake .. && make -j<并发数> >> /tmp/ut_build_<timestamp>.log 2>&1
echo "Exit code: $?"
```

将所有输出重定向到 `/tmp/ut_build_<timestamp>.log`，方便排查。

**5.3 动态调整并发数**

根据系统内存动态调整编译并发数：

```bash
# 查看系统内存（单位：GB）
free -g
```

| 系统内存 | 建议并发数 |
|---------|-----------|
| ≥ 64GB | `-j16` 或 `-j24` |
| 32-64GB | `-j8` |
| < 32GB | `-j4` 或添加 swap |

---

## 第六步：排查并修复错误

**注意：只能修改 `test/` 下的文件，严禁修改被测源码！**

**6.0 判断编译错误来源**

运行以下命令快速定位错误来源：

```bash
grep -n "error:" /tmp/ut_build_*.log | head -20
```

根据报错文件路径前缀判断：

| 报错路径前缀 | 问题来源 | 处理方式 |
|-------------|---------|---------|
| `src/` | 被测源码本身问题 | **立即停止** |
| `test/` | 测试代码问题 | 进入 6.1 处理 |

**6.1 编译错误（Compile Error）**

常见原因及处理：
- 头文件找不到：在本测试组的 `CMakeLists.txt` 中添加 `target_include_directories`
- 链接错误（undefined reference）：在 `target_link_libraries` 中添加缺失的库
- 类型不匹配：修正测试代码中使用的参数类型

**6.2 运行时错误（Test Failure）**

- 断言失败：检查测试逻辑是否与 STC 文档预期结果一致
- 段错误：检查打桩函数/mock 对象的生命周期

**6.3 修复后重新运行**

每次修复后重新执行第五步，直到 exit code 为 0。

---

## 第七步：恢复 CMakeLists.txt

在所有测试通过后，**立即恢复**之前临时注释掉的内容：

```bash
cp /tmp/test_CMakeLists.txt.bak test/CMakeLists.txt
```

---

## 第八步：输出测试报告

在仓库根目录（或用户指定位置）生成一个 markdown 报告文件，命名建议：

```
ut_report_<接口名>_<日期>.md
```

报告内容模板：

```markdown
# 单元测试报告：<接口名>

**日期：** YYYY-MM-DD
**被测文件：** src/xxx/xxx.cpp
**STC 文档：** <路径或"用户提供内容">
**测试代码路径：** test/xxx/xxx/

---

## 测试执行结果

| 测试用例编号 | 测试用例标题 | 执行结果 | 备注 |
|---|---|---|---|
| XxxFunc_test_01 | Ut_XxxFunc_When_Normal_Expect_... | PASS / FAIL | （失败原因） |
| ... | ... | ... | ... |

---

## 总结

- 通过用例数：N / M
- 发现问题数：K
- 整体评价：...
```

---

## 注意事项汇总

1. **执行前必须通过第零步验证仓库为 CheckerL2**，否则不得继续
2. **只能修改 `test/` 下的文件**，严禁修改被测源码
3. 新建测试目录时需同步更新 `test/CMakeLists.txt`
4. 编译日志重定向到 `/tmp/` 下方便查阅
5. 临时注释的 CMakeLists.txt 改动在完成报告后必须恢复
6. **并发编译数根据系统内存动态调整**，避免 OOM
7. **第四步开始前必须备份 CMakeLists.txt**，防止中断后无法恢复