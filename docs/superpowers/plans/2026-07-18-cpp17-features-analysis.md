# C++17 新增特性分析文档 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 生成一份覆盖 C++17 核心常用特性的中文分析文档（md + html 双版本），每个特性按「语法 / 使用场景 / 注意事项」三段式展开，并结合 HCOMM 通信库给出可应用点。

**Architecture:** 单一 markdown 主文档（`.opencode/cpp17-features-analysis.md`）+ 参数化 `build_html.py` 转换得到同目录 html。文档按「语言特性 / 标准库特性 / HCOMM 迁移建议」三大块组织，与已有 `cpp-concurrency-analysis.md` 风格一致（侧边栏 TOC、暗色主题、代码高亮）。

**Tech Stack:** Markdown（python-markdown 3.10.2 已安装）、Python 3、Mermaid CDN（html 渲染用）。

**输出产物：**
1. `.opencode/cpp17-features-analysis.md` — 主文档（预计 800-1200 行）
2. `.opencode/cpp17-features-analysis.html` — HTML 版本
3. `.opencode/build_html.py` — 参数化改造（保持向后兼容）

**写作约定（所有特性章节统一）：**
- 每个特性使用 `### N.x <特性名>` 标题
- 三段式子标题：`**语法**` / `**使用场景**` / `**注意事项**`（用加粗而非 h4，避免 TOC 噪音）
- 每个特性至少 1 个可编译 cpp 代码示例（` ```cpp ` 代码块）
- HCOMM 结合点：在「使用场景」段末尾加一行 `> HCOMM 应用：...` 或在场景列表中显式列出
- 章节末尾用 `---` 分隔

**自检命令（每个 Task 末尾运行）：**
- `python3 -c "import markdown; markdown.markdown(open('<md>').read())"` — md 可解析
- `rg -c '^### ' <md>` — 章节数符合预期
- `rg -c '^```cpp' <md>` 与 `rg -c '^```$' <md>` — 代码块开闭配对（闭合计数应为开放计数 2 倍 + 其他）

---

## Task 1: 创建文档骨架

**Files:**
- Create: `.opencode/cpp17-features-analysis.md`

- [ ] **Step 1: 写入文档骨架**

创建 `.opencode/cpp17-features-analysis.md`，内容如下：

```markdown
# C++17 新增特性深度分析

> 本文档系统化梳理 C++17 核心新增特性，每个特性统一按「语法 → 使用场景 → 注意事项」三段式展开，并结合 HCOMM 通信库（C++14，HCCL 通信基础库）的实际场景给出可应用点。适用于 HCOMM 团队评估 C++17 升级、代码评审识别可改进写法、以及成员学习参考。

> **版本说明**：HCOMM 当前基线为 C++14（见 `AGENTS.md` 第 5 节）。本文档标注的「HCOMM 应用」指「若升级到 C++17 后可应用」，并非当前已落地写法。

---

## 目录

- [一、语言特性](#一语言特性)
  - [1.1 结构化绑定](#11-结构化绑定)
  - [1.2 if constexpr](#12-if-constexpr)
  - [1.3 if/switch 语句初始化器](#13-ifswitch-语句初始化器)
  - [1.4 类模板参数推导 CTAD](#14-类模板参数推导-ctad)
  - [1.5 折叠表达式](#15-折叠表达式)
  - [1.6 内联变量](#16-内联变量)
  - [1.7 嵌套命名空间简写](#17-嵌套命名空间简写)
  - [1.8 新增属性](#18-新增属性)
- [二、标准库特性](#二标准库特性)
  - [2.1 std::optional](#21-stdoptional)
  - [2.2 std::variant](#22-stdvariant)
  - [2.3 std::any](#23-stdany)
  - [2.4 std::string_view](#24-stdstring_view)
  - [2.5 std::filesystem](#25-stdfilesystem)
  - [2.6 并行 STL 算法](#26-并行-stl-算法)
  - [2.7 std::scoped_lock 与 std::shared_mutex](#27-stdscoped_lock-与-stdshared_mutex)
  - [2.8 std::byte](#28-stdbyte)
  - [2.9 std::invoke / std::apply / std::make_from_tuple](#29-stdinvoke--stdapply--stdmake_from_tuple)
- [三、HCOMM 迁移建议汇总](#三hcomm-迁移建议汇总)

---

## 一、语言特性

<!-- 占位：1.1 - 1.8 在后续 Task 填充 -->

---

## 二、标准库特性

<!-- 占位：2.1 - 2.9 在后续 Task 填充 -->

---

## 三、HCOMM 迁移建议汇总

<!-- 占位：在 Task 6 填充 -->

---

## 参考标准

- ISO/IEC 14882:2017（C++17）
- cppreference: https://en.cppreference.com/w/cpp/17
- HCOMM `AGENTS.md` 第 5 节（编码规范，C++14 基线）

---

*本文档适用于 HCOMM 通信库 C++17 升级评估与代码评审参考。*
```

- [ ] **Step 2: 验证 md 可解析**

Run:
```bash
python3 -c "import markdown; markdown.markdown(open('.opencode/cpp17-features-analysis.md').read()); print('OK')"
```
Expected: 输出 `OK`，无异常。

- [ ] **Step 3: 提交骨架**

```bash
git add .opencode/cpp17-features-analysis.md
git commit -m "docs: 添加 C++17 特性分析文档骨架"
```

---

## Task 2: 语言特性 1.1 - 1.4

**Files:**
- Modify: `.opencode/cpp17-features-analysis.md`（替换「一、语言特性」下占位注释为 1.1-1.4 四个特性章节）

**写作要点：**
- 1.1 结构化绑定：覆盖 `auto [a,b] = pair/tuple/array/struct`；HCOMM 应用：解析 `std::map` insert 返回的 `pair<iter, bool>`、遍历 `unordered_map`。
- 1.2 if constexpr：覆盖模板中按条件编译分支；HCOMM 应用：模板通信原语按数据类型走不同代码路径，避免 SFINAE 套娃。
- 1.3 if/switch 初始化器：覆盖 `if (auto x = f(); x > 0)`；HCOMM 应用：锁作用域内条件判断、缩小变量作用域。
- 1.4 CTAD：覆盖 `std::pair p{1, 2.0}` 推导；HCOMM 应用：`std::lock_guard` 不写模板参数、`std::pair`/`std::tuple` 简化。

- [ ] **Step 1: 用 Edit 工具替换「一、语言特性」下占位注释**

将：
```markdown
## 一、语言特性

<!-- 占位：1.1 - 1.8 在后续 Task 填充 -->
```
替换为 1.1、1.2、1.3、1.4 四个完整章节（每个章节严格三段式 + 代码示例 + HCOMM 应用行）。章节间用 `---` 分隔。1.4 末尾保留一行 `<!-- 占位：1.5 - 1.8 在后续 Task 填充 -->`。

每个章节模板（以 1.1 为例）：
````markdown
### 1.1 结构化绑定

**语法**

[语法说明 + 表格（如适用）]

```cpp
[可编译示例]
```

**使用场景**

- 场景 1
- 场景 2
- HCOMM 应用：[具体可应用点]

**注意事项**

- 注意 1
- 注意 2

---
````

- [ ] **Step 2: 验证段数与代码块配对**

Run:
```bash
rg -c '^### 1\.' .opencode/cpp17-features-analysis.md
rg -c '^```cpp' .opencode/cpp17-features-analysis.md
rg -c '^```$' .opencode/cpp17-features-analysis.md
```
Expected: 第一条至少 `4`；后两条闭合计数应为开合计数的 2 倍（每个 cpp 块有一开一闭）。

- [ ] **Step 3: 验证 md 可解析**

Run:
```bash
python3 -c "import markdown; markdown.markdown(open('.opencode/cpp17-features-analysis.md').read()); print('OK')"
```
Expected: `OK`

- [ ] **Step 4: 提交**

```bash
git add .opencode/cpp17-features-analysis.md
git commit -m "docs: 完成 C++17 语言特性 1.1-1.4（结构化绑定/if constexpr/if-init/CTAD）"
```

---

## Task 3: 语言特性 1.5 - 1.8

**Files:**
- Modify: `.opencode/cpp17-features-analysis.md`

**写作要点：**
- 1.5 折叠表达式：覆盖一元/二元折叠、左右折叠；HCOMM 应用：模板通信原语展开可变参数 rank 列表、`std::lock` 多锁。
- 1.6 内联变量：覆盖 `inline static` 解决头文件全局变量 ODR；HCOMM 应用：头文件中的常量、单例。
- 1.7 嵌套命名空间简写：覆盖 `namespace A::B::C`；HCOMM 应用：`hcomm::coll::v1` 之类层级命名空间。
- 1.8 新增属性：覆盖 `[[nodiscard]]` `[[maybe_unused]]` `[[fallthrough]]`；HCOMM 应用：`[[nodiscard]]` 标注返回值不可忽略的通信原语。

- [ ] **Step 1: 替换占位注释为 1.5-1.8 四个章节**

将：
```markdown
<!-- 占位：1.5 - 1.8 在后续 Task 填充 -->
```
替换为 1.5、1.6、1.7、1.8 四个完整章节，每节严格三段式 + 代码示例 + HCOMM 应用。1.8 末尾不再保留占位注释。

- [ ] **Step 2: 验证段数与代码块配对**

Run:
```bash
rg -c '^### 1\.' .opencode/cpp17-features-analysis.md
rg -c '^```cpp' .opencode/cpp17-features-analysis.md
```
Expected: `### 1.` 至少 `8`；cpp 块至少 `8`。

- [ ] **Step 3: 验证 md 可解析**

Run:
```bash
python3 -c "import markdown; markdown.markdown(open('.opencode/cpp17-features-analysis.md').read()); print('OK')"
```
Expected: `OK`

- [ ] **Step 4: 提交**

```bash
git add .opencode/cpp17-features-analysis.md
git commit -m "docs: 完成 C++17 语言特性 1.5-1.8（折叠表达式/内联变量/嵌套命名空间/属性）"
```

---

## Task 4: 标准库特性 2.1 - 2.5

**Files:**
- Modify: `.opencode/cpp17-features-analysis.md`

**写作要点：**
- 2.1 std::optional：覆盖 `optional<T>`、`value_or`、`has_value`；HCOMM 应用：返回可能失败的查询（拓扑查询、资源获取）。
- 2.2 std::variant：覆盖类型安全联合、`visit`、`get_if`；HCOMM 应用：通信算子参数变体、状态机。
- 2.3 std::any：覆盖类型擦除容器；HCOMM 应用：配置传递（注意性能，热路径慎用）。
- 2.4 std::string_view：覆盖非拥有字符串视图、生命周期陷阱；HCOMM 应用：日志、接口入参替换 `const std::string&`。
- 2.5 std::filesystem：覆盖路径操作、目录遍历、文件状态；HCOMM 应用：ranktable 文件加载、配置文件查找。

- [ ] **Step 1: 替换「二、标准库特性」下占位为 2.1-2.5 五个章节**

将：
```markdown
## 二、标准库特性

<!-- 占位：2.1 - 2.9 在后续 Task 填充 -->
```
替换为：
```markdown
## 二、标准库特性

[2.1 - 2.5 五个完整章节]

<!-- 占位：2.6 - 2.9 在后续 Task 填充 -->
```

- [ ] **Step 2: 验证段数与代码块配对**

Run:
```bash
rg -c '^### 2\.' .opencode/cpp17-features-analysis.md
rg -c '^```cpp' .opencode/cpp17-features-analysis.md
```
Expected: `### 2.` 至少 `5`；cpp 块累计至少 `13`。

- [ ] **Step 3: 验证 md 可解析**

Run:
```bash
python3 -c "import markdown; markdown.markdown(open('.opencode/cpp17-features-analysis.md').read()); print('OK')"
```
Expected: `OK`

- [ ] **Step 4: 提交**

```bash
git add .opencode/cpp17-features-analysis.md
git commit -m "docs: 完成 C++17 标准库特性 2.1-2.5（optional/variant/any/string_view/filesystem）"
```

---

## Task 5: 标准库特性 2.6 - 2.9

**Files:**
- Modify: `.opencode/cpp17-features-analysis.md`

**写作要点：**
- 2.6 并行 STL 算法：覆盖 `std::execution::seq/par/par_unseq`；HCOMM 应用：数据面批量数据处理（注意 NPU/Host 数据位置）。
- 2.7 std::scoped_lock 与 std::shared_mutex：覆盖多锁防死锁、读写锁；HCOMM 应用：多通信域资源管理、拓扑缓存读写分离。可引用 `.opencode/cpp-concurrency-analysis.md` 第 1 章。
- 2.8 std::byte：覆盖类型安全字节；HCOMM 应用：设备内存拷贝、协议字节流。
- 2.9 std::invoke / std::apply / std::make_from_tuple：覆盖统一调用、tuple 解包；HCOMM 应用：回调统一封装、参数转发。

- [ ] **Step 1: 替换占位为 2.6-2.9 四个章节**

将：
```markdown
<!-- 占位：2.6 - 2.9 在后续 Task 填充 -->
```
替换为 2.6、2.7、2.8、2.9 四个完整章节。2.9 末尾不再保留占位注释。

- [ ] **Step 2: 验证段数与代码块配对**

Run:
```bash
rg -c '^### [12]\.' .opencode/cpp17-features-analysis.md
rg -c '^```cpp' .opencode/cpp17-features-analysis.md
```
Expected: `### [12].` 至少 `17`；cpp 块至少 `17`。

- [ ] **Step 3: 验证 md 可解析**

Run:
```bash
python3 -c "import markdown; markdown.markdown(open('.opencode/cpp17-features-analysis.md').read()); print('OK')"
```
Expected: `OK`

- [ ] **Step 4: 提交**

```bash
git add .opencode/cpp17-features-analysis.md
git commit -m "docs: 完成 C++17 标准库特性 2.6-2.9（并行算法/scoped_lock/byte/invoke）"
```

---

## Task 6: HCOMM 迁移建议汇总

**Files:**
- Modify: `.opencode/cpp17-features-analysis.md`

**写作要点：**
- 一张汇总表：列「特性 / HCOMM 场景 / 收益 / 风险 / 优先级」
- 一段「升级路径建议」：CMakeLists.txt 改 `CMAKE_CXX_STANDARD 17`、静态检查兼容性、灰度策略
- 一段「不建议立即采用的特性」：如并行算法（NPU 数据位置问题）、std::any（热路径性能）

- [ ] **Step 1: 替换「三、HCOMM 迁移建议汇总」下占位**

将：
```markdown
## 三、HCOMM 迁移建议汇总

<!-- 占位：在 Task 6 填充 -->
```
替换为完整的第三章内容，包含：
1. 汇总表（17 行，每行对应一个特性）
2. 升级路径建议（CMake、CI、灰度）
3. 不建议立即采用的特性清单
4. 风险评估清单

- [ ] **Step 2: 验证表头与章节**

Run:
```bash
rg -n '^## 三' .opencode/cpp17-features-analysis.md
rg -n '^\| .*\| .*' .opencode/cpp17-features-analysis.md | wc -l
```
Expected: 第一条命中「## 三、HCOMM 迁移建议汇总」；表格行数至少 `18`（1 表头 + 1 分隔 + 17 数据行）。

- [ ] **Step 3: 验证 md 可解析**

Run:
```bash
python3 -c "import markdown; markdown.markdown(open('.opencode/cpp17-features-analysis.md').read()); print('OK')"
```
Expected: `OK`

- [ ] **Step 4: 提交**

```bash
git add .opencode/cpp17-features-analysis.md
git commit -m "docs: 完成 C++17 HCOMM 迁移建议汇总章节"
```

---

## Task 7: 参数化 build_html.py

**Files:**
- Modify: `.opencode/build_html.py:15-17`（MD_PATH/HTML_PATH）与主入口

**目标：** 把硬编码的 `MD_PATH = ROOT / "cpp-concurrency-analysis.md"` 改为命令行参数，保持向后兼容（无参数时默认转换 cpp-concurrency-analysis，行为不变）。FIGURES 字典保持原样（仅对 cpp-concurrency 文档生效），其他文档通过占位符 `<!-- FIG:xxx -->` 注入时若无对应 key 则跳过。

- [ ] **Step 1: 读取 build_html.py 主入口部分确认改造点**

Run:
```bash
rg -n 'MD_PATH|HTML_PATH|FIGURES\[|def main|if __name__|argparse|sys\.argv' .opencode/build_html.py
```
Expected: 显示 MD_PATH/HTML_PATH 定义行号、主入口位置。读取对应行确认结构。

- [ ] **Step 2: 改造 build_html.py 顶部路径定义**

将：
```python
ROOT = Path(__file__).parent
MD_PATH = ROOT / "cpp-concurrency-analysis.md"
HTML_PATH = ROOT / "cpp-concurrency-analysis.html"
```
替换为：
```python
ROOT = Path(__file__).parent
DEFAULT_MD = ROOT / "cpp-concurrency-analysis.md"
DEFAULT_HTML = ROOT / "cpp-concurrency-analysis.html"
```

- [ ] **Step 3: 在 build_html.py 末尾添加参数解析与 main 函数**

在文件末尾（`if __name__ == "__main__":` 之前）插入：
```python
def parse_args(argv):
    """解析命令行参数。无参数时使用默认（cpp-concurrency-analysis）。

    用法：
        python3 build_html.py                          # 转换默认文档
        python3 build_html.py <input.md>               # 转换指定 md，输出同目录 .html
        python3 build_html.py <input.md> <output.html> # 指定输入与输出
    """
    if len(argv) == 1:
        return DEFAULT_MD, DEFAULT_HTML
    if len(argv) == 2:
        md_path = Path(argv[1])
        html_path = md_path.with_suffix(".html")
        return md_path, html_path
    if len(argv) >= 3:
        return Path(argv[1]), Path(argv[2])
    return DEFAULT_MD, DEFAULT_HTML
```

将原 `if __name__ == "__main__":` 块改为：
```python
if __name__ == "__main__":
    md_path, html_path = parse_args(sys.argv)
    # 后续代码把原硬编码 MD_PATH/HTML_PATH 替换为 md_path/html_path
    ...
```

注：原主流程代码中所有引用 `MD_PATH`/`HTML_PATH` 的位置都改为引用 `md_path`/`html_path`。

- [ ] **Step 4: 验证向后兼容（默认仍转换 cpp-concurrency）**

Run:
```bash
python3 .opencode/build_html.py
ls -la .opencode/cpp-concurrency-analysis.html
```
Expected: html 文件被重新生成，时间戳更新；无异常。

- [ ] **Step 5: 验证新参数路径（用 cpp17 文档，即使内容还不完整也可转换）**

Run:
```bash
python3 .opencode/build_html.py .opencode/cpp17-features-analysis.md
ls -la .opencode/cpp17-features-analysis.html
```
Expected: 生成 `.opencode/cpp17-features-analysis.html`，无异常。

- [ ] **Step 6: 提交**

```bash
git add .opencode/build_html.py
git commit -m "refactor: 参数化 build_html.py 支持任意 md 转换"
```

---

## Task 8: 生成最终 HTML 版本

**Files:**
- Create: `.opencode/cpp17-features-analysis.html`

- [ ] **Step 1: 重新生成 HTML（基于完整 md）**

Run:
```bash
python3 .opencode/build_html.py .opencode/cpp17-features-analysis.md
```
Expected: 控制台无异常，生成 html 文件。

- [ ] **Step 2: 验证 HTML 结构**

Run:
```bash
rg -c '<h2|<h3|<nav class="toc-nav"' .opencode/cpp17-features-analysis.html
rg -c 'id="' .opencode/cpp17-features-analysis.html
```
Expected: `<h2`/`<h3` 总数至少 `20`（一/二/三 三个 h2 + 17 个 h3 特性）；`id=` 锚点数至少 `20`。

- [ ] **Step 3: 抽查 HTML 可打开（head 与 body 闭合）**

Run:
```bash
rg -c '<!DOCTYPE html>|</html>|<div class="sidebar"|<div class="content-inner"' .opencode/cpp17-features-analysis.html
```
Expected: 四个计数均 `>= 1`。

- [ ] **Step 4: 提交**

```bash
git add .opencode/cpp17-features-analysis.html
git commit -m "docs: 生成 C++17 特性分析 HTML 版本"
```

---

## Task 9: 最终自检

**Files:**
- Verify: `.opencode/cpp17-features-analysis.md`、`.opencode/cpp17-features-analysis.html`、`.opencode/build_html.py`

- [ ] **Step 1: 章节计数核对（应为 17 个特性章节 + 3 个一级章节）**

Run:
```bash
rg -c '^### ' .opencode/cpp17-features-analysis.md
rg -c '^## ' .opencode/cpp17-features-analysis.md
```
Expected: `### ` = `17`；`## ` = `5`（一/二/三 + 目录 + 参考标准）。

- [ ] **Step 2: 三段式覆盖核对（每个特性章节都含三段关键词）**

Run:
```bash
rg -c '\*\*语法\*\*' .opencode/cpp17-features-analysis.md
rg -c '\*\*使用场景\*\*' .opencode/cpp17-features-analysis.md
rg -c '\*\*注意事项\*\*' .opencode/cpp17-features-analysis.md
```
Expected: 三个计数均 `>= 17`。

- [ ] **Step 3: HCOMM 应用行核对**

Run:
```bash
rg -c 'HCOMM 应用' .opencode/cpp17-features-analysis.md
```
Expected: `>= 17`（每个特性至少一处 HCOMM 应用）。

- [ ] **Step 4: 代码块配对核对**

Run:
```bash
echo "open: $(rg -c '^```cpp' .opencode/cpp17-features-analysis.md)"
echo "close: $(rg -c '^```$' .opencode/cpp17-features-analysis.md)"
```
Expected: `close >= open`（可能有其他语言代码块，但 cpp 开块必须有对应闭合）。

- [ ] **Step 5: 最终 md 解析核对**

Run:
```bash
python3 -c "
import markdown
md = open('.opencode/cpp17-features-analysis.md').read()
html = markdown.markdown(md, extensions=['tables', 'fenced_code'])
print('parsed OK, html length:', len(html))
"
```
Expected: 输出 `parsed OK, html length: <某数值>`，无异常。

- [ ] **Step 6: 三个产物清单核对**

Run:
```bash
ls -la .opencode/cpp17-features-analysis.md .opencode/cpp17-features-analysis.html .opencode/build_html.py
```
Expected: 三个文件都存在，md 与 html 大小 > 0。

- [ ] **Step 7: 若全部通过，输出完成报告**

无需提交，仅向用户汇报：
- 文档路径与行数
- 覆盖特性数
- HTML 路径
- 自检结果

---

## 验收标准

1. `.opencode/cpp17-features-analysis.md` 存在，包含 17 个特性章节，每节三段式齐全
2. 每个特性至少 1 个 cpp 代码示例
3. 每个特性至少 1 处 HCOMM 应用说明
4. 第三章含汇总表 + 升级路径 + 风险评估
5. `.opencode/cpp17-features-analysis.html` 可生成、结构完整
6. `build_html.py` 参数化后向后兼容（默认仍转换 cpp-concurrency-analysis）
7. 所有自检命令通过
