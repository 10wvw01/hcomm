---
name: reviewing-gitcode
description: 检视代码、审查PR、代码review - 从GitCode拉取指定PR的提交，进行代码检视，并将检视结果提交到指定仓库
---

# reviewing-gitcode

此技能用于自动化GitCode平台的PR代码检视流程，包括拉取PR、分析代码变更、生成检视报告并提交到指定仓库。

## 路径说明

> **重要**：本 Skill 中所有路径约定如下：
> - **脚本目录**：`~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/`
> - **References 目录**：`~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/references/`
> - **Skill 基础目录**：`~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/`

## 工具脚本

技能目录包含以下标准化工具脚本，用于简化操作流程：

| 脚本名称 | 用途 | 说明 |
|---------|------|------|
| `update_master.sh` | 更新master分支 | 拉取upstream/master并重置本地master到最新版本 |
| `fetch_pr.sh` | 拉取PR | 从upstream拉取指定PR到临时分支pr_\<PR\> |
| `get_pr_info.sh` | 获取PR信息 | 显示PR的详细提交信息和变更统计 |
| `check_existing_review.sh` | 检查现有报告 | 检查是否已存在检视报告，如存在则读取基本信息 |
| `cleanup_pr_branch.sh` | 清理临时分支 | 删除PR临时分支 |
| `submit_report.sh` | 提交检视报告 | 将检视报告提交并推送到Hcomm_Review仓库 |
| `post_pr_comment.py` | 提交PR评论 | 将检视报告作为评论提交到GitCode PR |

**脚本使用方法**：
```bash
# 在hcomm目录下执行
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/<脚本名>.sh [参数]
```

## Usage

当用户请求以下操作时触发此技能：
- **检视{PR_NUMBER}** - 例如"检视305"
- **修改检视{PR_NUMBER}** - 例如"修改检视305"或"更新检视305"

**触发示例**：
- "检视305"
- "检视 305"

## ⚡ 全自动执行模式

**核心原则**：此技能设计为**完全自动化执行**，从开始到结束**不需要任何用户干预或确认**。

### 自动化执行要求

1. **禁止中途询问用户**
   - 不要询问"是否继续？"
   - 不要询问"是否确认提交？"
   - 不要询问"检视报告是否满意？"
   - 直接按照流程执行到底

3. **自动处理错误**
   - 如果某个步骤失败，尝试自动恢复或跳过
   - 只在无法继续时才报告错误

4. **批量执行命令**
   - 当多个命令相互独立时，可以在同一个响应中并行执行
   - 减少交互轮次，提高效率

## 前置条件

1. 本地已克隆目标仓库（如 `~/projects/hcomm`）
2. 已配置upstream远程仓库指向源仓库
3. 已克隆检视结果存储仓库（如 `~/projects/Hcomm_Review`）
4. 当前工作目录可以访问hcomm仓库
5. 有权限执行git fetch和git reset操作

## Steps

### 0. 初始化工作环境

**重要**：在开始执行任何操作之前，必须先初始化工作环境：

```bash
# 切换到 hcomm 目录
cd ~/projects/hcomm
```

这确保所有 git 操作都在正确的仓库目录下执行。

**注意**：技能脚本使用固定路径 `~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/`，在提交 PR 评论时直接使用该路径。

### 0.5 更新master分支

**重要**：在开始检视前，必须先更新本地master分支到upstream/master，确保检视基于最新的代码基线。

使用标准化脚本：
```bash
cd ~/projects/hcomm
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/update_master.sh
```

**脚本功能**：
- 自动检查upstream远程仓库配置
- 拉取upstream/master的最新代码
- 切换到master分支（如有未提交修改会给出警告）
- 使用 `reset --hard` 强制同步到最新版本
- 如果upstream/master不存在，自动执行 `git fetch upstream` 后重试
- 如果已是最新版本，会给出提示

**错误处理**（脚本自动处理）：
- 如果 `git fetch upstream master` 失败，尝试先执行 `git fetch upstream`
- 如果本地有未提交的修改，给出警告并停止执行
- 如果upstream不存在，提示用户先配置

### 1. 解析PR信息

从用户提供的PR链接中提取：
- 仓库地址（如 `https://gitcode.com/cann/hcomm`）
- PR编号（如 `305`）

**自动化要求**：直接解析，不要询问用户确认。

### 2. 拉取PR提交

使用标准化脚本从 upstream 远程仓库拉取 PR：

```bash
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/fetch_pr.sh {PR_NUMBER}
```

**示例**：
```bash
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/fetch_pr.sh 305
```

**脚本功能**：
- 自动验证PR编号格式
- 检查upstream和upstream/master是否存在
- 如果分支已存在，自动删除后重新拉取
- 创建临时分支 `pr_{PR_NUMBER}`
- 显示PR基本信息和变更统计
- 给出查看详细差异的命令提示

### 3. 查看提交信息

使用标准化脚本获取PR的详细信息：

```bash
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/get_pr_info.sh {PR_NUMBER}
```

**示例**：
```bash
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/get_pr_info.sh 305
```

**脚本功能**：
- 显示提交Hash、作者、邮箱、日期
- 显示提交标题和详细说明
- 显示变更文件统计（文件数、新增行数、删除行数）
- 显示变更文件列表
- 显示提交历史

可以与步骤 4 并行执行

### 4.5 检查是否已存在检视报告

**重要**：在生成新报告之前，先检查是否已存在该PR的检视报告。

使用标准化脚本：

```bash
# 在hcomm目录下执行
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/check_existing_review.sh {PR_NUMBER}
```

**示例**：
```bash
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/check_existing_review.sh 305
```

**脚本功能**：
- 检查指定PR的检视报告是否存在
- 如果存在，读取并显示基本信息
- 提取报告中的检视结论
- 返回报告文件路径供后续使用
- 支持自定义报告仓库路径

**返回值**：
- `new`：报告不存在，需要创建新报告
- `exists`：报告已存在，可以基于现有报告进行修改

**注意**：此步骤应与步骤 5 并行执行。

### 5. 深入分析代码变更

查看代码差异（仅查看 PR 本身的提交）：

```bash
# 获取 PR 分支的最新提交 hash
COMMIT_HASH=$(git log pr_{PR_NUMBER} -1 --format="%H")

# 查看变更文件统计
git --no-pager show $COMMIT_HASH --stat

# 查看详细差异
git --no-pager show $COMMIT_HASH

# 查看带上下文的差异
git --no-pager show $COMMIT_HASH -U10

# 或者使用 diff 命令查看单个提交的差异
git --no-pager diff $COMMIT_HASH^ $COMMIT_HASH --stat
git --no-pager diff $COMMIT_HASH^ $COMMIT_HASH
git --no-pager diff $COMMIT_HASH^ $COMMIT_HASH -U10
```

**注意**：使用 `git show` 或 `git diff <commit>^ <commit>` 只查看单个提交的变更，而不是整个分支相对于 upstream/master 的累计差异。

### 5. 深入分析代码变更

根据变更类型，选择性地进行深入分析：

#### 5.1 判断是否需要深入分析

根据以下条件判断是否需要深入分析：
- 变更文件数量 > 10 个
- 变更行数 > 500 行
- 涉及核心模块（如通信、资源管理）
- 新增或删除了接口
- 修改了关键数据结构

#### 5.3 深入分析命令

```bash
# 获取 PR 分支的最新提交 hash
COMMIT_HASH=$(git log pr_{PR_NUMBER} -1 --format="%H")

# 查看修改文件的完整内容（并行读取多个文件）
git show $COMMIT_HASH:{file_path_1}
git show $COMMIT_HASH:{file_path_2}
git show $COMMIT_HASH:{file_path_3}

# 搜索相关定义和调用
git grep -n "关键字" $COMMIT_HASH -- "*.h" "*.cc"

# 查看相关头文件
git show $COMMIT_HASH:{header_file_path}

# 查看测试文件变更（仅当前提交）
git diff $COMMIT_HASH^ $COMMIT_HASH -- "test/**/*.cc" "test/**/*.cpp"
```

**注意**：所有命令都使用 `$COMMIT_HASH` 来引用单个提交，确保只检视 PR 本身的变更，而不是整个分支的累计变更。

自动判断是否需要深入分析，批量并行读取相关文件。

#### 5.3 深入分析要点

##### 5.3.1 资源管理类代码
对于涉及资源分配、释放的代码（如 Jetty、Handle、Memory）：

**高风险场景**：
- 批量操作失败后的资源泄漏
- 异常路径下的资源释放
- 重复释放或未释放
- 空指针检查不一致

**检视要点**：
- 批量操作失败时，是否有机制处理未处理的资源
- 异常退出时，是否清理了已分配的资源
- 是否有防止重复释放的机制
- 新增的空指针检查是否合理，原代码是否存在 bug
- 是否考虑了所有可能的失败场景

##### 5.3.2 性能优化类代码
对于涉及性能优化的代码（如批量操作、去重、排序）：

**检视要点**：
- 优化是否真的有效（需要性能数据支撑）
- 排序去重是否必要（是否存在重复数据）
- 内存分配是否高效（是否需要预分配）
- 复杂度分析是否正确
- 是否考虑了边界情况（空列表、单个元素、大量元素）

##### 5.3.3 接口变更类代码
对于涉及接口修改的代码：

**检视要点**：
- 新增接口的命名是否符合规范
- 接口参数和返回值是否合理
- 是否有文档说明接口用途
- 调用方是否全部更新
- 是否有向后兼容性问题
- 析构函数/销毁函数的行为变更是否合理

##### 5.3.4 线程安全类代码
对于涉及多线程的代码：

**检视要点**：
- 是否有适当的锁保护
- 是否存在死锁风险
- 是否有竞态条件
- 锁的粒度是否合理

##### 5.3.5 错误处理类代码

**检视要点**：
- 错误处理策略是否清晰
- 错误日志是否充分
- 是否有错误恢复机制
- 是否有降级处理逻辑
- 错误码定义是否规范

#### 5.4 代码格式和规范

**检视要点**：

根据 `~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/references/huawei_cpp_coding_standards.md` 中的规范进行检视：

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

根据 `~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/references/hcomm_coding_standards.md` 中的规范，必须检查结构体初始化：

**检视要点**：
- 所有结构体在使用前必须初始化
- 支持的初始化方式：`{}`、`= {}`、构造函数初始化、逐个成员初始化
- 禁止使用未初始化的结构体

**风险等级**：**高风险**（可能导致未定义行为、数据错误、崩溃）

**检查方法**：
```bash
# 查找结构体声明
git diff upstream/master...pr_{PR_NUMBER} | grep -E "^\+.*struct\s+\w+"

# 查找结构体变量声明
git diff upstream/master...pr_{PR_NUMBER} | grep -E "^\+.*\w+\s+\w+\s*;"

# 查找可能的未初始化结构体使用
git diff upstream/master...pr_{PR_NUMBER} | grep -E "^\+.*\w+\s+\w+\s*=\s*\w+\s*;"
```

**命令**：
```bash
# 查看格式问题
git diff upstream/master...pr_{PR_NUMBER} | grep -E "^\+.*\s+$"

# 查看命名规范
git diff upstream/master...pr_{PR_NUMBER} | grep -E "^\+.*(class|struct|function)"
```

### 6. 检查是否已存在检视报告

在生成新报告之前，先检查是否已存在该PR的检视报告：

```bash
# 检查报告文件是否存在
REPORT_FILE="~/projects/Hcomm_Review/PR_${PR_NUMBER}_review.md"

if [ -f "$REPORT_FILE" ]; then
    echo "发现已存在的检视报告: $REPORT_FILE"
    # 读取现有报告内容供参考
    # 基于现有报告进行修改或补充
fi
```

**自动化要求**：
- 如果报告存在，自动读取现有报告内容
- 基于现有报告进行更新，而非完全重写
- 保持原有的优点评价和已确认的问题
- 添加新的发现或更新评价

### 6.1 修改现有报告的原则

当修改已存在的检视报告时，遵循以下原则：

1. **保留原有内容**
   - 保留原有的基本信息（PR链接、提交信息等）
   - 保留原有的优点和正面评价
   - 保留已经确认的问题和建议

2. **更新检视结论**
   - 根据新的发现更新检视结论
   - 调整风险等级评估
   - 更新是否同意合入的建议

3. **补充新发现**
   - 添加新发现的问题
   - 补充新的建议
   - 更新测试建议

4. **保持格式一致**
   - 保持原有的报告结构
   - 使用相同的格式和风格
   - 保持markdown格式的一致性

### 7. 代码检视

根据差异内容进行代码检视，关注以下维度：

#### 7.1 功能正确性
- 代码是否实现了预期功能
- 逻辑是否正确
- 边界条件是否考虑

#### 7.2 代码风格

根据 `~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/references/huawei_cpp_coding_standards.md` 和 `~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/references/hcomm_coding_standards.md` 检视代码风格：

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
- 检查结构体数组的每个元素是否都已初始化
- 风险等级：高风险（可能导致未定义行为）

#### 7.3 错误处理
- 是否有适当的错误检查
- 错误处理是否完善
- 是否有资源泄漏风险
- 异常路径是否处理

#### 7.4 日志记录
- 日志级别是否合理（INFO/WARNING/ERROR）
- 日志内容是否包含关键信息
- 是否有调试日志

#### 7.5 性能影响
- 是否会影响性能
- 是否有性能优化
- 是否有性能测试数据
- 复杂度是否合理

#### 7.6 安全性
- 是否存在安全隐患
- 是否有缓冲区溢出风险
- 是否有未验证的输入
- 是否有信息泄露风险

#### 7.7 资源管理
- 资源分配和释放是否配对
- 是否有资源泄漏
- 是否有双重释放
- 批量操作是否有资源泄漏风险

#### 7.8 测试覆盖
- 是否需要补充测试用例
- 测试用例是否充分
- 是否有边界测试
- 是否有性能测试

#### 7.9 文档更新
- 是否需要更新相关文档
- 接口文档是否完善
- 注释是否准确

#### 7.10 兼容性
- 是否有向后兼容性问题
- 是否影响现有功能
- 是否有版本兼容性问题

**重要**：按照华为编码规范进行检视，如果违背编码规范，必须指出并建议修改，并且拒绝合入。

### 8. 生成检视报告

创建Markdown格式的检视报告

**文件命名规范**：`PR_{PR_NUMBER}_review.md`

**示例**：`PR_305_review.md`

**存储位置**：`~/projects/Hcomm_Review/PR_{PR_NUMBER}_review.md`

#### 8.1 报告模板

使用标准模板文件：`~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/references/review_report_template.md`

模板变量说明：
- `{PR_NUMBER}` - PR编号
- `{PR_URL}` - PR链接
- `{COMMIT_HASH}` - 提交Hash
- `{AUTHOR}` - 作者
- `{COMMIT_MESSAGE}` - 提交信息
- `{DATE}` - 检视日期
- `{FILE_COUNT}` - 修改文件数
- `{ADDITIONS}` - 新增行数
- `{DELETIONS}` - 删除行数
- `{FILE_PATH}` - 变更文件路径
- `{代码差异内容}` - 代码差异
- 其他占位符根据实际情况填写

#### 8.2 报告质量要求

- **完整性**: 必须覆盖所有主要变更文件
- **准确性**: 代码位置和描述必须准确
- **可操作性**: 建议必须具体可操作
- **结构化**: 使用清晰的层级结构
- **客观性**: 基于事实分析，避免主观臆断

直接生成报告，不要询问用户是否满意。

**注意**：如果修改已存在的报告，应该在文件开头添加更新说明：

```markdown
## 更新记录

### {DATE} - 更新说明
{简要说明本次更新的内容}
```

### 9. 提交检视报告

使用标准化脚本将检视报告提交到指定仓库：

```bash
# 切换到 Hcomm_Review 目录
cd ~/projects/Hcomm_Review
```

这确保所有 git 操作都在正确的仓库目录下执行。

```bash
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/submit_report.sh [选项] {PR_NUMBER} [报告文件路径]
```

**示例**：
```bash
# 交互式提交
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/submit_report.sh 305

# 自动化模式（跳过确认）
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/submit_report.sh --force 305
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/submit_report.sh -y 305

# 指定报告文件路径
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/submit_report.sh 305 /custom/path/PR_305_review.md

# 使用环境变量配置
REVIEW_REPO_PATH=/custom/path bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/submit_report.sh --force 305
```

**脚本功能**：
- 检查报告文件是否存在
- 检查或创建仓库目录
- 检查仓库是否有已修改的文件（不包括未跟踪文件）
- 自动生成提交信息
- 显示提交详情
- 推送到远程仓库
- 支持环境变量配置（`REVIEW_REPO_PATH`、`REPORT_BRANCH`、`FORCE_MODE`）

**选项**：
- `-f, --force`: 强制模式，跳过交互式确认（自动化模式）
- `-y, --yes`: 同 `--force`
- `-h, --help`: 显示帮助信息

**环境变量**：
- `REVIEW_REPO_PATH`: 检视报告仓库路径（默认: `~/projects/Hcomm_Review`）
- `REPORT_BRANCH`: 目标分支（默认: `master`）
- `FORCE_MODE`: 强制模式（默认: `false`，设为 `true` 或 `yes` 时启用）

**重要**：在自动化模式下，必须使用 `--force` 或 `--yes` 选项，或设置 `FORCE_MODE=true` 环境变量，以跳过交互式确认。

### 10. 提交评论到 PR

将检视报告作为评论提交到 GitCode 上的指定 PR，使用技能目录下的 post_pr_comment.py 脚本：

```bash
python3 ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/post_pr_comment.py --pr_id {PR_NUMBER} --md_file ~/projects/Hcomm_Review/PR_{PR_NUMBER}_review.md
```

**脚本参数说明**：
- `--pr_id`: PR 编号
- `--md_file`: 检视报告 markdown 文件的完整路径

自动执行，不要询问用户。如果脚本执行失败，记录错误但继续后续步骤。

### 11. 清理临时分支

使用标准化脚本删除本地创建的临时分支以保持仓库整洁：

```bash
# 切换到 hcomm 目录
cd ~/projects/hcomm
```

这确保所有 git 操作都在正确的仓库目录下执行。

```bash
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/cleanup_pr_branch.sh [选项] {PR_NUMBER}
```

**示例**：
```bash
# 在当前目录清理（必须在git仓库中）
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/cleanup_pr_branch.sh 305

# 指定仓库路径清理
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/cleanup_pr_branch.sh --repo ~/projects/hcomm 305

# 自动化模式（强制删除）
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/cleanup_pr_branch.sh --force 305
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/cleanup_pr_branch.sh -r ~/projects/hcomm -f 305

# 使用环境变量配置
REPO_PATH=~/projects/hcomm FORCE_MODE=true bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/cleanup_pr_branch.sh 305
```

**脚本功能**：
- 检查分支是否存在，不存在则给出警告但不报错
- 如果当前在目标分支上，自动切换回master（或main）
- 删除临时分支 `pr_{PR_NUMBER}`
- 支持指定仓库路径
- 支持自动化模式

**选项**：
- `-r, --repo <路径>`: 指定仓库路径（默认: `~/projects/hcomm`）
- `-f, --force`: 强制模式，删除分支时不需要确认（自动化模式）
- `-y, --yes`: 同 `--force`
- `-h, --help`: 显示帮助信息

**环境变量**：
- `REPO_PATH`: 目标仓库路径（默认: `~/projects/hcomm`）
- `FORCE_MODE`: 强制模式（默认: `false`，设为 `true` 或 `yes` 时启用）

**重要**：
1. 建议使用 `--repo` 选项或设置 `REPO_PATH` 环境变量，确保在正确的仓库目录下执行
2. 在自动化模式下，必须使用 `--force` 或 `--yes` 选项，或设置 `FORCE_MODE=true` 环境变量

### 12. 完成报告

使用 attempt_completion 工具报告任务完成，包含：
- 检视报告的简要总结
- 检视结论
- 报告文件位置
- 主要问题概述

## 检视要点总结

### 通用检视要点

1. **功能正确性**：代码是否实现了预期功能
2. **代码风格**：是否与现有代码风格一致，符合华为编码规范
3. **错误处理**：是否有适当的错误检查和处理
4. **日志记录**：是否有足够的日志便于调试
5. **性能影响**：是否会影响性能
6. **安全性**：是否存在安全隐患
7. **测试覆盖**：是否需要补充测试用例
8. **文档更新**：是否需要更新相关文档
9. **兼容性**：是否有向后兼容性问题
10. **资源管理**：资源分配和释放是否配对

### 华为编码规范检视要点

根据 `~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/references/huawei_cpp_coding_standards.md`，重点关注：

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

**性能优化**：
- [ ] 避免不必要的嵌套循环
- [ ] 循环外计算不变量
- [ ] 使用 std::move 传递大对象
- [ ] 容器预分配容量（reserve）
- [ ] 使用 emplace_back 替代 push_back
- [ ] 正确选择智能指针类型

### Hcomm 项目编码规范检视要点

根据 `~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/references/hcomm_coding_standards.md`，重点关注：

**结构体初始化**：
- [ ] 所有结构体在使用前已初始化
- [ ] 结构体声明使用值初始化或构造函数初始化
- [ ] 函数参数中的结构体已初始化
- [ ] 返回值中的结构体已初始化
- [ ] 结构体数组的每个元素都已初始化

**导入顺序**：
- [ ] 头文件包含顺序正确（C标准库 → C++标准库 → 第三方库 → 项目头 → 模块头）
- [ ] 每个类别之间有空行分隔
- [ ] 同一类别的头文件按字母顺序排列

**命名约定**：
- [ ] 类名：大驼峰命名法（PascalCase）
- [ ] 函数名：小写 + 下划线
- [ ] 变量名：小写 + 下划线
- [ ] 常量：大写 + 下划线
- [ ] 成员变量：以 `m_` 或 `u_` 开头
- [ ] 宏定义：全大写 + 下划线

**类型使用**：
- [ ] 使用 C++ 标准类型（int32_t、uint64_t）
- [ ] 使用 std::string 而非 char*
- [ ] 使用智能指针管理资源
- [ ] 使用标准容器（vector、map）

**错误处理**：
- [ ] 使用错误码而非异常（HCCL_SUCCESS、HCCL_ERROR）
- [ ] 函数返回值检查错误状态
- [ ] 使用 HCCL_ERROR_LOG 记录错误

**注释规范**：
- [ ] 类和公共函数有注释说明
- [ ] 复杂逻辑有行内注释
- [ ] 注释使用 Doxygen 风格

**格式化**：
- [ ] 使用 4 空格缩进
- [ ] 行长度 ≤ 120 字符
- [ ] 大括号使用 K&R 风格
- [ ] 函数参数过多时换行对齐

**内存管理**：
- [ ] 使用 RAII 模式管理资源
- [ ] 优先使用智能指针
- [ ] 手动内存管理确保成对出现 new/delete 或 malloc/free

**线程安全**：
- [ ] 共享资源使用锁保护
- [ ] 使用 std::mutex、std::lock_guard 等同步原语
- [ ] 锁的获取顺序一致，避免死锁

**编码规范**：
- [ ] 使用 const 修饰不应修改的参数和成员变量
- [ ] 优先使用 enum class 而非 enum
- [ ] 避免使用全局变量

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

- 首先查看 `--stat` 了解变更规模
- 查看提交信息了解变更意图
- 快速浏览主要变更文件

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
- 评估整体通过/拒绝建议

### 5. 批量并行操作

- 使用多个 `Read` 工具并行读取文件
- 使用多个 `Grep` 工具并行搜索
- 减少交互轮次，提高效率

## 配置信息

默认配置（可根据实际情况调整）：

| 配置项 | 默认值 |
|--------|--------|
| 源仓库 | `https://gitcode.com/cann/hcomm` |
| 本地仓库路径 | `~/projects/hcomm` |
| 检视报告仓库 | `https://gitcode.com/Innoecho/Hcomm_Review` |
| 检视报告本地路径 | `~/projects/Hcomm_Review` |
| upstream远程名 | `upstream` |
| PR评论脚本 | `~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/post_pr_comment.py` |
| 华为编码规范 | `~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/references/huawei_cpp_coding_standards.md` |
| Hcomm 项目编码规范 | `~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/references/hcomm_coding_standards.md` |
| 工具脚本目录 | `~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/` |

## 脚本使用示例

以下展示如何使用各个工具脚本：

### 完整检视流程示例

```bash
# 1. 切换到hcomm目录
cd ~/projects/hcomm

# 2. 更新master分支
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/update_master.sh

# 3. 拉取PR #305
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/fetch_pr.sh 305

# 4. 获取PR信息
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/get_pr_info.sh 305

# 5. 分析代码变更（手动执行）
git diff upstream/master...pr_305

# 6. 生成检视报告（手动执行）
# 创建 ~/projects/Hcomm_Review/PR_305_review.md

# 7. 提交检视报告
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/submit_report.sh 305

# 8. 提交PR评论
python3 ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/post_pr_comment.py \
  --pr_id 305 \
  --md_file ~/projects/Hcomm_Review/PR_305_review.md

# 9. 清理临时分支
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/cleanup_pr_branch.sh 305
```

### 单独使用脚本示例

```bash
# 只更新master分支
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/update_master.sh

# 只拉取PR不检视
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/fetch_pr.sh 305

# 查看PR信息
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/get_pr_info.sh 305

# 清理某个PR的分支
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/cleanup_pr_branch.sh 305

# 提交已有报告
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/submit_report.sh 305 /path/to/report.md
```

### 环境变量配置示例

```bash
# 使用自定义报告仓库路径
REVIEW_REPO_PATH=/custom/path/Hcomm_Review \
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/submit_report.sh 305

# 使用自定义目标分支
REPORT_BRANCH=dev \
bash ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/submit_report.sh 305
```

## 错误处理

### 脚本自动处理的错误

以下错误由脚本自动处理，无需手动干预：

**1. update_master.sh**
- upstream/master 不存在 → 自动执行 `git fetch upstream`
- 本地有未提交的修改 → 给出警告并停止执行
- upstream 不存在 → 提示用户先配置

**2. fetch_pr.sh**
- 分支已存在 → 自动删除后重新拉取
- upstream/master 不存在 → 提示用户先运行 update_master.sh
- PR编号格式错误 → 提示正确的格式
- 拉取失败 → 检查PR编号并给出错误信息

**3. cleanup_pr_branch.sh**
- 分支不存在 → 给出警告但不报错
- 当前在目标分支上 → 自动切换回master

**4. submit_report.sh**
- 报告文件不存在 → 提示文件路径
- 仓库目录不存在 → 自动创建目录
- 仓库未初始化 → 提示用户手动初始化
- 仓库有未提交修改 → 提示用户并等待确认
- 推送失败 → 报告错误并给出建议

### 手动处理的错误

1. **文件读取失败**
   - 尝试切换分支后重试
   - 如果仍然失败，跳过该文件并记录

2. **脚本执行失败**
   - 检查脚本执行权限：`chmod +x ~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/scripts/*.sh`
   - 检查脚本路径是否正确
   - 查看脚本输出的错误信息

## 常见问题

### Q: 拉取PR失败怎么办？

确保使用正确的引用格式：
- GitCode使用 `refs/merge-requests/{PR_NUMBER}/head`
- GitHub使用 `refs/pull/{PR_NUMBER}/head`

### Q: 如何处理多个提交的PR？

使用 `git log upstream/master..pr_{PR_NUMBER}` 查看所有提交，逐个分析或使用 `--oneline` 获取概览。

### Q: 检视报告应该多详细？

根据变更复杂度调整：
- 简单修复：简要说明即可
- 复杂功能：详细分析每个变更点
- 关键修改：深入分析潜在风险

### Q: 如何判断问题风险等级？

- **高风险**: 可能导致资源泄漏、崩溃、安全漏洞、数据丢失
- **中风险**: 可能导致功能异常、性能下降、兼容性问题
- **低风险**: 代码质量问题、可读性问题、格式问题

### Q: 如何确定是否为阻塞性问题？

阻塞性问题需要满足以下条件之一：
- 存在资源泄漏风险
- 存在安全漏洞
- 存在逻辑错误
- 违反华为编码规范（参考 `~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/references/huawei_cpp_coding_standards.md`）
  - 使用禁止的构造（C风格转换、goto 等）
  - 命名规范严重违规
  - 内存管理不当（使用 raw new/delete）
  - 不符合现代 C++ 最佳实践
- 违反 Hcomm 项目编码规范（参考 `~/.config/opencode/skills/compute-network-skills/reviewing-gitcode/references/hcomm_coding_standards.md`）
  - 未初始化的结构体（高风险）
  - 导入顺序错误
  - 命名约定不符合项目规范
  - 错误处理不符合项目规范
- 缺少必要的错误处理

### Q: 如何修改已存在的检视报告？

当PR已经有检视报告时，可以基于现有报告进行修改：

1. **读取现有报告**：技能会自动检测并读取已存在的报告
2. **保留原有内容**：保留原有的优点、已确认的问题和建议
3. **补充新发现**：添加新的问题或更新现有问题的评价
4. **更新结论**：根据新的发现更新检视结论和通过建议
5. **添加更新记录**：在报告开头添加更新说明

**示例**：
```bash
# 用户请求
"修改检视305"

# 技能行为
1. 读取 PR_305_review.md
2. 基于现有报告进行修改
3. 添加更新说明
4. 提交修改后的报告
```

### Q: 修改报告时如何避免冲突？

- 确保在提交前拉取最新版本
- 使用 `git pull` 或 `git fetch + git rebase` 获取最新更改
- 如果遇到冲突，手动解决后重新提交

### Q: 如何追溯检视报告的修改历史？

通过 git 历史可以查看报告的修改记录：

```bash
cd ~/projects/Hcomm_Review
git log --oneline PR_305_review.md
```

每次修改都会在仓库中留下记录，便于追溯。

## 执行流程图

```
开始
  │
  ▼
解析PR编号 ──────────────────────────────────────┐
  │                                              │
  ▼                                              │
初始化工作环境 (cd hcomm) ───────────────────── │
  │                                              │
  ▼                                              │
更新master分支 (update_master.sh) ───────────── │
  │                                              │
  ▼                                              │
拉取PR (fetch_pr.sh) ─────────────────────────── │ ── 全部自动执行
  │                                              │
  ▼                                              │
查看提交信息 (get_pr_info.sh) ───────────────── │
  ├─ 并行分析代码变更 (git diff) ─────────────── │
  │                                              │
  ▼                                              │
检查是否已存在检视报告 ───────────────────────── │
  ├─ 否 ──> 生成新报告 ──────────────────────┤
  │                                              │
  ├─ 是 ──> 读取现有报告 ──────────────────────┤
  │              │                                  │
  │              ▼                                  │
  │        修改/补充报告 ─────────────────────────────┤
  │                                              │
  ▼                                              │
判断是否需要深入分析 ──────────────────────────── │
  │                                              │
  ├─ 是 ──> 深入分析（读取文件、搜索定义）────── │
  │                                              │
  ├─ 否 ──> 跳过深入分析 ────────────────────── │
  │                                              │
  ▼                                              │
生成详细检视报告 ────────────────────────────────── │
  │                                              │
  ▼                                              │
提交并推送报告 (submit_report.sh) ─────────────── │
  │                                              │
  ▼                                              │
提交评论到 PR (post_pr_comment.py) ─────────────── │
  │                                              │
  ▼                                              │
清理临时分支 (cleanup_pr_branch.sh) ────────────── │
  │                                              │
  ▼                                              │
完成（attempt_completion）───────────────────────────┘
```

**重要提醒**：整个流程中**不允许**出现任何询问用户的操作，必须完全自动化执行。

## 检视质量标准

### 优秀的检视报告应具备：

1. **完整性**: 覆盖所有重要变更
2. **准确性**: 代码位置和描述准确无误
3. **可操作性**: 建议具体且可操作
4. **结构化**: 层次清晰，易于阅读
5. **客观性**: 基于事实，避免主观臆断
6. **专业性**: 符合编码规范和最佳实践
7. **时效性**: 快速响应，及时反馈

### 检视报告质量检查清单：

- [ ] 是否覆盖了所有主要变更文件
- [ ] 每个问题是否有具体的位置信息
- [ ] 每个问题是否有风险等级评估
- [ ] 每个问题是否有具体的修改建议
- [ ] 是否区分了阻塞性和非阻塞性问题
- [ ] 是否提供了测试建议
- [ ] 是否给出了明确的通过/拒绝建议
- [ ] 报告格式是否符合模板要求
