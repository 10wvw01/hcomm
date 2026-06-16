/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef RDMA_VENDOR_1825_OPS_H
#define RDMA_VENDOR_1825_OPS_H

#include "rdma_vendor_base_ops.h"
#include "rdma_conn_lite_v2.h"
namespace Hccl {

// Necessary helper funcs
constexpr uint32_t BITS_1BYTE = 8;
constexpr uint32_t BITS_3BYTE = 24;
constexpr uint32_t BITS_5BYTE = 40;
constexpr uint32_t BITS_7BYTE = 56;

inline uint16_t Htons16(uint16_t x) {
    return (((x & 0xffULL) << BITS_1BYTE) | ((x & 0xff00ULL) >> BITS_1BYTE));
}

inline uint32_t Htonl32(uint32_t x) {
    return  ((x & 0x000000ffU) << BITS_3BYTE) | ((x & 0x0000ff00U) << BITS_1BYTE)  |
            ((x & 0x00ff0000U) >> BITS_1BYTE)  | ((x & 0xff000000U) >> BITS_3BYTE);
}

inline uint64_t Htonll64(uint64_t x) {
    return  ((x & 0x00000000000000ffULL) << BITS_7BYTE) |
            ((x & 0x000000000000ff00ULL) << BITS_5BYTE) |
            ((x & 0x0000000000ff0000ULL) << BITS_3BYTE) |
            ((x & 0x00000000ff000000ULL) << BITS_1BYTE)  |
            ((x & 0x000000ff00000000ULL) >> BITS_1BYTE)  |
            ((x & 0x0000ff0000000000ULL) >> BITS_3BYTE) |
            ((x & 0x00ff000000000000ULL) >> BITS_5BYTE) |
            ((x & 0xff00000000000000ULL) >> BITS_7BYTE);
}

// 先默认所有WQE都只占一个WQEBB
#define WQEBB_SHIFT 6

#define ROCE_WQE_OWNERBIT_SHIFT 7
#define ROCE_WQE_CTRL_VALUE 0x40
#define ROCE_SQ_VA_VALUE 0x20
#define ROCE_SQ_SIGNAL_SHIFT 7
#define ROCE_WQE_CQE_SIGNAL_SHIFT 7
#define ROCE_WQE_CMP_TASK_LEN1 1u /* wqe cl is set to 1 */
#define ROCE_WQE_CMP_TASK_LEN_SHIFT 28
#define ROCE_TASK_SEG_ALIGN 8
#define ROCE_WQE_FAST_DMA_SHIFT 10
#define ROCE_WQE_SSN_MASK 0x3
#define ROCE_WQE_SSN_SHIFT 12
#define ROCE_WQE_DATA_SEG_SHIFT 4
#define ROCE_WQE_TASK_SEG_LAST_EXT_LEN 4
#define ROCE_WQE_TASK_REDUCE_OP_OFFSET 4
#define WQE_SECTION_ALIGN_SHIFT 3

#define ROCE_WQE_NEXT_SGE_INVALID (1u << 31)

using Roce3CtrlSeg = struct {
    // Control Segment
    uint8_t owner_sl;
    uint8_t df_tsl;
    uint16_t wf_bdsl;
    uint32_t cl_pi;
    uint64_t db;        /* used by direct wqe*/
};

union Roce3TaskSeg {
    struct {
        uint32_t xrcSrqn : 18;
        uint32_t ext : 1;
        uint32_t dif : 1;
        uint32_t rsvd0 : 3;
        uint32_t so : 1;
        uint32_t opType : 5;
        uint32_t signal : 1;
        uint32_t fence : 1;
        uint32_t se : 1;        /* solited event flag; */
    } dw0;
    uint32_t value;
};

using Roce3TaskWqeSeg = struct {
    // Task Wqe Segment
    union Roce3TaskSeg tskSeg;
    uint32_t dataLen;
    uint32_t immData;
    union {
        struct {
            uint32_t lastExtLen : 8;
            uint32_t cmdLen : 8;
            uint32_t pi : 16;
        } bs;

        uint32_t feth; /* cflush feth header */
        uint32_t value;
    } dw3;
    uint64_t va;    /* to indicate remote buf address; */
    uint32_t rkey;  /* to indicate remote mr buf; */
    uint32_t ulp;   /* ulp预留字段 */
};

static constexpr uint32_t DTYPE_INVALID = 0xFFu;

static const uint32_t Roce3ReduceDataTypeMap[] = {
    /* [DINT8]   = */ 0x0,              // INT8
    /* [DINT16]  = */ 0x1,              // INT16
    /* [DINT32]  = */ 0x2,              // INT32
    /* [DINT16]  = */ 0x6,              // FP16_NORMAL
    /* [DINT32]  = */ 0x7,              // FP32
    /* [DINT64]  = */ DTYPE_INVALID,    // 硬件不支持
    /* [DUINT32] = */ DTYPE_INVALID,    // 硬件不支持
};

static const uint32_t Roce3ReduceOpTypeMap[] = {
    /* [SUM]    = */ 0xA,               // ADD
    /* [PROD]   = */ DTYPE_INVALID,     // 求积, 硬件不支持
    /* [MAX]    = */ 0x8,               // MAX
    /* [MIN]    = */ 0x9,               // MIN
    /* [EQUAL]  = */ 0xB,               // EQUAL
};


using Roce3WqeDataSeg = struct {
    uint64_t bufAddr;   /* buffer address that wqe sge indicate; */
    uint32_t rLen;      /* buffer length that wqe sge indicate; */
    uint32_t leKey;     /* buffer lkey that wqe sge indicate; */
};

using Roce3WqeEntry = struct {
    Roce3CtrlSeg ctrl;
    Roce3TaskWqeSeg task;
    Roce3WqeDataSeg data;
};

using RoceCqeEntry = struct {
    uint32_t cqe0;
    uint32_t cqe1;
    uint32_t cqe2;
    uint32_t cqe3;
    uint32_t cqe4;
    uint32_t cqe5;
    uint32_t cqe6;
    uint32_t cqe7;
};

// Doorbell related
constexpr uint32_t ROCE_SQ_DOORBELL_TYPE = 21;
constexpr uint32_t ROCE_INIT_SQ_DB_SGIT_IDX = 1;

using Roce3DbEntry = struct {
    union {
        struct {
            uint32_t qpn        : 20;   /* indicate the sq qpn; */
            uint32_t cntxSize   : 2;    /* indicate the qpc size; */
            uint32_t r          : 1;    /* reserved bit; */
            uint32_t c          : 1;
            uint32_t cos        : 3;
            uint32_t type       : 5;

            uint32_t pi         : 8;
            uint32_t resv       : 8;
            uint32_t xrcvld     : 1;
            uint32_t vxlan      : 1;
            uint32_t mtuShift   : 3;
            uint32_t sgidIndex  : 7;
            uint32_t subType    : 4;
        } bs;
        uint64_t db_value;
    } dw0;
};

enum class ROCE3_OPCODE : uint32_t {
    ROCE_OPCODE_RDMA_WRITE  = 0U,
    ROCE_OPCODE_RDMA_READ   = 4U
};


// post_send helper
struct Roce3PostSendParams {
    const RmaBufSliceLite       &loc;
    const RmtRmaBufSliceLite    &rmt;
    const uint32_t              opCode;

    Roce3PostSendParams(const Roce3PostSendParams &) = delete;
    Roce3PostSendParams &operator=(const Roce3PostSendParams &) = delete;
};

class Rdma1825Ops : public RdmaBaseOps {
public:
    Rdma1825Ops(RdmaSqContextLite *sqContext, RdmaCqContextLite *cqContext)
        : RdmaBaseOps(sqContext, cqContext) {}

    ~Rdma1825Ops() override {}

    HcclResult BuildDoorbell(u64 &dbAddr, u64 &dbValue) override
    {
        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 Build Doorbell start. ", __func__);

        Roce3DbEntry dbEntry;
        dbEntry.dw0.db_value        = 0;
        dbEntry.dw0.bs.r            = 0;
        dbEntry.dw0.bs.c            = 0;
        dbEntry.dw0.bs.cntxSize     = 1;
        dbEntry.dw0.bs.qpn          = sqContext_->qpn;
        dbEntry.dw0.bs.subType      = 0;
        dbEntry.dw0.bs.resv         = 0;
        dbEntry.dw0.bs.pi           = ((sqHead_ >> 8) & 0xff);
        dbEntry.dw0.bs.sgidIndex    = ROCE_INIT_SQ_DB_SGIT_IDX;
        dbEntry.dw0.bs.type         = ROCE_SQ_DOORBELL_TYPE;
        dbEntry.dw0.bs.mtuShift     = 0;
        dbEntry.dw0.bs.cos          = 0x7;

        dbAddr  = sqContext_->dbVa;
        dbValue = dbEntry.dw0.db_value;

        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 Build Doorbell OK. ", __func__);
        return HCCL_SUCCESS;
    }

protected:
    HcclResult BuildReadWqe(const RmaBufSliceLite &loc, const RmtRmaBufSliceLite &rmt) override
    {
        Roce3WqeEntry wqe{};
        Roce3PostSendParams params{loc, rmt, static_cast<uint32_t>(ROCE3_OPCODE::ROCE_OPCODE_RDMA_READ)};

        CHK_RET(FillCtrlSeg(&wqe, params));
        CHK_RET(FillTaskSeg(&wqe, params));
        CHK_RET(FillDataSeg(&wqe, params));

        CHK_RET(CommitWqe(&wqe, sizeof(Roce3WqeEntry)));
        return HCCL_SUCCESS;
    }

    HcclResult BuildWriteWqe(const RmaBufSliceLite &loc, const RmtRmaBufSliceLite &rmt) override
    {
        Roce3WqeEntry wqe{};
        Roce3PostSendParams params{loc, rmt, static_cast<uint32_t>(ROCE3_OPCODE::ROCE_OPCODE_RDMA_WRITE)};

        CHK_RET(FillCtrlSeg(&wqe, params));
        CHK_RET(FillTaskSeg(&wqe, params));
        CHK_RET(FillDataSeg(&wqe, params));

        CHK_RET(CommitWqe(&wqe, sizeof(Roce3WqeEntry)));
        return HCCL_SUCCESS;
    }

    HcclResult BuildWriteReduceWqe(const RmaBufSliceLite &loc, const RmtRmaBufSliceLite &rmt, DataType dataType, ReduceOp reduceOp) override
    {
        Roce3WqeEntry wqe{};
        Roce3PostSendParams params{loc, rmt, static_cast<uint32_t>(ROCE3_OPCODE::ROCE_OPCODE_RDMA_WRITE)};

        CHK_RET(FillCtrlSeg(&wqe, params));
        CHK_RET(FillTaskSeg(&wqe, params));
        CHK_RET(FillReduceTaskSeg(&wqe, params, dataType, reduceOp));
        CHK_RET(FillDataSeg(&wqe, params));

        CHK_RET(CommitWqe(&wqe, sizeof(Roce3WqeEntry)));
        return HCCL_SUCCESS;
    }

private:
    HcclResult FillCtrlSeg(Roce3WqeEntry *wqe, const Roce3PostSendParams &params) const
    {
        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 FillCtrlSeg start", __func__);

        // 赋值本wqe的owner
        uint8_t owner       = (sqHead_ & (sqContext_->depth)) == 0 ? 0 : 1;
        wqe->ctrl.owner_sl  = (owner << ROCE_WQE_OWNERBIT_SHIFT) | ROCE_WQE_CTRL_VALUE;

        // 不产生cqe + task字段的长度
        wqe->ctrl.df_tsl    = 0U << ROCE_SQ_SIGNAL_SHIFT | ROCE_SQ_VA_VALUE;            
        wqe->ctrl.df_tsl    |= sizeof(Roce3TaskWqeSeg) / ROCE_TASK_SEG_ALIGN;

        // fast_dma + SSN + sge长度
        wqe->ctrl.wf_bdsl   = Htons16(static_cast<uint16_t>(0 << ROCE_WQE_FAST_DMA_SHIFT));
        wqe->ctrl.wf_bdsl   |= Htons16((sqHead_ & ROCE_WQE_SSN_MASK) << ROCE_WQE_SSN_SHIFT);
        wqe->ctrl.wf_bdsl   |= Htons16(static_cast<uint16_t>(static_cast<uint32_t>(1) << (ROCE_WQE_DATA_SEG_SHIFT - WQE_SECTION_ALIGN_SHIFT)));

        // cl
        wqe->ctrl.cl_pi     = Htonl32(ROCE_WQE_CMP_TASK_LEN1 << ROCE_WQE_CMP_TASK_LEN_SHIFT);

        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 FillCtrlSeg OK", __func__);
        return HCCL_SUCCESS;
    }

    HcclResult FillTaskSeg(Roce3WqeEntry *wqe, const Roce3PostSendParams &params) const
    {
        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 FillTaskSeg start, loc size[%u], rmt size[%u]", __func__, params.loc.GetSize(), params.rmt.GetSize());

        // ----- Task Seg -----
        wqe->task.tskSeg.value      = 0;
        wqe->task.tskSeg.dw0.signal = !!((wqe->ctrl.df_tsl & (1U << ROCE_WQE_CQE_SIGNAL_SHIFT)) > 0);
        wqe->task.tskSeg.dw0.fence  = 0;
        wqe->task.tskSeg.dw0.opType = params.opCode;
        wqe->task.tskSeg.dw0.se     = 0;

        wqe->task.dataLen   = Htonl32(params.loc.GetSize());
        wqe->task.immData   = 0;
        wqe->task.dw3.value = (params.opCode == static_cast<uint32_t>(ROCE3_OPCODE::ROCE_OPCODE_RDMA_READ) ? Htonl32(ROCE_WQE_TASK_SEG_LAST_EXT_LEN) : 0);
        wqe->task.va        = Htonll64(params.rmt.GetAddr());
        wqe->task.rkey      = Htonl32(params.rmt.GetRkey());
        wqe->task.ulp       = 0;

        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 FillTaskSeg OK", __func__);
        return HCCL_SUCCESS;
    }

    HcclResult FillReduceTaskSeg(Roce3WqeEntry *wqe, const Roce3PostSendParams &params, DataType dataType, ReduceOp reduceOp) const
    {
        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 FillReduceTaskSeg start", __func__);

        // Hcomm Type -> Roce3 Type
        uint32_t dataTypeIdx = static_cast<uint32_t>(dataType);
        if (dataTypeIdx >= sizeof(Roce3ReduceDataTypeMap) / sizeof(uint32_t)) {
            HCCL_ERROR("[Rdma1825Ops::%s] invalid DataType %u", __func__, dataTypeIdx);
            return HCCL_E_PARA;
        }
        uint32_t reduceDataType = Roce3ReduceDataTypeMap[dataTypeIdx];
        if (reduceDataType == DTYPE_INVALID) {
            HCCL_ERROR("[Rdma1825Ops::%s] DataType %u not support by inline reduce", __func__, dataTypeIdx);
            return HCCL_E_NOT_SUPPORT;
        }
    
        uint32_t reduceOpIdx = static_cast<uint32_t>(reduceOp);
        if (reduceOpIdx >= sizeof(Roce3ReduceOpTypeMap) / sizeof(uint32_t)) {
            HCCL_ERROR("[Rdma1825Ops::%s] invalid ReduceOpType %u", __func__, reduceOpIdx);
            return HCCL_E_PARA;
        }
        uint32_t reduceOpType = Roce3ReduceOpTypeMap[reduceOpIdx];
        if (reduceOpType == DTYPE_INVALID) {
            HCCL_ERROR("[Rdma1825Ops::%s] ReduceOpType %u not support by inline reduce", __func__, reduceOpIdx);
            return HCCL_E_NOT_SUPPORT;
        }

        // Reduce data
        uint32_t mptIndex       = params.loc.GetLkey() & 0xffff;
        uint32_t reduceOpInfo   = (reduceOpType << ROCE_WQE_TASK_REDUCE_OP_OFFSET | reduceDataType);

        // ----- Task Reduce Seg -----
        wqe->task.ulp = Htonl32(mptIndex | reduceOpInfo);

        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 FillReduceTaskSeg OK", __func__);
        return HCCL_SUCCESS;
    }

    HcclResult FillDataSeg(Roce3WqeEntry *wqe, const Roce3PostSendParams &params) const
    {
        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 FillDataSeg start, loc size[%u]", __func__, params.loc.GetSize());

        // ----- Data Seg -----
        wqe->data.bufAddr   = Htonll64(static_cast<uint64_t>(params.loc.GetAddr()));
        wqe->data.leKey     = Htonl32(params.loc.GetLkey() | ROCE_WQE_NEXT_SGE_INVALID);  // 当前sge就是最后一个
        wqe->data.rLen      = Htonl32(params.loc.GetSize());

        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 FillDataSeg OK", __func__);
        return HCCL_SUCCESS;
    }
};

}
#endif // RDMA_VENDOR_1825_OPS_H