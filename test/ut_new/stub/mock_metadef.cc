#include "mock_metadef.h"
#include <securec.h>
#include <cstdint>
#include "graph/ge_error_codes.h"
#include "register/op_impl_registry.h"
#include "register/op_impl_kernel_registry.h"
#include "base/context_builder/op_tiling_parse_context_builder.h"
#include "base/context_builder/op_tiling_context_builder.h"
#include "exe_graph/runtime/storage_shape.h"

MockMetadef *g_mockMetadef = nullptr;

namespace ge {

bool AscendString::operator<(const AscendString &d) const { return false; }
bool AscendString::operator>(const AscendString &d) const { return false; }
bool AscendString::operator==(const AscendString &d) const { return true; }
bool AscendString::operator<=(const AscendString &d) const { return true; }
bool AscendString::operator>=(const AscendString &d) const { return true; }
bool AscendString::operator!=(const AscendString &d) const { return false; }
AscendString::AscendString(const char_t *const name) {}

}

namespace gert {

template <typename T>
struct ComGraphMakeUniq {
    using unique_object = std::unique_ptr<T>;
};

template <typename T>
struct ComGraphMakeUniq<T[]> {
    using unique_array = std::unique_ptr<T[]>;
};

template <typename T, size_t B>
struct ComGraphMakeUniq<T[B]> {
    struct invalid_type { };
};

template <typename T, typename... Args>
static inline typename ComGraphMakeUniq<T>::unique_object ComGraphMakeUnique(Args &&... args) {
    using T_nc = typename std::remove_const<T>::type;
    return std::unique_ptr<T>(new (std::nothrow) T_nc(std::forward<Args>(args)...));
}

template <typename T>
static inline typename ComGraphMakeUniq<T>::unique_array ComGraphMakeUnique(const size_t num) {
    return std::unique_ptr<T>(new (std::nothrow) typename std::remove_extent<T>::type[num]());
}

template <typename T, typename... Args>
static inline typename ComGraphMakeUniq<T>::invalid_type ComGraphMakeUnique(Args &&...) = delete;

class ContextHolderImpl {
public:
    ContextHolderImpl(){};
    ~ContextHolderImpl(){};
};

ContextHolderVoid::ContextHolderVoid(){}
ContextHolderVoid::~ContextHolderVoid(){}
ContextHolderVoid::ContextHolderVoid(ContextHolderVoid&& other) noexcept {}
ContextHolderVoid& ContextHolderVoid::operator=(ContextHolderVoid&& other) noexcept { return *this; }
void *ContextHolderVoid::GetContext() const { return nullptr; }

class OpImplRegisterV2Impl {
public:
    bool is_private_attr_registered = false;
};

OpImplRegisterV2::OpImplRegisterV2(const ge::char_t *op_type){}
OpImplRegisterV2::OpImplRegisterV2(const OpImplRegisterV2 &register_data){};
OpImplRegisterV2::~OpImplRegisterV2(){}

OpImplRegisterV2 &OpImplRegisterV2::Tiling(TilingKernelFunc tiling_func, size_t max_tiling_data_size) {
    return *this;
}

OpImplRegisterV2 &OpImplRegisterV2::TilingParse(KernelFunc tiling_parse_func,
                                CompileInfoCreatorFunc creator_func,
                                CompileInfoDeleterFunc deleter_func) {
    return *this;
}

class ContextBuilderImpl {
public:
    ContextBuilderImpl(){};
    ~ContextBuilderImpl(){};
};

template class OpContextBuilderBase<OpTilingContextBuilder>;
template class OpContextBuilderBase<OpTilingParseContextBuilder>;

template<typename T>
OpContextBuilderBase<T>::OpContextBuilderBase() : impl_() {}
template<typename T>
OpContextBuilderBase<T>::~OpContextBuilderBase() = default;

template<typename T>
T &OpContextBuilderBase<T>::OpType(const ge::AscendString &op_type) {
    return static_cast<T &>(*this);
}

template<typename T>
T &OpContextBuilderBase<T>::OpName(const ge::AscendString &op_name) {
    return static_cast<T &>(*this);
}

template<typename T>
T &OpContextBuilderBase<T>::IONum(size_t input_ir_num, size_t output_ir_num) {
    return static_cast<T &>(*this);
}

OpTilingParseContextBuilder::OpTilingParseContextBuilder() {}
OpTilingParseContextBuilder::~OpTilingParseContextBuilder() {};

OpTilingParseContextBuilder &OpTilingParseContextBuilder::InputTensorDesc(size_t index, ge::DataType dtype,
    ge::Format origin_format, ge::Format storage_format, const gert::ExpandDimsType &expand_dims_type)
{
    return *this;
}

OpTilingParseContextBuilder &OpTilingParseContextBuilder::OutputTensorDesc(size_t index, ge::DataType dtype,
    ge::Format origin_format, ge::Format storage_format, const gert::ExpandDimsType &expand_dims_type)
{
    return *this;
}

OpTilingParseContextBuilder &OpTilingParseContextBuilder::CompiledJson(const ge::char_t *compiled_json) {
    return *this;
}

OpTilingParseContextBuilder &OpTilingParseContextBuilder::CompiledInfo(const void *compile_info) {
    return *this;
}

OpTilingParseContextBuilder &OpTilingParseContextBuilder::PlatformInfo(const void *platform_info) {
    return *this;
}

ContextHolder<TilingParseContext> OpTilingParseContextBuilder::Build() {
    return ContextHolder<TilingParseContext>();
}

OpTilingContextBuilder::OpTilingContextBuilder(){}
OpTilingContextBuilder::~OpTilingContextBuilder() {};

OpTilingContextBuilder &OpTilingContextBuilder::CompileInfo(const void *compile_info) {
    return *this;
}

OpTilingContextBuilder &OpTilingContextBuilder::PlatformInfo(const void *platform_info) {
    return *this;
}
OpTilingContextBuilder &OpTilingContextBuilder::Deterministic(int32_t deterministic) {
    return *this;
}

OpTilingContextBuilder &OpTilingContextBuilder::TilingData(const gert::TilingData *tiling_data,
                                                           gert::Chain::Deleter deleter) {
    return *this;
}

OpTilingContextBuilder &OpTilingContextBuilder::TilingDataSize(size_t tiling_data_size) {
    return *this;
}

OpTilingContextBuilder &OpTilingContextBuilder::Workspace(const gert::ContinuousVector *workspace) {
    return *this;
}

OpTilingContextBuilder &OpTilingContextBuilder::InputTensors(const std::vector<gert::Tensor *> &inputs) {
    return *this;
}

OpTilingContextBuilder &OpTilingContextBuilder::OutputTensors(const std::vector<gert::Tensor *> &outputs) {
    return *this;
}

ContextHolder<TilingContext> OpTilingContextBuilder::Build() {
    return ContextHolder<TilingContext>();
}

ge::graphStatus TilingData::AppendConvertedAttrVal(const RuntimeAttrs *attrs, const size_t attr_index,
                                                   const AttrDataType src_type, const AttrDataType dst_type) {
    return ge::GRAPH_SUCCESS;
}

const Shape g_vec_1_shape;

int64_t GetInputCDim(TilingContext *kernel_context, const size_t index) {
    if (g_mockMetadef) return g_mockMetadef->GetInputCDim(kernel_context, index);
    return 0;
}

namespace bg {

bool AppendAttr(const ge::AnyValue &attr, std::vector<std::vector<uint8_t>> &attrs) {
    if (g_mockMetadef) return g_mockMetadef->AppendAttr(&attr, &attrs);
    return true;
}

} // namespace bg
} // namespace gert
