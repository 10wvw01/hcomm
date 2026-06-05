/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCCLV2_RDMA_CONN_LITE_V2_H_
#define HCCLV2_RDMA_CONN_LITE_V2_H_

#include <sys/time.h>
#include <vector>
#include "rma_conn_lite.h"
#include "binary_stream.h"
#include "exception_util.h"
#include "not_support_exception.h"
#include "log.h"

struct RoceCqeErrInfo {
    u32 status;              // CQE error status (非0表示错误)
    u32 qpn;                 // Queue Pair Number
    u32 cqn;                 // CQ Number
    struct timeval time;     // 错误发生时间
    uint32_t wrOpcode;       // CQE opcode
    uint32_t vendorErr;      // vendor error code
    uint32_t length;         // 传输字节数
    uint32_t wcFlags;        // WC flags
    uint8_t  sl;             // Service Level
};

struct RdmaSqContextLite {
    uint32_t qpn;
    uint64_t sqVa;
    uint32_t wqeSize;
    uint32_t depth;
    uint64_t headAddr;
    uint64_t tailAddr;
    uint8_t sl;
    uint64_t dbVa;
    int8_t dbMode;
};

struct RdmaCqContextLite {
    uint32_t cqn;
    uint64_t cqVa;
    uint32_t cqeSize;
    uint32_t cqDepth;
    uint64_t headAddr;
    uint64_t tailAddr;
    uint64_t dbVa;
    int8_t dbMode;
};

#include "rdma_vendor_1825_ops.h"

namespace Hccl {
class RdmaConnLiteV2 : public RmaConnLite {
public:
    explicit RdmaConnLiteV2(std::vector<char>& uniqueId);
    ~RdmaConnLiteV2() override;

    std::string Describe() override;

    // 把基类的同名重载暴露到派生类作用域，避免被隐藏
    using RmaConnLite::Write;
    using RmaConnLite::WriteWithNotify;

    // ========== 厂商初始化接口 ==========
    void GetVendorOps();
    void CheckVendorOp();

    // ========== 数据面：RMA 数据传输 ==========
    void Write(const RmaBufSliceLite    &loc,
               const RmtRmaBufSliceLite &rmt,
               u64                      &dbAddr,
               u64                      &dbValue);

    void WriteWithNotify(const RmaBufSliceLite      &loc,
                         const RmtRmaBufSliceLite   &rmt,
                         const RmaBufSliceLite      &locNotify,
                         const RmtRmaBufSliceLite   &notify,
                         u64                        &dbAddr,
                         u64                        &dbValue);

    // ========== CQE 错误轮询 ==========
    HcclResult PollErrorCqe(std::vector<RoceCqeErrInfo> &errInfos);

private:
    void ParseSqContext(std::vector<char>& data);
    void ParseCqContext(std::vector<char>& data);

    uint32_t            dmaMode_{0};
    RdmaSqContextLite   sqContext{};
    RdmaCqContextLite   cqContext{};

    // ========== 厂商 Ops（工厂模式，负责具体厂商 ops 创建）==========
    std::unique_ptr<RdmaBaseOps> rdmaOps_ = nullptr;

    // ========== 辅助分片写入函数 ==========
    void DoSliceWrite(const RmaBufSliceLite &loc, const RmtRmaBufSliceLite &rmt);

    u32 cqTail_{0};  // CQE 轮询的软件 tail 指针
};

} // namespace Hccl

#endif
