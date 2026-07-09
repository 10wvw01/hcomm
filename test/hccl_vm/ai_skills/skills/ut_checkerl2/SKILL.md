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
6. 输出测试报告 markdown 文件（含覆盖率分析）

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
add_subdirectory(< 测试模块名 >)
```

---

## 第四步：临时注释其他测试组（加速编译）

**目的：** 只编译目标测试组，加速编译。

**⚠️ 重要：备份原文件**

在修改任何 CMakeLists.txt 之前，先备份原文件：

```bash
cp test/CMakeLists.txt /tmp/test_CMakeLists.txt.bak
cp test/CMakeLists.txt /tmp/test_CMakeLists.txt.bak
```

> **注意**：如果工作流中途失败/中断，执行以下命令恢复：
> ```bash
> cp /tmp/test_CMakeLists.txt.bak test/CMakeLists.txt
> cp /tmp/test_CMakeLists.txt.bak test/CMakeLists.txt
> ```

**4.1 修改 `test/CMakeLists.txt`**

如有需要，临时注释掉不需要的测试组。

**4.2 修改 `test/CMakeLists.txt`**

确保只编译目标测试组。

---

## 第五步：运行单元测试

**5.1 配置 Ascend CANN 环境**

向用户提问获取 Ascend CANN 环境配置：

> 请提供 Ascend CANN 环境配置信息：
> 1. ASCEND_TOOLKIT_HOME 环境变量路径（一般为 `/home/q30033976/checker/Ascend/cann-9.0.0`）
> 2. HCOMM_CODE_HOME 环境变量路径（一般为 `/home/q30033976/checker/hcomm`）

读取用户输入后，按以下方式配置：

```bash
ASCEND_TOOLKIT_HOME=<用户提供的路径1>
HCOMM_CODE_HOME=<用户提供的路径2>
```

**5.2 执行构建**

```bash
cd <CheckerL2路径>
mkdir -p build
cd build
ASCEND_TOOLKIT_HOME=<路径1> HCOMM_CODE_HOME=<路径2> cmake .. && make -j<并发数> >> /tmp/ut_build_<timestamp>.log 2>&1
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
- GCC 13 与 nlohmann_json 的 ABI 兼容性问题：使用 C++14 标准或添加 `-fpermissive` 编译选项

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
cp /tmp/test_CMakeLists.txt.bak test/CMakeLists.txt
```

---

## 第八步：生成覆盖率报告

**8.1 收集已测试的源文件及代码行数**

> **⚠️ 重要说明：** 必须只统计**实际成功编译的测试**所链接的源文件，而不是所有 CMakeLists.txt 中引用的文件。否则会出现"测试用例增加但覆盖率不变"的问题。

> **⚠️ 关键点：** 需要正确处理以下三种链接方式：
> 1. 直接链接的源文件（.o 文件在 link.txt 中）
> 2. OBJECT 库链接（如 cmd 库，.o 文件路径格式为 `../../../src/cmd/CMakeFiles/cmd.dir/xxx.cpp.o`）
> 3. 动态库链接（如 librunnerdb.so，.o 文件不在 link.txt 中，需要从库的 CMakeLists.txt 提取）

运行以下 Python 脚本收集覆盖率数据（推荐）：

```python
import os
import re
from pathlib import Path
from collections import defaultdict

tested_files = set()

# 定义动态库包含的源文件（需要根据实际情况更新）
dynamic_lib_sources = {
    'librunnerdb.so': [
        'src/runnerdb/sim_runner_db.cc',
        'src/runnerdb/sim_runner_common.cc',
        'src/runnerdb/sim_sqlite_db.cc',
        'src/runnerdb/sim_runner_ops.cc'
    ],
    'libstore.so': [
        'src/store/sim_shm_memory_common.cc'
    ],
    'libipc.so': [
        'src/ipc/hccl_ipc.cc',
        'src/ipc/hccl_dependency.cc'
    ]
}

# 遍历所有测试可执行文件
for test_exe in sorted(Path('build/output/bin').glob('test_*')):
    test_name = test_exe.name
    link_files = list(Path('build').glob(f'**/CMakeFiles/{test_name}.dir/link.txt'))
    
    for link_file in link_files:
        content = link_file.read_text()
        
        # 1. 提取所有 .o 文件
        for match in re.finditer(r'[\w./_-]+\.o', content):
            obj_path = match.group()
            
            # 格式1: ../../../src/cmd/CMakeFiles/cmd.dir/subcmds/log_subcmd.cpp.o (OBJECT 库)
            match2 = re.search(r'((?:\.\./)+)?src/([^/]+)/CMakeFiles/[^/]+\.dir/(.+)\.o', obj_path)
            if match2:
                lib_name = match2.group(2)
                src_file = match2.group(3)
                src_path = f'src/{lib_name}/{src_file}'
                tested_files.add(src_path)
                continue
            
            # 格式2: CMakeFiles/test_xxx.dir/__/__/src/xxx/file.cc.o (直接链接)
            match3 = re.search(r'CMakeFiles/[^/]+\.dir/(__/__/)+src/(.+)\.o', obj_path)
            if match3:
                src_path = 'src/' + match3.group(2)
                tested_files.add(src_path)
                continue
            
            # 格式3: ../../../src/CMakeFiles/hccl-vm.dir/plugin/hccl_plugin.cc.o (插件源文件)
            match4 = re.search(r'((?:\.\./)+)?src/CMakeFiles/[^/]+\.dir/(.+)\.o', obj_path)
            if match4:
                src_file = match4.group(2)
                src_path = f'src/{src_file}'
                tested_files.add(src_path)
        
        # 2. 检查动态库链接
        for lib_name, lib_sources in dynamic_lib_sources.items():
            if lib_name in content:
                for src in lib_sources:
                    tested_files.add(src)

# 排除测试文件本身和 main.cc
final_files = set()
for f in tested_files:
    if not f.endswith('_test.cc') and not f.endswith('_test.cpp') and not f.endswith('main.cc'):
        if Path(f).exists():
            final_files.add(f)

print(f"实际被测试覆盖的源文件数: {len(final_files)}")
for f in sorted(final_files):
    print(f)
```

或使用以下 Shell 脚本（简化版）：

```bash
cd <CheckerL2路径>

# 创建临时目录用于存储覆盖率数据
mkdir -p /tmp/coverage_report

# 使用 Python 脚本收集覆盖率数据
python3 << 'SCRIPT'
import os
import re
from pathlib import Path

tested_files = set()

# 定义动态库包含的源文件
dynamic_lib_sources = {
    'librunnerdb.so': [
        'src/runnerdb/sim_runner_db.cc',
        'src/runnerdb/sim_runner_common.cc',
        'src/runnerdb/sim_sqlite_db.cc',
        'src/runnerdb/sim_runner_ops.cc'
    ],
    'libstore.so': ['src/store/sim_shm_memory_common.cc'],
    'libipc.so': ['src/ipc/hccl_ipc.cc', 'src/ipc/hccl_dependency.cc']
}

for test_exe in sorted(Path('build/output/bin').glob('test_*')):
    test_name = test_exe.name
    link_files = list(Path('build').glob(f'**/CMakeFiles/{test_name}.dir/link.txt'))
    
    for link_file in link_files:
        content = link_file.read_text()
        
        for match in re.finditer(r'[\w./_-]+\.o', content):
            obj_path = match.group()
            match2 = re.search(r'((?:\.\./)+)?src/([^/]+)/CMakeFiles/[^/]+\.dir/(.+)\.o', obj_path)
            if match2:
                src_path = f'src/{match2.group(2)}/{match2.group(3)}'
                tested_files.add(src_path)
                continue
            match3 = re.search(r'CMakeFiles/[^/]+\.dir/(__/__/)+src/(.+)\.o', obj_path)
            if match3:
                tested_files.add('src/' + match3.group(2))
                continue
            match4 = re.search(r'((?:\.\./)+)?src/CMakeFiles/[^/]+\.dir/(.+)\.o', obj_path)
            if match4:
                tested_files.add(f'src/{match4.group(2)}')
        
        for lib_name, lib_sources in dynamic_lib_sources.items():
            if lib_name in content:
                for src in lib_sources:
                    tested_files.add(src)

final_files = {f for f in tested_files if not f.endswith('_test.cc') and not f.endswith('_test.cpp') and not f.endswith('main.cc') and Path(f).exists()}

with open('/tmp/coverage_report/tested_files.txt', 'w') as f:
    for file in sorted(final_files):
        f.write(file + '\n')

print(f"实际被测试覆盖的源文件数: {len(final_files)}")
SCRIPT

# 查看结果
cat /tmp/coverage_report/tested_files.txt
```

**统计方法说明：**

| 链接方式 | 说明 | 提取方法 |
|---------|------|---------|
| 直接链接 | .o 文件在 link.txt 中 | 正则匹配 `src/xxx/file.cc.o` |
| OBJECT 库链接 | 如 cmd 库 | 匹配 `src/lib/CMakeFiles/lib.dir/file.cc.o` |
| 动态库链接 | 如 librunnerdb.so | 检查 link.txt 是否包含库名，从库定义提取源文件 |

**注意事项：**
1. 必须在编译成功后（第五步完成后）执行此统计
2. 只统计实际能运行的测试所覆盖的源文件
3. 动态库的源文件列表需要手动维护（从库的 CMakeLists.txt 提取）
4. 如果新增测试链接的源文件已在列表中，覆盖率不会变化

**8.2 统计代码行数**

```bash
cd <CheckerL2路径>

# 读取已测试的源文件列表
TESTED_FILES=$(cat /tmp/coverage_report/tested_files.txt)

# 统计本次测试覆盖的文件的代码行数
echo "=== 统计本次测试覆盖的代码行数 ==="
COVERED_LINES=0
> /tmp/coverage_report/covered_files_detail.txt

while IFS= read -r file; do
    if [ -f "$file" ]; then
        # 统计非空行、非注释行的代码行数
        lines=$(grep -v '^\s*$' "$file" | grep -v '^\s*//' | grep -v '^\s*/\*' | wc -l)
        COVERED_LINES=$((COVERED_LINES + lines))
        echo "$file: $lines 行" >> /tmp/coverage_report/covered_files_detail.txt
    fi
done < /tmp/coverage_report/tested_files.txt

echo "本次测试覆盖的总代码行数: $COVERED_LINES"

# 统计 src 目录下所有源文件的代码行数
echo "=== 统计 src 目录下所有源文件的代码行数 ==="
TOTAL_LINES=0
TOTAL_FILE_COUNT=0
> /tmp/coverage_report/all_files_detail.txt

for file in $(find src -name "*.cc" -o -name "*.cpp" 2>/dev/null | sort); do
    lines=$(grep -v '^\s*$' "$file" | grep -v '^\s*//' | grep -v '^\s*/\*' | wc -l)
    TOTAL_LINES=$((TOTAL_LINES + lines))
    TOTAL_FILE_COUNT=$((TOTAL_FILE_COUNT + 1))
    echo "$file: $lines 行" >> /tmp/coverage_report/all_files_detail.txt
done

echo "src 目录总源文件数: $TOTAL_FILE_COUNT"
echo "src 目录总代码行数: $TOTAL_LINES"

# 统计未覆盖文件的代码行数
echo "=== 统计未覆盖文件的代码行数 ==="
UNTESTED_LINES=0
> /tmp/coverage_report/uncovered_files.txt

for file in $(find src -name "*.cc" -o -name "*.cpp" 2>/dev/null | sort); do
    if ! grep -qx "$file" /tmp/coverage_report/tested_files.txt 2>/dev/null; then
        lines=$(grep -v '^\s*$' "$file" | grep -v '^\s*//' | grep -v '^\s*/\*' | wc -l)
        UNTESTED_LINES=$((UNTESTED_LINES + lines))
        echo "$file: $lines 行" >> /tmp/coverage_report/uncovered_files.txt
    fi
done

echo "未覆盖文件数: $((TOTAL_FILE_COUNT - TESTED_FILE_COUNT))"
echo "未覆盖代码行数: $UNTESTED_LINES"

# 保存覆盖率统计变量
echo "TESTED_FILE_COUNT=$TESTED_FILE_COUNT" >> /tmp/coverage_report/coverage_stats.txt
echo "TOTAL_FILE_COUNT=$TOTAL_FILE_COUNT" >> /tmp/coverage_report/coverage_stats.txt
echo "COVERED_LINES=$COVERED_LINES" >> /tmp/coverage_report/coverage_stats.txt
echo "TOTAL_LINES=$TOTAL_LINES" >> /tmp/coverage_report/coverage_stats.txt
echo "UNTESTED_LINES=$UNTESTED_LINES" >> /tmp/coverage_report/coverage_stats.txt
```

**8.3 运行测试并收集执行结果**

```bash
cd <CheckerL2路径>/build

# 运行所有测试并收集详细结果
echo "=== 运行单元测试 ==="
ctest --output-on-failure -j<并发数> > /tmp/coverage_report/ctest_output.log 2>&1
CTEST_EXIT_CODE=$?

# 解析测试结果
echo "=== 解析测试执行结果 ==="
TOTAL_TESTS=$(ctest -N | tail -1 | awk '{print $4}')
PASSED_TESTS=$(grep -o "^[0-9]* tests passed" /tmp/coverage_report/ctest_output.log | awk '{print $1}' || echo "0")
FAILED_TESTS=$(grep -o "[0-9]* tests failed" /tmp/coverage_report/ctest_output.log | awk '{print $1}' || echo "0")

# 如果没有从日志中解析到，则从ctest输出中重新统计
if [ -z "$PASSED_TESTS" ] || [ "$PASSED_TESTS" = "0" ]; then
    PASSED_TESTS=$(grep -c "Passed" /tmp/coverage_report/ctest_output.log 2>/dev/null || echo "0")
fi

if [ -z "$FAILED_TESTS" ] || [ "$FAILED_TESTS" = "0" ]; then
    FAILED_TESTS=$(grep -c "Failed" /tmp/coverage_report/ctest_output.log 2>/dev/null || echo "0")
fi

# 计算总数（如果TOTAL_TESTS为空）
if [ -z "$TOTAL_TESTS" ] || [ "$TOTAL_TESTS" = "0" ]; then
    TOTAL_TESTS=$((PASSED_TESTS + FAILED_TESTS))
fi

echo "测试总数: $TOTAL_TESTS"
echo "通过数: $PASSED_TESTS"
echo "失败数: $FAILED_TESTS"

# 收集失败测试的详细信息
echo "=== 收集失败测试详情 ==="
if [ "$FAILED_TESTS" -gt 0 ]; then
    # 获取失败测试列表
    ctest --output-on-failure 2>&1 | grep -A 50 "The following tests FAILED:" > /tmp/coverage_report/failed_tests_list.txt
    
    # 对每个失败的测试，获取详细错误信息
    for test_name in $(grep "^\s*[0-9]*:" /tmp/coverage_report/failed_tests_list.txt | awk -F: '{print $2}' | sed 's/ //g'); do
        if [ -n "$test_name" ]; then
            echo "=== 失败测试: $test_name ===" >> /tmp/coverage_report/failed_tests_detail.txt
            # 运行单个测试获取详细错误
            ctest -R "$test_name" --output-on-failure 2>&1 >> /tmp/coverage_report/failed_tests_detail.txt
            echo "" >> /tmp/coverage_report/failed_tests_detail.txt
        fi
    done
fi

# 保存测试统计结果
echo "TOTAL_TESTS=$TOTAL_TESTS" > /tmp/coverage_report/test_stats.txt
echo "PASSED_TESTS=$PASSED_TESTS" >> /tmp/coverage_report/test_stats.txt
echo "FAILED_TESTS=$FAILED_TESTS" >> /tmp/coverage_report/test_stats.txt
```

**8.4 计算覆盖率**

```bash
cd <CheckerL2路径>

# 从统计文件中读取变量（如果尚未设置）
if [ -z "$TESTED_FILE_COUNT" ]; then
    source /tmp/coverage_report/coverage_stats.txt 2>/dev/null || true
fi

# 计算行数覆盖率
if [ "$TOTAL_LINES" -gt 0 ]; then
    LINE_COVERAGE=$(awk "BEGIN {printf \"%.2f\", ($COVERED_LINES/$TOTAL_LINES)*100}")
else
    LINE_COVERAGE="0.00"
fi

# 计算文件覆盖率
if [ "$TOTAL_FILE_COUNT" -gt 0 ]; then
    FILE_COVERAGE=$(awk "BEGIN {printf \"%.2f\", ($TESTED_FILE_COUNT/$TOTAL_FILE_COUNT)*100}")
else
    FILE_COVERAGE="0.00"
fi

echo ""
echo "=========================================="
echo "=== 覆盖率统计结果 ==="
echo "=========================================="
echo ""
echo "【文件覆盖率】"
echo "  已测试源文件数: $TESTED_FILE_COUNT"
echo "  源文件总数: $TOTAL_FILE_COUNT"
echo "  文件覆盖率: $FILE_COVERAGE%"
echo ""
echo "【行数覆盖率】"
echo "  已覆盖代码行数: $COVERED_LINES"
echo "  代码总行数: $TOTAL_LINES"
echo "  行数覆盖率: $LINE_COVERAGE%"
echo ""
echo "【未覆盖统计】"
echo "  未覆盖源文件数: $((TOTAL_FILE_COUNT - TESTED_FILE_COUNT))"
echo "  未覆盖代码行数: $UNTESTED_LINES"
echo ""

# 保存最终覆盖率结果
echo "FILE_COVERAGE=$FILE_COVERAGE" >> /tmp/coverage_report/coverage_stats.txt
echo "LINE_COVERAGE=$LINE_COVERAGE" >> /tmp/coverage_report/coverage_stats.txt

# 输出覆盖率变化提示
echo "=========================================="
echo "【覆盖率计算说明】"
echo "  统计方法：仅统计实际成功编译的测试所链接的源文件"
echo "  注意：如果新增测试链接的源文件已在列表中，覆盖率不会变化"
echo "  要提升覆盖率，需要："
echo "    1. 为未覆盖的源文件添加新测试"
echo "    2. 确保新测试能成功编译并运行"
echo "=========================================="
```

**8.5 生成测试报告**

根据收集的覆盖率数据和测试执行结果，生成完整的 Markdown 测试报告。

```bash
cd <CheckerL2路径>

# 定义报告文件名
REPORT_DATE=$(date +%Y%m%d)
REPORT_FILE="ut_report_comprehensive_${REPORT_DATE}.md"

# 读取统计数据
source /tmp/coverage_report/coverage_stats.txt 2>/dev/null || true
source /tmp/coverage_report/test_stats.txt 2>/dev/null || true

# 计算通过率
if [ "$TOTAL_TESTS" -gt 0 ]; then
    PASS_RATE=$(awk "BEGIN {printf \"%.2f\", ($PASSED_TESTS/$TOTAL_TESTS)*100}")
else
    PASS_RATE="0.00"
fi

# 生成报告头部
cat > "$REPORT_FILE" << EOF
# 单元测试报告：CheckerL2

**日期：** $(date +%Y-%m-%d)  
**代码仓库：** $(pwd)  
**测试生成方式：** 自动生成 + 人工优化  
**报告类型：** 测试覆盖率统计报告

---

## 一、执行概要

### 1.1 测试执行统计

| 指标 | 数值 |
|------|------|
| 测试用例总数 | ${TOTAL_TESTS:-0} |
| 通过用例数 | ${PASSED_TESTS:-0} |
| 失败用例数 | ${FAILED_TESTS:-0} |
| **通过率** | **${PASS_RATE}%** |

### 1.2 覆盖率统计

| 项目 | 数值 |
|------|------|
| 源文件总数 | ${TOTAL_FILE_COUNT:-0}个 |
| 本次测试覆盖的源文件数 | ${TESTED_FILE_COUNT:-0}个 |
| **文件覆盖率** | **${FILE_COVERAGE:-0.00}%** |
| 源代码总行数 | ${TOTAL_LINES:-0}行 |
| **被覆盖源码行数** | ${COVERED_LINES:-0}行 |
| **行数覆盖率** | **${LINE_COVERAGE:-0.00}%** |

EOF

echo "测试报告已生成: $REPORT_FILE"
```

**报告生成要点：**

1. **自动收集数据**：从 ctest 输出和覆盖率统计中自动提取数据
2. **表格格式**：使用 Markdown 表格清晰展示各项指标
3. **失败用例分析**：详细记录每个失败用例的原因和所属测试套件
4. **覆盖率明细**：列出已覆盖和未覆盖的源文件清单
5. **模块分类**：按模块归纳已覆盖和未覆盖情况

---

## 第九步：输出测试报告

在仓库根目录（或用户指定位置）生成一个 markdown 报告文件，命名建议：

```
ut_report_<接口名>_<日期>.md
```

报告内容模板（**优化合并版**）：

```markdown
# 单元测试报告：<项目名/模块名>

**日期：** YYYY-MM-DD  
**代码仓库：** <仓库路径>  
**测试生成方式：** 自动生成 + 人工优化  
**报告类型：** 测试覆盖率统计报告

---

## 一、执行概要

### 1.1 测试执行统计

| 指标 | 数值 |
|------|------|
| 测试用例总数 | N |
| 通过用例数 | P |
| 失败用例数 | F |
| **通过率** | **P/N × 100%** |

### 1.2 覆盖率统计

| 项目 | 数值 |
|------|------|
| 源文件总数 | M个 |
| 测试文件总数 | T个 |
| **文件覆盖率** | **XX.XX%**（已覆盖数 / 总数） |
| 源代码总行数 | L行 |
| **被覆盖源码行数** | C行 |
| **行数覆盖率** | **XX.XX%** |
| 测试代码总行数 | TL行 |

### 1.3 测试用例执行详情

| 序号 | 测试名称 | 测试用例数 | 通过数 | 失败数 | 状态 |
|------|----------|-----------|--------|--------|------|
| 1 | test_xxx_module | 19 | 19 | 0 | ✅ PASS |
| 2 | test_yyy_module | 17 | 16 | 1 | ⚠️ 1 FAILED |
| ... | ... | ... | ... | ... | ... |

### 1.4 失败用例分析

> 以下仅列出失败用例，若无失败用例则本节标注"无"。

| 序号 | 失败用例名称 | 失败原因 | 所属测试套件 |
|------|------------|---------|------------|
| 1 | XxxTest.InvalidCase | 断言失败：EXPECT_EQ 返回值不匹配 | test_xxx_module |
| 2 | YyyTest.NullPtrCase | 段错误（SIGSEGV）：空指针解引用 | test_yyy_module |
| ... | ... | ... | ... |

**失败原因分类统计：**

| 失败类型 | 数量 | 说明 |
|---------|------|------|
| 断言失败（EXPECT/ASSERT） | N | 测试断言条件未满足 |
| 段错误（SIGSEGV） | N | 空指针解引用或非法内存访问 |
| 超时（Timeout） | N | 测试执行超过设定时间 |
| 异常未捕获（Uncaught Exception） | N | 被测代码抛出未预期的异常 |
| 其他 | N | 其他运行时错误 |

---

## 二、覆盖率统计说明

### 2.1 统计方法

本次统计采用正确的覆盖率计算方法：

**行数覆盖率** = （被测试覆盖的源码行数 / 源码总行数）× 100%

**统计方式**：
1. 从所有成功编译的测试可执行文件对应的 link.txt 中提取被测试的源文件
2. 统计这些源文件的代码行数（去除空行和注释）
3. 除以源码总行数

### 2.2 覆盖率提升情况（可选）

| 指标 | 之前报告 | 当前报告 | 提升 |
|------|---------|---------|------|
| 测试文件数 | N个 | M个 | +XX% |
| 测试代码行数 | L行 | TL行 | +XX% |
| 文件覆盖率 | XX% | YY% | +Z% |
| 行数覆盖率 | XX% | YY% | +Z% |

---

## 三、已覆盖模块详情

### 3.1 <模块名1>（部分覆盖/大部分覆盖）

**已覆盖文件：**
- 文件1路径
- 文件2路径

**测试文件数：** N个

**测试内容：**
- 功能点1：描述
- 功能点2：描述

### 3.2 <模块名2>（部分覆盖）

**已覆盖文件数：** N个

**测试文件数：** M个

**测试内容：**
- 功能点描述

### 3.3 其他模块汇总

| 模块 | 测试文件数 | 覆盖情况 |
|------|----------|---------|
| module_a | N个 | 已覆盖/部分覆盖 |
| module_b | M个 | 已覆盖 |
| ... | ... | ... |

---

## 四、未覆盖模块分析

### 4.1 主要未覆盖文件

**<模块名>模块（N个文件未覆盖）：**
- 文件路径及原因说明

### 4.2 未覆盖原因分析

1. **CMakeLists.txt配置问题**：部分测试文件存在，但未正确链接源文件
2. **main函数文件**：通常不需要测试
3. **桩函数文件**：部分桩函数过于简单，测试价值较低
4. **复杂依赖**：部分文件依赖外部环境（如 Ascend CANN）

### 4.3 未覆盖的源文件列表

| 序号 | 文件路径 | 代码行数 | 说明 |
|------|---------|---------|------|
| 1 | src/xxx/file1.cc | L行 | 原因说明 |
| 2 | src/xxx/file2.cc | L行 | 原因说明 |
| ... | ... | ... | ... |

---

## 五、测试用例特点

### 5.1 测试类型分布

| 测试类型 | 占比 | 说明 |
|---------|------|------|
| 正常逻辑测试 | 40% | 验证功能正常工作 |
| 异常场景测试 | 30% | 空指针、无效参数、错误处理 |
| 边界条件测试 | 20% | 零值、最大值、资源边界 |
| 并发安全测试 | 10% | 多线程访问、线程安全 |

### 5.2 测试质量评估

与之前的简单测试相比，本次生成的测试用例具有以下特点：

1. **全面性**：覆盖正常逻辑、异常场景、边界条件
2. **深度性**：不仅测试返回值，还测试内部状态变化
3. **可维护性**：测试代码结构清晰，注释完整
4. **独立性**：每个测试用例相互独立，可单独运行

---

## 六、本次测试覆盖的源文件

| 序号 | 文件路径 | 代码行数 |
|------|---------|---------|
| 1 | src/xxx/covered_file1.cc | L行 |
| 2 | src/xxx/covered_file2.cc | L行 |
| ... | ... | ... |

---

## 七、测试环境

- **编译器**：GCC X.X
- **C++标准**：C++17
- **测试框架**：Google Test + Google Mock
- **构建工具**：CMake 3.14+
- **测试目录**：`test/`
- **编译并发数**：-jN

---

## 八、编译和运行

### 8.1 编译命令

```bash
cd <仓库路径>
mkdir -p build && cd build
ASCEND_TOOLKIT_HOME=<路径> HCOMM_CODE_HOME=<路径> cmake ..
make -j<并发数>
```

### 8.2 运行测试

```bash
cd build
ctest --output-on-failure
```

### 8.3 运行单个测试

```bash
cd build
./output/bin/test_<测试名称>
```

---

## 九、后续建议

### 9.1 提升覆盖率

1. **修复CMakeLists.txt**：确保所有测试文件正确链接源文件
2. **完善测试用例**：为未覆盖的重要文件补充测试
3. **提高测试深度**：增加更多的异常场景和边界条件测试

### 9.2 持续集成

1. **配置CI/CD**：自动运行测试套件
2. **代码覆盖率**：使用gcov/lcov生成详细覆盖率报告
3. **测试报告**：自动生成测试报告和趋势分析

### 9.3 测试维护

1. **定期更新**：随着代码更新，同步更新测试用例
2. **回归测试**：每次代码提交前运行完整测试套件
3. **性能测试**：增加性能测试和压力测试

---

## 十、测试用例示例（可选）

### 10.1 正常场景测试

```cpp
TEST_F(XxxTest, NormalCase_Success) {
    // 测试代码
    EXPECT_EQ(result, expected);
}
```

### 10.2 异常场景测试

```cpp
TEST_F(XxxTest, AbnormalCase_Fail) {
    // 测试代码
    EXPECT_EQ(result, error_code);
}
```

### 10.3 边界条件测试

```cpp
TEST_F(XxxTest, BoundaryCase) {
    // 测试代码
    EXPECT_EQ(result, expected);
}
```

---

## 十一、总结

### 11.1 主要成果

| 指标 | 数值 |
|------|------|
| 测试文件数量 | N个 |
| 测试代码量 | L行 |
| 文件覆盖率 | XX.XX%（已覆盖数/总数） |
| 行数覆盖率 | XX.XX%（已覆盖行数/总行数） |
| 测试通过率 | XX.XX% |

### 11.2 测试质量

从简单的结构体大小测试升级为全面的功能测试，覆盖：
- ✅ 正常逻辑场景
- ✅ 异常场景处理
- ✅ 边界条件测试
- ✅ 并发安全测试

### 11.3 后续工作

1. 修复CMakeLists.txt配置，确保所有测试正确链接源文件
2. 为剩余未覆盖的文件补充测试用例
3. 在完整Ascend CANN环境中运行和验证测试
4. 生成代码覆盖率报告（使用gcov/lcov）

---

**报告生成时间：** YYYY-MM-DD  
**报告生成工具：** OpenCode AI Assistant  
**测试框架：** Google Test + Google Mock  
**统计方法：** 从成功编译测试的 link.txt 提取被测试源文件，统计代码行数
```

---

## 第十步：报告生成完整脚本（参考）

以下是一个完整的报告生成脚本，可在第八步统计数据收集完成后使用：

```bash
#!/bin/bash
# 完整报告生成脚本

cd <CheckerL2路径>

# 读取统计数据
source /tmp/coverage_report/coverage_stats.txt 2>/dev/null || true
source /tmp/coverage_report/test_stats.txt 2>/dev/null || true

# 定义报告文件名
REPORT_DATE=$(date +%Y%m%d)
REPORT_FILE="ut_report_comprehensive_${REPORT_DATE}.md"

# 计算通过率
if [ "$TOTAL_TESTS" -gt 0 ]; then
    PASS_RATE=$(awk "BEGIN {printf \"%.2f\", ($PASSED_TESTS/$TOTAL_TESTS)*100}")
else
    PASS_RATE="0.00"
fi

# 生成完整报告
cat > "$REPORT_FILE" << 'REPORT_EOF'
# 单元测试报告：CheckerL2

**日期：** REPORT_DATE_PLACEHOLDER  
**代码仓库：** REPO_PATH_PLACEHOLDER  
**测试生成方式：** 自动生成 + 人工优化  
**报告类型：** 测试覆盖率统计报告

---

## 一、执行概要

### 1.1 测试执行统计

| 指标 | 数值 |
|------|------|
| 测试用例总数 | TOTAL_TESTS_PLACEHOLDER |
| 通过用例数 | PASSED_TESTS_PLACEHOLDER |
| 失败用例数 | FAILED_TESTS_PLACEHOLDER |
| **通过率** | **PASS_RATE_PLACEHOLDER%** |

### 1.2 覆盖率统计

| 项目 | 数值 |
|------|------|
| 源文件总数 | TOTAL_FILE_COUNT_PLACEHOLDER个 |
| 本次测试覆盖的源文件数 | TESTED_FILE_COUNT_PLACEHOLDER个 |
| **文件覆盖率** | **FILE_COVERAGE_PLACEHOLDER%** |
| 源代码总行数 | TOTAL_LINES_PLACEHOLDER行 |
| **被覆盖源码行数** | COVERED_LINES_PLACEHOLDER行 |
| **行数覆盖率** | **LINE_COVERAGE_PLACEHOLDER%** |

### 1.3 测试用例执行详情

| 序号 | 测试名称 | 测试用例数 | 通过数 | 失败数 | 状态 |
|------|----------|-----------|--------|--------|------|
TEST_DETAIL_PLACEHOLDER

### 1.4 失败用例分析

FAILED_TEST_PLACEHOLDER

---

## 二、覆盖率统计说明

### 2.1 统计方法

本次统计采用正确的覆盖率计算方法：

**行数覆盖率** = （被测试覆盖的源码行数 / 源码总行数）× 100%

**统计方式**：
1. 从所有成功编译的测试可执行文件对应的 link.txt 中提取被测试的源文件
2. 统计这些源文件的代码行数（去除空行和注释）
3. 除以源码总行数

---

## 三、本次测试覆盖的源文件

COVERED_FILES_PLACEHOLDER

---

## 四、未覆盖的源文件列表

UNCOVERED_FILES_PLACEHOLDER

---

## 五、测试环境

- **编译器**：GCC (g++)
- **C++标准**：C++17
- **测试框架**：Google Test + Google Mock
- **构建工具**：CMake 3.14+
- **测试目录**：`test/`

---

## 六、编译和运行

### 6.1 编译命令

```bash
cd <仓库路径>
mkdir -p build && cd build
ASCEND_TOOLKIT_HOME=<路径> HCOMM_CODE_HOME=<路径> cmake ..
make -j<并发数>
```

### 6.2 运行测试

```bash
cd build
ctest --output-on-failure
```

---

## 七、后续建议

### 7.1 提升覆盖率

1. **修复CMakeLists.txt**：确保所有测试文件正确链接源文件
2. **完善测试用例**：为未覆盖的重要文件补充测试
3. **提高测试深度**：增加更多的异常场景和边界条件测试

### 7.2 持续集成

1. **配置CI/CD**：自动运行测试套件
2. **代码覆盖率**：使用gcov/lcov生成详细覆盖率报告
3. **测试报告**：自动生成测试报告和趋势分析

---

## 八、总结

### 8.1 主要成果

| 指标 | 数值 |
|------|------|
| 测试文件数量 | TESTED_FILE_COUNT_PLACEHOLDER个 |
| 测试代码量 | COVERED_LINES_PLACEHOLDER行 |
| 文件覆盖率 | FILE_COVERAGE_PLACEHOLDER% |
| 行数覆盖率 | LINE_COVERAGE_PLACEHOLDER% |
| 测试通过率 | PASS_RATE_PLACEHOLDER% |

### 8.2 测试质量

从简单的结构体大小测试升级为全面的功能测试，覆盖：
- ✅ 正常逻辑场景
- ✅ 异常场景处理
- ✅ 边界条件测试

### 8.3 后续工作

1. 修复CMakeLists.txt配置，确保所有测试正确链接源文件
2. 为剩余未覆盖的文件补充测试用例
3. 在完整Ascend CANN环境中运行和验证测试

---

**报告生成时间：** REPORT_DATE_PLACEHOLDER  
**报告生成工具：** OpenCode AI Assistant  
**测试框架：** Google Test + Google Mock  
**统计方法：** 从成功编译测试的 link.txt 提取被测试源文件，统计代码行数
REPORT_EOF

# 替换占位符
sed -i "s|REPORT_DATE_PLACEHOLDER|$(date +%Y-%m-%d)|g" "$REPORT_FILE"
sed -i "s|REPO_PATH_PLACEHOLDER|$(pwd)|g" "$REPORT_FILE"
sed -i "s|TOTAL_TESTS_PLACEHOLDER|${TOTAL_TESTS:-0}|g" "$REPORT_FILE"
sed -i "s|PASSED_TESTS_PLACEHOLDER|${PASSED_TESTS:-0}|g" "$REPORT_FILE"
sed -i "s|FAILED_TESTS_PLACEHOLDER|${FAILED_TESTS:-0}|g" "$REPORT_FILE"
sed -i "s|PASS_RATE_PLACEHOLDER|${PASS_RATE}|g" "$REPORT_FILE"
sed -i "s|TOTAL_FILE_COUNT_PLACEHOLDER|${TOTAL_FILE_COUNT:-0}|g" "$REPORT_FILE"
sed -i "s|TESTED_FILE_COUNT_PLACEHOLDER|${TESTED_FILE_COUNT:-0}|g" "$REPORT_FILE"
sed -i "s|FILE_COVERAGE_PLACEHOLDER|${FILE_COVERAGE:-0.00}|g" "$REPORT_FILE"
sed -i "s|TOTAL_LINES_PLACEHOLDER|${TOTAL_LINES:-0}|g" "$REPORT_FILE"
sed -i "s|COVERED_LINES_PLACEHOLDER|${COVERED_LINES:-0}|g" "$REPORT_FILE"
sed -i "s|LINE_COVERAGE_PLACEHOLDER|${LINE_COVERAGE:-0.00}|g" "$REPORT_FILE"

# 插入测试执行详情
TEST_DETAIL=$(cat /tmp/coverage_report/ctest_output.log 2>/dev/null | grep -E "^[0-9]+:" | head -50 || echo "| 1 | (请手动补充) | - | - | - | - |")
sed -i "s|TEST_DETAIL_PLACEHOLDER|${TEST_DETAIL}|g" "$REPORT_FILE" 2>/dev/null || true

# 插入失败用例分析
FAILED_DETAIL="无"
if [ "${FAILED_TESTS:-0}" -gt 0 ]; then
    FAILED_DETAIL=$(cat /tmp/coverage_report/failed_tests_list.txt 2>/dev/null || echo "请查看详细日志")
fi
sed -i "s|FAILED_TEST_PLACEHOLDER|${FAILED_DETAIL}|g" "$REPORT_FILE" 2>/dev/null || true

# 插入已覆盖文件列表
COVERED_FILES=$(cat /tmp/coverage_report/covered_files_detail.txt 2>/dev/null | \
    awk -F: '{print "| " NR " | " $1 " | " $2 " |"}' | head -100 || \
    echo "| 1 | (请手动补充) | - |")
sed -i "s|COVERED_FILES_PLACEHOLDER|${COVERED_FILES}|g" "$REPORT_FILE" 2>/dev/null || true

# 插入未覆盖文件列表
UNCOVERED_FILES=$(cat /tmp/coverage_report/uncovered_files.txt 2>/dev/null | \
    awk -F: '{print "| " NR " | " $1 " | " $2 " |"}' | head -100 || \
    echo "| 1 | (请手动补充) | - |")
sed -i "s|UNCOVERED_FILES_PLACEHOLDER|${UNCOVERED_FILES}|g" "$REPORT_FILE" 2>/dev/null || true

echo "=========================================="
echo "测试报告已生成: $REPORT_FILE"
echo "=========================================="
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
8. **不要改动原有 `test/` 目录下的任何内容**
9. **第八步必须执行覆盖率分析**，报告中需包含未覆盖文件列表和行数统计
10. **覆盖率统计包括文件覆盖率和行数覆盖率两个维度**
11. **报告必须包含测试用例执行统计**：总数、通过数、失败数、通过率
12. **失败用例必须逐一分析具体原因**，包括断言失败、段错误、超时、异常等分类，并给出建议修复方式
13. **⚠️ 覆盖率统计必须只统计实际成功编译的测试所链接的源文件**，不能统计所有 CMakeLists.txt 中引用的文件
14. **如果新增测试链接的源文件已在覆盖列表中，覆盖率不会变化**，要提升覆盖率需要为未覆盖的源文件添加新测试

---

## 覆盖率统计方法说明

### 为什么测试用例增加但覆盖率不变？

**根本原因：** 新增测试链接的源文件可能早已被其他测试（即使编译失败）的 CMakeLists.txt 引用过。

**示例：**
```
假设：
- test_A 引用 src/file1.cc, src/file2.cc（编译成功）
- test_B 引用 src/file1.cc, src/file3.cc（编译失败）
- test_C 引用 src/file1.cc, src/file4.cc（编译成功）

错误统计方式（统计所有 CMakeLists.txt 引用）：
  覆盖文件 = file1, file2, file3, file4（4个文件）

正确统计方式（仅统计成功编译的测试）：
  覆盖文件 = file1, file2, file4（3个文件）
```

### 正确的统计流程

1. **获取成功编译的测试列表**：从 `build/output/bin/test_*` 获取
2. **提取每个成功测试链接的源文件**：从 `build/.../link.txt` 或对应 CMakeLists.txt 提取
3. **去重统计**：合并所有成功测试链接的源文件
4. **计算覆盖率**：用实际覆盖的文件/行数除以总数

### 旧方法的问题

```bash
# ❌ 错误：统计所有 CMakeLists.txt 中引用的文件
grep -rho '\${CMAKE_SOURCE_DIR}/src/.*\.cc' test --include="CMakeLists.txt"
```

这会把编译失败的测试引用的文件也算进去，导致覆盖率虚高且不会随测试增加而变化。

### 新方法

```bash
# ✅ 正确：只统计成功编译的测试链接的文件
for test_exe in $(ls build/output/bin/test_*); do
    # 从 link.txt 提取实际链接的源文件
    grep -oE 'src/[^ ]+\.(cc|cpp)' "build/.../${test_exe}.dir/link.txt"
done | sort -u
```
