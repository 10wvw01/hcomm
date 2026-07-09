---
name: reviewing-code
description: 检视本地代码、代码审计 - 对指定目录或文件进行代码检视，生成代码质量报告
---

# reviewing-code

此技能用于对本地代码进行静态检视，包括代码扫描、问题分析、编码规范检查，并生成详细的代码检视报告。

## 路径说明

> **重要**：本 Skill 中所有路径约定如下：
> - **脚本目录**：`~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/`
> - **References 目录**：`~/.config/opencode/skills/compute-network-skills/reviewing-code/references/`
> - **Skill 基础目录**：`~/.config/opencode/skills/compute-network-skills/reviewing-code/`

## 工具脚本

技能目录包含以下标准化工具脚本，用于简化操作流程：

| 脚本名称 | 用途 | 说明 |
|---------|------|------|
| `scan_code.sh` | 扫描代码文件 | 扫描指定目录，列出所有代码文件及其统计信息 |
| `analyze_code.sh` | 分析代码质量 | 分析代码复杂度、潜在问题等 |
| `generate_report.sh` | 生成检视报告 | 根据分析结果生成Markdown格式的检视报告 |
| `submit_report.sh` | 提交检视报告 | 将检视报告提交到指定仓库 |

**脚本使用方法**：
```bash
# 在指定目录下执行
bash ~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/<脚本名>.sh [参数]
```

## Usage

当用户请求以下操作时触发此技能：
- **检视代码{路径}** - 例如"检视代码 /path/to/src"
- **review代码{路径}** - 例如"review代码 ./src"
- **审计代码{路径}** - 例如"审计代码 /home/user/project"
- **代码检视{路径}** - 例如"代码检视 ~/projects/myproject"

**触发示例**：
- "检视代码 /home/user/project/src"
- "review代码 ./src"
- "审计代码 ~/myproject"
- "帮我检视下这个项目的代码"

## ⚡ 全自动执行模式

**核心原则**：此技能设计为**完全自动化执行**，从开始到结束**不需要任何用户干预或确认**。

### 自动化执行要求

1. **禁止中途询问用户**
   - 不要询问"是否继续？"
   - 不要询问"是否确认提交？"
   - 不要询问"检视报告是否满意？"
   - 直接按照流程执行到底

2. **自动处理错误**
   - 如果某个步骤失败，尝试自动恢复或跳过
   - 只在无法继续时才报告错误

3. **批量执行命令**
   - 当多个命令相互独立时，可以在同一个响应中并行执行
   - 减少交互轮次，提高效率

## 前置条件

1. 指定的目标代码目录存在
2. 当前工作目录有读取目标目录的权限
3. 如果需要提交报告，需要有目标仓库的访问权限

## Steps

### 0. 解析目标路径

从用户提供的路径中提取：
- 代码目录路径（如 `/home/user/project/src`）
- 文件扩展名（自动识别语言类型）

**自动化要求**：直接解析，不要询问用户确认。

### 1. 扫描代码文件

使用标准化脚本扫描代码文件：

```bash
bash ~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/scan_code.sh {代码目录路径}
```

**示例**：
```bash
bash ~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/scan_code.sh /home/user/project/src
```

**脚本功能**：
- 自动识别代码语言类型（C/C++、Python、Java等）
- 统计代码行数、文件数
- 列出所有待检视的文件
- 显示目录结构

### 2. 读取代码文件

并行读取所有待检视的代码文件：

```bash
# 列出所有代码文件
find {代码目录} -type f \( -name "*.h" -o -name "*.cc" -o -name "*.cpp" -o -name "*.c" -o -name "*.py" -o -name "*.java" \) 2>/dev/null

# 读取单个文件内容
read {文件路径}
```

### 3. 深入分析代码

根据代码类型进行深入分析：

#### 3.1 判断是否需要深入分析

根据以下条件判断是否需要深入分析：
- 代码文件数量 > 20 个
- 总代码行数 > 1000 行
- 涉及核心模块
- 存在复杂的业务逻辑

#### 3.2 深入分析命令

```bash
# 查看目录结构
ls -la {代码目录}
tree {代码目录}

# 搜索关键字
grep -rn "关键字" {代码目录} --include="*.h" --include="*.cpp"

# 查看文件详情
stat {文件路径}
```

#### 3.3 深入分析要点

##### 3.3.1 资源管理类代码
对于涉及资源分配、释放的代码（如内存、文件、网络连接）：

**高风险场景**：
- 批量操作失败后的资源泄漏
- 异常路径下的资源释放
- 重复释放或未释放
- 空指针检查不一致

**检视要点**：
- 批量操作失败时，是否有机制处理未处理的资源
- 异常退出时，是否清理了已分配的资源
- 是否有防止重复释放的机制
- 新增的空指针检查是否合理
- 是否考虑了所有可能的失败场景

##### 3.3.2 性能优化类代码
对于涉及性能优化的代码（如批量操作、去重、排序）：

**检视要点**：
- 优化是否真的有效（需要性能数据支撑）
- 排序去重是否必要（是否存在重复数据）
- 内存分配是否高效（是否需要预分配）
- 复杂度分析是否正确
- 是否考虑了边界情况（空列表、单个元素、大量元素）

##### 3.3.3 接口变更类代码
对于涉及接口修改的代码：

**检视要点**：
- 新增接口的命名是否符合规范
- 接口参数和返回值是否合理
- 是否有文档说明接口用途
- 调用方是否全部更新
- 是否有向后兼容性问题

##### 3.3.4 线程安全类代码
对于涉及多线程的代码：

**检视要点**：
- 是否有适当的锁保护
- 是否存在死锁风险
- 是否有竞态条件
- 锁的粒度是否合理

##### 3.3.5 错误处理类代码

**检视要点**：
- 错误处理策略是否清晰
- 错误日志是否充分
- 是否有错误恢复机制
- 是否有降级处理逻辑

#### 3.4 代码格式和规范

**检视要点**：

根据 `~/.config/opencode/skills/compute-network-skills/reviewing-code/references/huawei_cpp_coding_standards.md` 中的规范进行检视（针对C++代码）：

**命名规范**：
- 文件名：小写 + 下划线，如 `my_class.h`、`my_class.cc`
- 类名：PascalCase（UpperCamelCase），如 `class MyClass {}`
- 缩写应全大写，如 `class HTTPClient {}`
- 局部变量：snake_case，如 `my_variable`
- 成员变量：snake_case_（尾部下划线），如 `member_variable_`
- 成员函数：PascalCase，如 `GetValue()`
- 参数：snake_case，如 `input_param`
- 常量：kPascalCase，如 `const int kMaxValue = 100;`
- 宏：UPPER_SNAKE_CASE，如 `#define MAX_SIZE 100`
- 命名空间：lower_snake_case，如 `namespace my_namespace {}`
- 布尔变量：使用 is/has/can 前缀，如 `isValid`、`hasData`、`canExecute`

**格式规范**：
- 缩进：4个空格，禁止使用 tab
- 行长：最多120字符
- 大括号：K&R 风格（左大括号同行）
- 关键字后空格：`if (`、`while (`、`for (`、`switch (`
- 运算符周围空格：`a + b`、`a == b`、`a = b`
- 函数名后无空格：`myFunction(param)`
- 逗号后空格：`function(a, b, c)`

**头文件规范**：
- 使用 `#pragma once` 或传统 include guard
- include 顺序：对应头文件 → C系统头 → C++标准库 → 第三方库 → 项目头

**C++ 标准**：
- 优先使用 C++11/17 特性（auto、nullptr、override、final、智能指针、范围for循环等）
- 使用 `static_cast` 等类型转换，禁止 C 风格强制转换
- 禁止 `goto` 语句
- 禁止 `using namespace std`

**代码质量**：
- 使用智能指针管理内存（std::unique_ptr、std::shared_ptr）
- 避免 raw new/delete
- 使用 std::make_unique 和 std::make_shared
- 正确使用 const 成员函数
- 大对象通过 const 引用传递
- 函数长度不超过 50 行
- 避免嵌套超过 3 层

**结构体初始化检查**：

根据项目特定规范，必须检查结构体初始化：

**检视要点**：
- 所有结构体在使用前必须初始化
- 支持的初始化方式：`{}`、`= {}`、构造函数初始化、逐个成员初始化
- 禁止使用未初始化的结构体

**风险等级**：**高风险**（可能导致未定义行为、数据错误、崩溃）

### 4. 代码检视

根据代码内容进行检视，关注以下维度：

#### 4.1 功能正确性
- 代码是否实现了预期功能
- 逻辑是否正确
- 边界条件是否考虑

#### 4.2 代码风格

根据编码规范检视代码风格：

**命名规范检查**：
- 文件名：小写 + 下划线（`my_class.h`）
- 类名：PascalCase（`MyClass`）
- 变量名：snake_case（`my_variable`）
- 成员变量：snake_case_（`member_variable_`）
- 函数名：PascalCase（`GetValue`）
- 常量：kPascalCase（`kMaxValue`）
- 宏：UPPER_SNAKE_CASE（`MAX_SIZE`）
- 布尔变量：is/has/can 前缀（`isValid`）

**格式规范检查**：
- 缩进：4个空格（禁止 tab）
- 行长：≤ 120字符
- 大括号：K&R 风格
- 空格使用：关键字后、运算符周围、逗号后
- 函数调用：函数名后无空格

**代码质量检查**：
- 使用智能指针（unique_ptr、shared_ptr）
- 正确使用 const 成员函数
- 大对象通过 const 引用传递
- 函数长度 ≤ 50 行
- 嵌套层级 ≤ 3 层
- 使用现代 C++ 特性（auto、nullptr、override 等）
- 避免禁止的构造（C风格转换、goto 等）

**注释规范检查**：
- 公共函数必须有头注释
- 非明显逻辑需要注释
- 使用 // 单行注释，/* */ 多行注释
- 注释应说明参数和返回值

**结构体初始化检查**（项目特定规范）：
- 所有结构体在使用前必须初始化
- 检查结构体声明是否使用值初始化或构造函数初始化
- 检查函数参数中的结构体是否已初始化
- 检查返回值中的结构体是否已初始化
- 风险等级：高风险（可能导致未定义行为）

#### 4.3 错误处理
- 是否有适当的错误检查
- 错误处理是否完善
- 是否有资源泄漏风险
- 异常路径是否处理

#### 4.4 日志记录
- 日志级别是否合理（INFO/WARNING/ERROR）
- 日志内容是否包含关键信息
- 是否有调试日志

#### 4.5 性能影响
- 是否会影响性能
- 是否有性能优化
- 是否有性能测试数据
- 复杂度是否合理

#### 4.6 安全性
- 是否存在安全隐患
- 是否有缓冲区溢出风险
- 是否有未验证的输入
- 是否有信息泄露风险

#### 4.7 资源管理
- 资源分配和释放是否配对
- 是否有资源泄漏
- 是否有双重释放
- 批量操作是否有资源泄漏风险

#### 4.8 测试覆盖
- 是否需要补充测试用例
- 测试用例是否充分
- 是否有边界测试

#### 4.9 文档更新
- 是否需要更新相关文档
- 接口文档是否完善

**重要**：按照编码规范进行检视，如果违背规范，必须指出并建议修改。

### 5. 生成检视报告

创建Markdown格式的检视报告

**文件命名规范**：`{目录名}_review_{日期}.md`

**示例**：`src_review_20240101.md`

**存储位置**：`~/projects/CodeReview/{目录名}_review_{日期}.md`

#### 5.1 报告模板

使用标准模板文件：`~/.config/opencode/skills/compute-network-skills/reviewing-code/references/stockcode_review_template.md`

模板变量说明：
- `{PROJECT_NAME}` - 项目/目录名称
- `{CODE_PATH}` - 代码路径
- `{DATE}` - 检视日期
- `{FILE_COUNT}` - 代码文件数
- `{TOTAL_LINES}` - 总代码行数
- `{FILE_LIST}` - 文件清单
- `{代码分析内容}` - 代码分析详情
- 其他占位符根据实际情况填写

#### 5.2 报告质量要求

- **完整性**: 必须覆盖所有主要代码文件
- **准确性**: 代码位置和描述必须准确
- **可操作性**: 建议必须具体可操作
- **结构化**: 使用清晰的层级结构
- **客观性**: 基于事实分析，避免主观臆断

直接生成报告，不要询问用户是否满意。

### 6. 提交检视报告（可选）

如果用户需要保存报告到仓库，使用标准化脚本：

```bash
bash ~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/submit_report.sh [选项] {报告文件路径}
```

**示例**：
```bash
# 交互式提交
bash ~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/submit_report.sh ~/projects/CodeReview/src_review_20240101.md

# 自动化模式（跳过确认）
bash ~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/submit_report.sh --force ~/projects/CodeReview/src_review_20240101.md
```

**脚本功能**：
- 检查报告文件是否存在
- 自动生成提交信息
- 推送到远程仓库（如果配置）

### 7. 完成报告

使用 attempt_completion 工具报告任务完成，包含：
- 检视报告的简要总结
- 检视结论
- 报告文件位置
- 主要问题概述

## 检视要点总结

### 通用检视要点

1. **功能正确性**：代码是否实现了预期功能
2. **代码风格**：是否与现有代码风格一致，符合编码规范
3. **错误处理**：是否有适当的错误检查和处理
4. **日志记录**：是否有足够的日志便于调试
5. **性能影响**：是否会影响性能
6. **安全性**：是否存在安全隐患
7. **测试覆盖**：是否需要补充测试用例
8. **资源管理**：资源分配和释放是否配对

### 编码规范检视要点

根据编码规范，重点关注：

**命名规范**：
- [ ] 文件名：小写 + 下划线
- [ ] 类名：PascalCase（缩写全大写）
- [ ] 变量：snake_case
- [ ] 成员变量：snake_case_（尾部下划线）
- [ ] 函数：PascalCase
- [ ] 常量：kPascalCase
- [ ] 宏：UPPER_SNAKE_CASE
- [ ] 布尔变量：is/has/can 前缀

**格式规范**：
- [ ] 缩进：4个空格（禁止 tab）
- [ ] 行长：≤ 120字符
- [ ] 大括号：K&R 风格
- [ ] 关键字后空格：if (、while (、for (、switch (
- [ ] 运算符周围空格：a + b、a == b、a = b
- [ ] 函数调用：myFunction(param)（函数名后无空格）
- [ ] 逗号后空格：function(a, b, c)

**代码质量**：
- [ ] 使用智能指针（unique_ptr、shared_ptr）
- [ ] 避免 raw new/delete
- [ ] 正确使用 const 成员函数
- [ ] 大对象通过 const 引用传递
- [ ] 函数长度 ≤ 50 行
- [ ] 嵌套层级 ≤ 3 层
- [ ] 使用现代 C++ 特性（auto、nullptr、override 等）
- [ ] 避免禁止的构造（C风格转换、goto、VLAs）

### 特定类型检视要点

#### 资源管理类代码

- 批量操作失败后的资源泄漏
- 异常路径下的资源释放
- 防止重复释放
- 空指针检查的一致性
- 资源清理的完整性

#### 性能优化类代码

- 优化的有效性（需要数据支撑）
- 排序去重的必要性
- 内存分配效率
- 时间复杂度分析
- 边界情况处理

#### 接口变更类代码

- 接口命名规范
- 参数和返回值合理性
- 文档说明完善性
- 调用方更新完整性
- 向后兼容性

#### 多线程代码

- 锁保护的完整性
- 死锁风险
- 竞态条件
- 锁粒度合理性

## 检视技巧

### 1. 快速浏览阶段

- 首先了解项目结构
- 统计代码规模（文件数、行数）
- 快速浏览主要代码文件

### 2. 深入分析阶段

- 对于关键文件，使用 `Read` 工具读取完整内容
- 对于相关定义，使用 `Grep` 工具搜索
- 对于复杂逻辑，绘制流程图或状态机

### 3. 问题识别阶段

- 标注问题位置（文件:行号）
- 评估问题风险等级
- 提出具体的修改建议
- 判断是否为阻塞性问题

### 4. 报告生成阶段

- 按照模板结构化输出
- 确保每个问题都有具体建议
- 给出整体评估和建议

### 5. 批量并行操作

- 使用多个 `Read` 工具并行读取文件
- 使用多个 `Grep` 工具并行搜索
- 减少交互轮次，提高效率

## 配置信息

默认配置（可根据实际情况调整）：

| 配置项 | 默认值 |
|--------|--------|
| 代码检视目录 | 用户指定 |
| 报告输出目录 | `~/projects/CodeReview/` |
| 报告仓库 | 用户指定（可选）|
| 编码规范 | `~/.config/opencode/skills/compute-network-skills/reviewing-code/references/huawei_cpp_coding_standards.md` |
| 工具脚本目录 | `~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/` |

## 脚本使用示例

### 完整检视流程示例

```bash
# 1. 扫描代码目录
bash ~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/scan_code.sh /home/user/project/src

# 2. 分析代码质量
bash ~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/analyze_code.sh /home/user/project/src

# 3. 生成检视报告
bash ~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/generate_report.sh /home/user/project/src

# 4. 提交报告（可选）
bash ~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/submit_report.sh ~/projects/CodeReview/src_review_20240101.md
```

### 单独使用脚本示例

```bash
# 只扫描代码
bash ~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/scan_code.sh /path/to/code

# 只生成报告
bash ~/.config/opencode/skills/compute-network-skills/reviewing-code/scripts/generate_report.sh /path/to/code
```

## 错误处理

### 脚本自动处理的错误

以下错误由脚本自动处理，无需手动干预：

**1. scan_code.sh**
- 目录不存在 → 给出错误提示
- 权限不足 → 给出错误提示
- 空目录 → 给出警告

**2. analyze_code.sh**
- 文件读取失败 → 跳过该文件并记录
- 编码问题 → 尝试不同编码

**3. generate_report.sh**
- 报告目录不存在 → 自动创建
- 写入失败 → 报告错误

### 手动处理的错误

1. **目录路径无效**
   - 检查路径是否正确
   - 检查目录是否存在

2. **权限不足**
   - 检查文件读取权限
   - 使用 sudo 或更改权限

## 常见问题

### Q: 如何指定检视范围？

可以通过以下方式指定检视范围：
- 指定完整目录：`/home/user/project/src`
- 指定单个文件：`/home/user/project/src/main.cpp`
- 指定多个目录：分别检视每个目录

### Q: 检视报告应该多详细？

根据代码复杂度调整：
- 简单项目：简要说明即可
- 复杂项目：详细分析每个文件
- 核心模块：深入分析潜在风险

### Q: 如何判断问题风险等级？

- **高风险**: 可能导致资源泄漏、崩溃、安全漏洞、数据丢失
- **中风险**: 可能导致功能异常、性能下降、兼容性问题
- **低风险**: 代码质量问题、可读性问题、格式问题

### Q: 如何处理非C++代码？

此技能主要针对C++代码进行优化。对于其他语言：
- Python：主要关注代码风格、PEP8规范
- Java：主要关注代码风格、Java编码规范
- 其他语言：通用代码质量检视

## 执行流程图

```
开始
  │
  ▼
解析目标路径 ────────────────────────────┐
  │                                      │
  ▼                                      │
扫描代码文件 (scan_code.sh) ────────────┤
  │                                      │
  ▼                                      │
读取代码文件 (Read工具) ─────────────────┤ ── 全部自动执行
  │                                      │
  ▼                                      │
深入分析代码 ─────────────────────────── │
  ├─ 并行读取多个文件 ──────────────────┤
  │                                      │
  ▼                                      │
判断是否需要深入分析 ─────────────────── │
  ├─ 是 ──> 深入分析 ─────────────────── │
  │                                      │
  ├─ 否 ──> 跳过深入分析 ─────────────── │
  │                                      │
  ▼                                      │
生成检视报告 (generate_report.sh) ───────┤
  │                                      │
  ▼                                      │
提交报告 (submit_report.sh) ─────────────┤ (可选)
  │                                      │
  ▼                                      │
完成（attempt_completion）───────────────┘
```

**重要提醒**：整个流程中**不允许**出现任何询问用户的操作，必须完全自动化执行。

## 检视质量标准

### 优秀的检视报告应具备：

1. **完整性**: 覆盖所有重要代码
2. **准确性**: 代码位置和描述准确无误
3. **可操作性**: 建议具体且可操作
4. **结构化**: 层次清晰，易于阅读
5. **客观性**: 基于事实，避免主观臆断
6. **专业性**: 符合编码规范和最佳实践
7. **时效性**: 快速响应，及时反馈

### 检视报告质量检查清单：

- [ ] 是否覆盖了所有主要代码文件
- [ ] 每个问题是否有具体的位置信息
- [ ] 每个问题是否有风险等级评估
- [ ] 每个问题是否有具体的修改建议
- [ ] 是否区分了阻塞性和非阻塞性问题
- [ ] 是否提供了改进建议
- [ ] 报告格式是否符合模板要求
