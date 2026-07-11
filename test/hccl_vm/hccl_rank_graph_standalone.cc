/**
 * hccl_rank_graph_standalone.cc
 *
 * 独立打桩实现(不依赖 hcomm 仓 / CANN 头文件),数据源: ranktable.json (v2.0)
 *   rank_list[] -> level_list[] -> net_layer
 *
 * 导出的 C 接口:
 *   - HcclCommInitClusterInfo : 解析 ranktable, 创建携带 rank_id 的 HcclComm 句柄
 *   - HcclCommDestroy         : 销毁句柄
 *   - HcclGetRankId           : 从句柄取当前 rank_id
 *   - HcclGetRankSize         : 从句柄取 rank 总数
 *   - HcclRankGraphGetLayers  : 查询包含当前 rank 的拓扑层级编号列表与数量(主接口)
 *
 * 编译(无任何外部依赖):
 *   g++ -std=c++17 -O2 -fPIC -shared hccl_rank_graph_standalone.cc -o libhccl_rank_graph_stub.so
 *   g++ -std=c++17 -O2 -fPIC -c hccl_rank_graph_standalone.cc -o hccl_rank_graph_stub.o
 */

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <new>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// 类型定义: 若编译单元已包含 CANN 的 hccl_types.h(其 include guard 为 HCCL_TYPES_H_),
// 则跳过以下定义, 直接复用 CANN 的 HcclResult / HcclComm, 避免重复定义。
// 否则使用本文件自带的最小化定义(ABI 与 CANN 一致: enum 底层 int, void* 句柄)。
// ---------------------------------------------------------------------------
#ifndef HCCL_TYPES_H_
typedef enum {
    HCCL_SUCCESS = 0,
    HCCL_E_PARA = 1,
    HCCL_E_PTR = 2,
    HCCL_E_MEMORY = 3,
    HCCL_E_INTERNAL = 4,
    HCCL_E_NOT_FOUND = 6,
    HCCL_E_OPEN_FILE_FAILURE = 10
} HcclResult;

typedef void *HcclComm;
#endif // HCCL_TYPES_H_

// ---------------------------------------------------------------------------
// 极简 JSON 解析器(零外部依赖): 仅需 object/array/string/number
// ---------------------------------------------------------------------------
struct JsonVal {
    enum TypeT { Null, Bool, Num, Str, Arr, Obj } type{Null};
    bool bval{false};
    double num{0.0};
    std::string str;
    std::vector<JsonVal> arr;
    std::map<std::string, JsonVal> obj;
};

struct JsonParser {
    const std::string &src;
    size_t i{0};
    explicit JsonParser(const std::string &s) : src(s) {}

    void SkipWs()
    {
        while (i < src.size()) {
            char c = src[i];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++i;
            } else {
                break;
            }
        }
    }
    bool Peek(char c)
    {
        SkipWs();
        return i < src.size() && src[i] == c;
    }
    bool Consume(char c)
    {
        SkipWs();
        if (i < src.size() && src[i] == c) {
            ++i;
            return true;
        }
        return false;
    }

    JsonVal Parse()
    {
        SkipWs();
        return ParseValue();
    }
    JsonVal ParseValue()
    {
        SkipWs();
        if (i >= src.size()) {
            return JsonVal{};
        }
        char c = src[i];
        if (c == '{') {
            return ParseObj();
        }
        if (c == '[') {
            return ParseArr();
        }
        if (c == '"') {
            return ParseStr();
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return ParseNum();
        }
        if (src.compare(i, 4, "true") == 0) {
            i += 4;
            JsonVal v;
            v.type = JsonVal::Bool;
            v.bval = true;
            return v;
        }
        if (src.compare(i, 5, "false") == 0) {
            i += 5;
            JsonVal v;
            v.type = JsonVal::Bool;
            v.bval = false;
            return v;
        }
        if (src.compare(i, 4, "null") == 0) {
            i += 4;
        }
        return JsonVal{};
    }
    JsonVal ParseStr()
    {
        JsonVal v;
        v.type = JsonVal::Str;
        ++i; // 跳过起始引号
        std::string out;
        while (i < src.size() && src[i] != '"') {
            char c = src[i];
            if (c == '\\' && i + 1 < src.size()) {
                char e = src[i + 1];
                if (e == 'u') {
                    i += 6; // 跳过 \uXXXX
                    out.push_back('?');
                } else {
                    switch (e) {
                        case 'n': out.push_back('\n'); break;
                        case 't': out.push_back('\t'); break;
                        case 'r': out.push_back('\r'); break;
                        case 'b': out.push_back('\b'); break;
                        case 'f': out.push_back('\f'); break;
                        case '"': out.push_back('"'); break;
                        case '\\': out.push_back('\\'); break;
                        case '/': out.push_back('/'); break;
                        default: out.push_back(e); break;
                    }
                    i += 2;
                }
            } else {
                out.push_back(c);
                ++i;
            }
        }
        if (i < src.size()) {
            ++i; // 跳过结束引号
        }
        v.str = std::move(out);
        return v;
    }
    JsonVal ParseNum()
    {
        size_t start = i;
        if (i < src.size() && src[i] == '-') {
            ++i;
        }
        while (i < src.size()) {
            char c = src[i];
            if ((c >= '0' && c <= '9') || c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-') {
                ++i;
            } else {
                break;
            }
        }
        JsonVal v;
        v.type = JsonVal::Num;
        v.num = std::atof(src.substr(start, i - start).c_str());
        return v;
    }
    JsonVal ParseArr()
    {
        JsonVal v;
        v.type = JsonVal::Arr;
        ++i; // [
        if (Peek(']')) {
            ++i;
            return v;
        }
        while (true) {
            v.arr.push_back(ParseValue());
            if (Consume(',')) {
                continue;
            }
            if (Consume(']')) {
                break;
            }
            break; // 容错: 非法 JSON
        }
        return v;
    }
    JsonVal ParseObj()
    {
        JsonVal v;
        v.type = JsonVal::Obj;
        ++i; // {
        if (Peek('}')) {
            ++i;
            return v;
        }
        while (true) {
            SkipWs();
            if (i >= src.size() || src[i] != '"') {
                break; // 容错
            }
            JsonVal key = ParseStr();
            if (!Consume(':')) {
                break;
            }
            JsonVal val = ParseValue();
            v.obj[key.str] = std::move(val);
            if (Consume(',')) {
                continue;
            }
            if (Consume('}')) {
                break;
            }
            break; // 容错
        }
        return v;
    }
};

// 按键 / 下标导航
static const JsonVal *ObjAt(const JsonVal &v, const std::string &key)
{
    if (v.type != JsonVal::Obj) {
        return nullptr;
    }
    auto it = v.obj.find(key);
    return it == v.obj.end() ? nullptr : &it->second;
}

// ---------------------------------------------------------------------------
// HcclComm 句柄: 携带当前 rank_id 与 rank_size
// ---------------------------------------------------------------------------
struct SimCommHandle {
    uint32_t rankId;
    uint32_t rankSize;
};

// ---------------------------------------------------------------------------
// 单例: 解析 ranktable 的 level_list, 缓存 rankId -> 拓扑层级编号列表
// ---------------------------------------------------------------------------
class RankGraphTopo {
public:
    static RankGraphTopo &GetInstance()
    {
        static RankGraphTopo instance;
        return instance;
    }
    RankGraphTopo(const RankGraphTopo &) = delete;
    RankGraphTopo &operator=(const RankGraphTopo &) = delete;

    HcclResult Load(const std::string &ranktablePath, uint32_t &rankSize)
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (loaded_ && path_ == ranktablePath) {
            rankSize = rankSize_;
            return HCCL_SUCCESS;
        }

        std::ifstream ifs(ranktablePath);
        if (!ifs.is_open()) {
            return HCCL_E_OPEN_FILE_FAILURE;
        }
        std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        ifs.close();

        JsonParser parser(content);
        JsonVal root = parser.Parse();
        if (root.type != JsonVal::Obj) {
            return HCCL_E_INTERNAL;
        }

        rankLayers_.clear();
        rankSize_ = 0;

        const JsonVal *rc = ObjAt(root, "rank_count");
        if (rc != nullptr && rc->type == JsonVal::Num) {
            rankSize_ = static_cast<uint32_t>(rc->num);
        }
        const JsonVal *rl = ObjAt(root, "rank_list");
        if (rl == nullptr || rl->type != JsonVal::Arr) {
            return HCCL_E_INTERNAL;
        }
        if (rankSize_ == 0) {
            rankSize_ = static_cast<uint32_t>(rl->arr.size());
        }

        for (size_t idx = 0; idx < rl->arr.size(); ++idx) {
            const JsonVal &rank = rl->arr[idx];
            uint32_t rid = static_cast<uint32_t>(idx);
            const JsonVal *ridV = ObjAt(rank, "rank_id");
            if (ridV != nullptr && ridV->type == JsonVal::Num) {
                rid = static_cast<uint32_t>(ridV->num);
            }
            std::vector<uint32_t> layers;
            const JsonVal *ll = ObjAt(rank, "level_list");
            if (ll != nullptr && ll->type == JsonVal::Arr) {
                for (const JsonVal &lv : ll->arr) {
                    const JsonVal *nl = ObjAt(lv, "net_layer");
                    if (nl != nullptr && nl->type == JsonVal::Num) {
                        uint32_t layer = static_cast<uint32_t>(nl->num);
                        if (std::find(layers.begin(), layers.end(), layer) == layers.end()) {
                            layers.push_back(layer);
                        }
                    }
                }
            }
            std::sort(layers.begin(), layers.end());
            rankLayers_[rid] = std::move(layers);
        }

        loaded_ = true;
        path_ = ranktablePath;
        rankSize = rankSize_;
        return HCCL_SUCCESS;
    }

    HcclResult GetLayers(uint32_t rankId, uint32_t **netLayers, uint32_t *netLayerNum)
    {
        if (netLayers == nullptr || netLayerNum == nullptr) {
            return HCCL_E_PTR;
        }
        std::lock_guard<std::mutex> lock(mtx_);
        if (!loaded_) {
            return HCCL_E_INTERNAL;
        }
        auto it = rankLayers_.find(rankId);
        if (it == rankLayers_.end()) {
            return HCCL_E_NOT_FOUND;
        }
        // 库内管理缓冲, 重复调用覆盖前次结果(符合 hccl_rank_graph.h 约束)
        outBuf_ = it->second;
        *netLayers = outBuf_.empty() ? nullptr : outBuf_.data();
        *netLayerNum = static_cast<uint32_t>(outBuf_.size());
        return HCCL_SUCCESS;
    }

private:
    RankGraphTopo() = default;
    ~RankGraphTopo() = default;

    std::mutex mtx_;
    bool loaded_{false};
    std::string path_;
    uint32_t rankSize_{0};
    std::map<uint32_t, std::vector<uint32_t>> rankLayers_;
    std::vector<uint32_t> outBuf_;
};

// ---------------------------------------------------------------------------
// C 接口实现
// ---------------------------------------------------------------------------
extern "C" {

static HcclResult ResolveRankTablePath(const char *clusterInfo, std::string &path)
{
    if (clusterInfo != nullptr && clusterInfo[0] != '\0') {
        path = clusterInfo;
        return HCCL_SUCCESS;
    }
    const char *env = std::getenv("RANK_TABLE_FILE");
    if (env == nullptr || env[0] == '\0') {
        return HCCL_E_PARA;
    }
    path = env;
    return HCCL_SUCCESS;
}

HcclResult HcclCommInitClusterInfo(const char *clusterInfo, uint32_t rank, HcclComm *comm)
{
    if (comm == nullptr) {
        return HCCL_E_PTR;
    }
    std::string path;
    HcclResult ret = ResolveRankTablePath(clusterInfo, path);
    if (ret != HCCL_SUCCESS) {
        return ret;
    }
    uint32_t rankSize = 0;
    ret = RankGraphTopo::GetInstance().Load(path, rankSize);
    if (ret != HCCL_SUCCESS) {
        return ret;
    }
    if (rankSize > 0 && rank >= rankSize) {
        return HCCL_E_PARA;
    }
    auto *handle = new (std::nothrow) SimCommHandle{rank, rankSize};
    if (handle == nullptr) {
        return HCCL_E_MEMORY;
    }
    *comm = static_cast<HcclComm>(handle);
    return HCCL_SUCCESS;
}

HcclResult HcclCommDestroy(HcclComm comm)
{
    if (comm != nullptr) {
        delete static_cast<SimCommHandle *>(comm);
    }
    return HCCL_SUCCESS;
}

HcclResult HcclGetRankId(HcclComm comm, uint32_t *rank)
{
    if (comm == nullptr || rank == nullptr) {
        return HCCL_E_PTR;
    }
    *rank = static_cast<SimCommHandle *>(comm)->rankId;
    return HCCL_SUCCESS;
}

HcclResult HcclGetRankSize(HcclComm comm, uint32_t *rankSize)
{
    if (comm == nullptr || rankSize == nullptr) {
        return HCCL_E_PTR;
    }
    *rankSize = static_cast<SimCommHandle *>(comm)->rankSize;
    return HCCL_SUCCESS;
}

HcclResult HcclRankGraphGetLayers(HcclComm comm, uint32_t **netLayers, uint32_t *netLayerNum)
{
    if (comm == nullptr || netLayers == nullptr || netLayerNum == nullptr) {
        return HCCL_E_PTR;
    }
    uint32_t rankId = static_cast<SimCommHandle *>(comm)->rankId;
    return RankGraphTopo::GetInstance().GetLayers(rankId, netLayers, netLayerNum);
}

} // extern "C"
