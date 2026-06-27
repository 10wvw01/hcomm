# HCOMM 编码规范

本文件汇总 HCOMM 仓内代码需遵循的编码规范，供开发者与 AI 编程工具参考。权威风格配置以仓库根目录 `.clang-format` 为准，社区通用规范以 [CANN 社区编码规范](https://gitcode.com/cann/community/tree/master/contributor/coding-standards) 为准。

## 1. 命名约定

| 类别 | 约定 | 示例 |
|------|------|------|
| 类 / 结构体 | PascalCase | `EidInfoMgr`、`TpInfo`、`HccpTlvHdcMgr` |
| 函数 / 方法 | PascalCase | `GetEidInfos`、`Init`、`Describe` |
| 成员变量 | 小驼峰 + 后缀下划线 | `devPhyId_`、`initFlag_`、`tlvHandle_`、`ctpInfoMap_` |
| 常量（`const`/`constexpr`） | 全大写 + 下划线 | `MSG_TAG_SIZE_BYTE`、`MAX_KERNEL_FUNC_NAME_LEN`、`LOOP_JETTY_PROTOCOL` |
| 宏 / `#define` | 全大写 + 下划线 | `EID_INFO_MGR_H`、`HCCLV2_ENUM_FACTORY_H` |
| 头文件保护宏 | 全大写 + 下划线 | 与文件路径对应，如 `HCCP_TLV_HDC_MGR_H` |

> 成员变量用小驼峰加末尾下划线（`camelCase_`），便于与局部变量/参数区分；不要使用 `snake_case_` 或 `kPascalCase`。

## 2. 代码风格（`.clang-format`）

关键配置（详见根目录 `.clang-format`）：

- **缩进**：4 空格，`UseTab: Never`
- **列宽**：`ColumnLimit: 120`
- **大括号**：K&R 风格，函数体大括号换行（`AfterFunction: true`），控制语句大括号不换行（`AfterControlStatement: Never`）
- **指针对齐**：右对齐（`PointerAlignment: Right`，`int *p`）
- **include 排序**：`SortIncludes: false`（不自动排序，按分组手工维护）
- **空行**：块首不留空行（`KeepEmptyLinesAtTheStartOfBlocks: false`），最多保留 1 个连续空行
- **C++ 标准**：`Standard: Latest`，工程默认 C++14

## 3. include 顺序与分组

`.clang-format` 的 `IncludeCategories` 定义三组优先级（不自动排序，需手工按组排列）：

1. 优先级 3：系统/第三方头文件，`<...>`
2. 优先级 2：`"hccl..."` 开头的头文件
3. 优先级 1：其余 `"..."` 头文件

组间用空行分隔，组内按上述优先级排列。

## 4. 许可头与合规

- 所有新增源文件（`.h`/`.cc`/`.cpp` 等）须带 **CANN-2.0** 许可头，格式参考 `OAT.xml` 与现有源文件头部。
- 第三方依赖更新须同步 `Third_Party_Open_Source_Software_List.yaml` 与 `Third_Party_Open_Source_Software_Notice`。
- 合规扫描由 `OAT.xml` 配置，pre-commit 钩子调用 `scripts/oat_check.sh` 执行。

## 5. pre-commit

提交前执行 pre-commit 钩子（配置见 `.pre-commit-config.yaml`）：

- `clang-format v16.0.0`：对 C/C++ 文件格式化
- OAT 合规检查：`scripts/oat_check.sh`

安装与使用见 [`pre-commit-guide.md`](./pre-commit-guide.md)。

## 6. 相关文档

- [CANN 社区编码规范](https://gitcode.com/cann/community/tree/master/contributor/coding-standards)（社区通用规范，权威）
- [pre-commit 使用指导](./pre-commit-guide.md)
- [源码构建](./build.md)
- [软件架构简介](../architecture/architecture-brief.md)（分层与架构约束）
