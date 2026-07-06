# TopoAddrInfo — 基于 virtualTopology.xml 的 RoCE IP 分配模块

## 1. 模块概述

本模块位于 `src/legacy/ascend950/framework/topo/topo_addr_info/`，负责在生成 `hccl_rootinfo.json` 时，解析 `virtualTopology.xml` 并自动为每个 NPU 分配对应的 RoCE IP。

依赖关系：

```
hccl_rootinfo.json 生成
  └─ product_card / product_pod / product_server
       └─ ProcessLayerRoce()          ← rank_info_types.c
            └─ GetRoceIpFromXml()     ← npu_nic_affinity.c  (对外接口)
                 ├─ ParseXml()         ← 内部：xml_parser.c + BuildAffinityGroups
                 ├─ RoundRobinMatch()  ← 内部：轮询亲和匹配
                 └─ HcaToIp()          ← 内部：HCA 名 → IP
```

## 2. 数据流

```
virtualTopology.xml
        │
        ▼
┌─────────────────────┐
│  ParseXmlTags()     │  xml_parser.c — 纯语法层，提取 TagEntry[]
│  逐行 fgets         │
│  识别 <tag> </>  <!-->  │
└─────────┬───────────┘
          │ TagEntry[] (标签名、属性、自闭合标记、深度)
          ▼
┌─────────────────────┐
│  BuildAffinityGroups│  npu_nic_affinity.c — 构建亲和矩阵
│  1. 枚举 NPU BDF    │
│  2. 遍历 TagEntry[] │
│     遇 <pci>/<ub> 建组 │
│     遇 <npu> 加入组  │
│     遇 <net> 加入 NIC│
└─────────┬───────────┘
          │ AffinityGroup[] (每组含 npuIds[] + nicIdx[])
          ▼
┌─────────────────────┐
│  RoundRobinMatch()  │  轮询分配：遍历 NPU → 找到最近的亲和 NIC
└─────────┬───────────┘
          │ hca 名 (如 "hrn5_0")
          ▼
┌─────────────────────┐
│  HcaToIp()          │  /sys/class/infiniband/<hca>/device/net/<eth>
│  sysfs + getifaddrs │  → getifaddrs → 匹配 eth → inet_ntop
└─────────┬───────────┘
          │ IP 字符串 (如 "10.0.0.1")
          ▼
   ProcessLayerRoce 设置 NetLayer
   → 写入 hccl_rootinfo.json
```

## 3. 关键数据结构

### TagEntry（xml_parser.h）

```c
typedef struct {
    char tagName[MAX_TAG_NAME_LEN];  // "pci"、"net"、"npu"、"ub"
    bool isSelfClose;                // 自闭合标签如 <pci busid="x"/>
    int depth;                       // 嵌套深度（0 起始）
    TagAttr attrs[MAX_ATTRS_PER_TAG]; // 属性数组
    int attrCount;                    // 实际属性个数
} TagEntry;
```

### AffinityGroup（npu_nic_affinity.c）

```c
typedef struct {
    int npuIds[MAX_NPU_COUNT];       // 该组中的 NPU phyId 列表
    unsigned int npuCnt;              // 实际 NPU 个数
    unsigned int nicIdx[MAX_HCA_COUNT]; // NIC 在 nicNames[] 中的索引
    unsigned int nicCnt;              // 实际 NIC 个数
} AffinityGroup;

typedef struct {
    char nicNames[MAX_HCA_COUNT][MAX_NAME_LEN];  // 全局 NIC 名表
    unsigned int nicCount;
    AffinityGroup groups[MAX_GROUP_CNT];
    unsigned int groupCount;
} XmlInfo;
```

## 4. XML 解析器设计（xml_parser.c）

### 设计原则

- **纯语法层**：不包含任何业务语义，只做标签提取
- **单次遍历**：逐行读取，不构建 DOM 树
- **有损解析**：仅提取调用方关心的字段（标签名、属性、自闭合、深度）

### 已知限制（与 libxml2/RapidXML 对照）

| 场景 | 成熟库 | 当前解析器 | 对本项目影响 |
|------|--------|-----------|-------------|
| CDATA section | 完整支持 | ❌ 解析为无效标签 | 无 — virtualTopology.xml 不含 CDATA |
| Entity ref (`&amp;`...) | 解码 | ❌ 按字面量存储 | 无 — XML 中不含实体引用 |
| 单引号属性值 | 支持 | ❌ 跳过该属性 | 低 — 硬件生成的 XML 用双引号 |
| Tab 分隔属性 | 支持 | ❌ Tab 被吞入上一个属性名 | 低 — 生成工具使用空格 |
| UTF-8 BOM | 自动跳过 | ❌ BOM 导致首行被跳过 | 低 — 可要求 topologyd 不写 BOM |
| 标签间文本内容 | 正确处理 | ⚠️ 同一行文本后闭合标签被跳过 | 低 — XML 无标签间文本 |
| 属性值周围空格 (`name = "val"`) | 支持 | ⚠️ 属性名尾部残留空格 | 低 — 生成工具不用此格式 |
| XML 声明 (`<?xml?>`) | 跳过 | ⚠️ 解析为 `?xml` 标签但不匹配 handler | 无害 |
| `<!DOCTYPE>` | 验证 | ⚠️ 解析为 `!DOCTYPE` 标签但不匹配 handler | 无害 |

## 5. 亲和分组算法

### PCIE 分组

```
<system>
  <cpu numaid="0">
    <pci busid="0000:01:00.0">           ← 这是 Bridge（深度 d）
      <nic><net name="hrn5_0"/></nic>    ← 该组 NIC
      <pci busid="0000:03:00.0"/>        ← NPU（自闭合 + 匹配 BDF）
      <pci busid="0000:04:00.0"/>
    </pci>
  </cpu>
</system>
```

规则：
- 遇到非自闭合 `<pci>` → **建组**（若不在组内）→ 深度为其嵌套深度
- 遇到同层或更浅的同名标签 → **结束当前组**
- 自闭合 `<pci busid="..."/>` → 通过在 NPU BDF 表中查找 busid 匹配，加入当前组
- `<net>` 的 name 属性加入当前组的 NIC 列表

### UB 分组

```
<ub>                                    ← 建组
  <nic><net name="hrn5_0"/></nic>      ← 该组 NIC
  <npu chipphyid="0"/>                 ← 该组 NPU
  <npu chipphyid="1"/>
</ub>
```

规则与 PCIE 类似，但 NPU 通过 chipphyid 属性直接匹配，无需 BDF 查询。

## 6. 轮询匹配算法

```c
assignment[NPU_0..NPU_N] = {0};
cur = 0;
for each NPU id:
    for j = cur to cur + nicCount - 1:
        nicIdx = j % nicCount
        if IsNicAffined(npuId, nicIdx):
            assignment[npuId] = nicNames[nicIdx]
            cur = (j + 1) % nicCount   // 不重复分配同一 NIC
            break
```

特性：
- **亲和偏好**：NPU 优先匹配与自己同组的 NIC
- **负载分散**：通过 `cur` 指针循环偏移，避免所有 NPU 都分配到第一个 NIC
- **未匹配兜底**：如果没有 NIC 亲和该 NPU，`assignment[npuId]` 保持空串，函数返回 -1

## 7. 模块配置

- `XML_PATH`：`/var/run/ascend-topologyd/virtualTopology.xml`（测试时通过 `-DXML_PATH` 覆盖）
- `HCA_NET_PATH_TEMPLATE`：`/sys/class/infiniband/%s/device/net`（测试时通过 `-DHCA_NET_PATH_TEMPLATE` 覆盖）

## 8. 测试用例设计

### 8.1 测试策略

- Mock 层：`__wrap_getifaddrs` 拦截网络接口查询 + `MOCKER` 框架拦截 HAL 调用
- 文件系统：通过 `target_compile_definitions` 将 XML/HCA 路径指向 `/tmp/`
- 独立清理：每个用例的 `SetUp`/`TearDown` 确保临时文件不污染

### 8.2 用例覆盖矩阵

| 类别 | 用例 | 验证点 | 覆盖场景 |
|------|------|--------|---------|
| PCIE | `PCIE_1Bridge_1Nic_2Npu` | RoCE IP 正确 | 单 Bridge 下 2 NPU 共享 1 NIC |
| PCIE | `PCIE_MultiBridge_4Group` | 多组多 CPU | 双 CPU 各含多 Bridge，16 NPU、4 组 |
| PCIE | `PCIE_NpuNonSelfClose` | `<pci>...</pci>` | NPU 非自闭合写法 |
| PCIE | `PCIE_NestedDepth` | 嵌套层级 | Bridge 下再套 Bridge，只在最顶层建组 |
| PCIE | `PCIE_EmptyBridge` | 返回 -1 | Bridge 不含 NIC |
| UB | `UB_1Group` | RoCE IP 正确 | 单 UB 单 NIC 双 NPU |
| UB | `UB_2Group` | 多组分配 | 双 UB、4 NPU、组间隔离 |
| UB | `UB_NpuNonSelfClose` | `<npu>...</npu>` | NPU 非自闭合 |
| UB | `UB_NicInSubUb` | 不误建组 | NIC 在子 UB 内，不单独建组 |
| 异常 | `Error_FileNotFound` | 返回 -1 | XML 文件不存在 |
| 异常 | `Error_EmptyFile` | 返回 -1 | 文件内容为空 |
| 异常 | `Error_NoNic` | 返回 -1 | 无 NIC 标签 |
| 异常 | `Error_WithComments` | 忽略注释 | `<!-- -->` 不影响解析 |
| 异常 | `MultiTagSameLine` | 多标签同行 | `<nic><net/></nic>` 在一行 |
| 容错 | `Malformed_ExtraCloseTag` | 不崩溃 | 多余 `</pci>` 无对应开标签 |
| 容错 | `Malformed_UnknownTag` | 跳过 | `<foo bar="x"/>` 不干扰后续标签 |
| 容错 | `Malformed_AttrNoQuote` | 跳过该属性 | `busid=0000:03:00.0` 无引号 |
| 容错 | `Malformed_AttrNoValue` | 跳过该属性 | `busid` 无等号无值 |
| 容错 | `Malformed_IncompleteTag` | 返回 -1 | `<net name="hrn5_0"` 缺 `>` |
| 容错 | `Malformed_EmptyTag` | 跳过 | `<>` 或 `</>` |
| 边界 | `NullParams` | 返回 -1 | `ip=NULL`、`npuId<0` |
| RoCE | `ProcessLayerRoce_Success` | 字段校验 | level=3, type=CLOS, plane_id=plane0, port=d2h |
| RoCE | `ProcessLayerRoce_FileNotFound` | 返回 -1 | 无 XML 文件时调用 |
