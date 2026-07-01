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
    uint8_t owner_sl;   /* ownerbit:ctrl_section_length:csl:dif_sl = 1:2:2:3; */
    uint8_t df_tsl;     /* cr:df:va:tal = 1:1:1:5; */
    uint16_t wf_bdsl;   /* cf:wf:wqe_msn:fde:fast:drvsl:bdsl = 1:1:2:1:1:2:8; */
    uint32_t cl_pi;     /* cl:signature:mask_pi = 4:8:20; */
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

// Cqe related
constexpr uint32_t ROCE_CQE_OPCODE_SHIFT = 27;
constexpr uint32_t ROCE_CQE_OPCODE_MASK = 0x1f;
constexpr uint32_t ROCE_CQ_UPDATE_CI_MASK = 0xffffff;   /* cq arm db ci mask; */
constexpr uint32_t ROCE_CQE_MAX_GEN_NUM = 1024;
constexpr uint32_t ROCE_CQE_OWNERBIT_SHIFT = 31;

enum {
    ROCE_CQE_ERR        = 0x1e,     /* indicate the cqe is an error cqe */
    ROCE_CQE_RESIZE     = 0x16,     /* indicate the cqe is an resize type cqe */
    ROCE_CQE_INVALID    = 0x1f
};

struct Roce3CqeEntry{
    uint32_t owner_id_qpn;  /* ownerbit: cqe_size:dif_en:wq_id:error_code:qpn = 1:2:1:4:4:20; */
    uint32_t op_sr_wqebb;   /* opcode:s_r:inline_r:merge:fake:rsvd:linkwqe_used:wqebb_index = 5:1:1:1:1:2:1:20; */
    uint32_t byte_cnt;      /* reflect the data size we reveive; */
    uint32_t imm_data;      /* the immediate data we receive */

    union {
        struct {
            uint8_t smac_h[2];      /* smac value; */
            uint16_t vlan_id_pri;   /* vlan_id:vlan_priority:reserved:smac = 12:1:3:16; */
        } mac_vlanid;
    } dw4;
    union {
        uint8_t smac_l[4];          /* smac value */
        uint32_t wqe_num;           /* merged wqe num */
    };
    uint32_t vlan_queue_index;      /* vlan:force_loopback:reserved:RQPN = 2:1:5:24; */
    uint8_t syndrome;               /* record syndrome code; */
    uint8_t reserved2;
    uint16_t wqe_counter;           /* the wqe index, valid for sq; */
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
    ROCE_OPCODE_RDMA_WRITE  = 4U,
    ROCE_OPCODE_RDMA_READ   = 8U
};


// post_send helper
struct Roce3PostSendParams {
    const RmaBufSliceLite       &loc;
    const RmtRmaBufSliceLite    &rmt;
    const uint32_t              opCode;

    Roce3PostSendParams(const Roce3PostSendParams &) = delete;
    Roce3PostSendParams &operator=(const Roce3PostSendParams &) = delete;
};

inline void PrintRoce3CtrlSeg(const Roce3CtrlSeg *ctrl)
{
    const uint32_t ctrlWfBdslRaw = static_cast<uint32_t>(ctrl->wf_bdsl);
    const uint32_t ctrlWfBdsl = ((ctrlWfBdslRaw & 0x00ffU) << 8U) | ((ctrlWfBdslRaw & 0xff00U) >> 8U);
    const uint32_t ctrlClPi = Htonl32(ctrl->cl_pi);

    HCCL_INFO("[Hcomm-1825-ctrl]\n");
    HCCL_INFO("  size=%u\n", static_cast<unsigned int>(sizeof(*ctrl)));
    HCCL_INFO("  owner_sl value=%u\n", static_cast<unsigned int>(ctrl->owner_sl));
    HCCL_INFO("  owner_sl owner=%u\n", static_cast<unsigned int>((ctrl->owner_sl >> 7U) & 0x1U));
    HCCL_INFO("  owner_sl ctrl_section_length=%u\n", static_cast<unsigned int>((ctrl->owner_sl >> 5U) & 0x3U));
    HCCL_INFO("  owner_sl csl=%u\n", static_cast<unsigned int>((ctrl->owner_sl >> 3U) & 0x3U));
    HCCL_INFO("  owner_sl dif_sl=%u\n", static_cast<unsigned int>(ctrl->owner_sl & 0x7U));

    HCCL_INFO("  df_tsl value=%u\n", static_cast<unsigned int>(ctrl->df_tsl));
    HCCL_INFO("  df_tsl cr=%u\n", static_cast<unsigned int>((ctrl->df_tsl >> 7U) & 0x1U));
    HCCL_INFO("  df_tsl df=%u\n", static_cast<unsigned int>((ctrl->df_tsl >> 6U) & 0x1U));
    HCCL_INFO("  df_tsl va=%u\n", static_cast<unsigned int>((ctrl->df_tsl >> 5U) & 0x1U));
    HCCL_INFO("  df_tsl tal=%u\n", static_cast<unsigned int>(ctrl->df_tsl & 0x1fU));

    HCCL_INFO("  wf_bdsl value=%u\n", static_cast<unsigned int>(ctrlWfBdsl));
    HCCL_INFO("  wf_bdsl cf=%u\n", static_cast<unsigned int>((ctrlWfBdsl >> 15U) & 0x1U));
    HCCL_INFO("  wf_bdsl wf=%u\n", static_cast<unsigned int>((ctrlWfBdsl >> 14U) & 0x1U));
    HCCL_INFO("  wf_bdsl wqe_msn=%u\n", static_cast<unsigned int>((ctrlWfBdsl >> 12U) & 0x3U));
    HCCL_INFO("  wf_bdsl fde=%u\n", static_cast<unsigned int>((ctrlWfBdsl >> 11U) & 0x1U));
    HCCL_INFO("  wf_bdsl fast=%u\n", static_cast<unsigned int>((ctrlWfBdsl >> 10U) & 0x1U));
    HCCL_INFO("  wf_bdsl drvsl=%u\n", static_cast<unsigned int>((ctrlWfBdsl >> 8U) & 0x3U));
    HCCL_INFO("  wf_bdsl bdsl=%u\n", static_cast<unsigned int>(ctrlWfBdsl & 0xffU));

    HCCL_INFO("  cl_pi value=%u\n", static_cast<unsigned int>(ctrlClPi));
    HCCL_INFO("  cl_pi cl=%u\n", static_cast<unsigned int>((ctrlClPi >> 28U) & 0xfU));
    HCCL_INFO("  cl_pi signature=%u\n", static_cast<unsigned int>((ctrlClPi >> 20U) & 0xffU));
    HCCL_INFO("  cl_pi mask_pi=%u\n", static_cast<unsigned int>(ctrlClPi & 0xfffffU));
    HCCL_INFO("  db value=%llu\n", static_cast<unsigned long long>(ctrl->db));
}

inline void PrintRoce3TaskWqeSeg(const Roce3TaskWqeSeg *task)
{
    const uint32_t taskDw0 = Htonl32(task->tskSeg.value);
    const uint32_t taskDataLen = Htonl32(task->dataLen);
    const uint32_t taskDw3 = Htonl32(task->dw3.value);
    const uint32_t taskRkey = Htonl32(task->rkey);
    const uint32_t taskUlp = Htonl32(task->ulp);

    HCCL_INFO("[Hcomm-1825-task]\n");
    HCCL_INFO("  size=%u\n", static_cast<unsigned int>(sizeof(*task)));
    HCCL_INFO("  dw0 value=%u\n", static_cast<unsigned int>(taskDw0));
    HCCL_INFO("  dw0 xrcSrqn=%u\n", static_cast<unsigned int>(taskDw0 & 0x3ffffU));
    HCCL_INFO("  dw0 ext=%u\n", static_cast<unsigned int>((taskDw0 >> 18U) & 0x1U));
    HCCL_INFO("  dw0 dif=%u\n", static_cast<unsigned int>((taskDw0 >> 19U) & 0x1U));
    HCCL_INFO("  dw0 rsvd0=%u\n", static_cast<unsigned int>((taskDw0 >> 20U) & 0x7U));
    HCCL_INFO("  dw0 so=%u\n", static_cast<unsigned int>((taskDw0 >> 23U) & 0x1U));
    HCCL_INFO("  dw0 opType=%u\n", static_cast<unsigned int>((taskDw0 >> 24U) & 0x1fU));
    HCCL_INFO("  dw0 signal=%u\n", static_cast<unsigned int>((taskDw0 >> 29U) & 0x1U));
    HCCL_INFO("  dw0 fence=%u\n", static_cast<unsigned int>((taskDw0 >> 30U) & 0x1U));
    HCCL_INFO("  dw0 se=%u\n", static_cast<unsigned int>((taskDw0 >> 31U) & 0x1U));

    HCCL_INFO("  data_len value=%u\n", static_cast<unsigned int>(taskDataLen));
    HCCL_INFO("  imm_data value=%u\n", static_cast<unsigned int>(task->immData));

    HCCL_INFO("  dw3 value=%u\n", static_cast<unsigned int>(taskDw3));
    HCCL_INFO("  dw3 lastExtLen=%u\n", static_cast<unsigned int>(taskDw3 & 0xffU));
    HCCL_INFO("  dw3 cmdLen=%u\n", static_cast<unsigned int>((taskDw3 >> 8U) & 0xffU));
    HCCL_INFO("  dw3 pi=%u\n", static_cast<unsigned int>((taskDw3 >> 16U) & 0xffffU));

    HCCL_INFO("  va value=%llu\n", static_cast<unsigned long long>(Htonll64(task->va)));
    HCCL_INFO("  rkey value=%u\n", static_cast<unsigned int>(taskRkey));
    HCCL_INFO("  ulp value=%u\n", static_cast<unsigned int>(taskUlp));
    HCCL_INFO("  ulp low16=%u\n", static_cast<unsigned int>(taskUlp & 0xffffU));
    HCCL_INFO("  ulp reduce_data_type=%u\n", static_cast<unsigned int>(taskUlp & 0xfU));
    HCCL_INFO("  ulp reduce_op_type=%u\n", static_cast<unsigned int>((taskUlp >> 4U) & 0xfU));
}

inline void PrintRoce3WqeDataSeg(const Roce3WqeDataSeg *data)
{
    const uint32_t dataRLen = Htonl32(data->rLen);
    const uint32_t dataLeKey = Htonl32(data->leKey);

    HCCL_INFO("[Hcomm-1825-data]\n");
    HCCL_INFO("  size=%u\n", static_cast<unsigned int>(sizeof(*data)));
    HCCL_INFO("  buf_addr value=%llu\n", static_cast<unsigned long long>(Htonll64(data->bufAddr)));
    HCCL_INFO("  r_len value=%u\n", static_cast<unsigned int>(dataRLen));
    HCCL_INFO("  le_key value=%u\n", static_cast<unsigned int>(dataLeKey));
    HCCL_INFO("  le_key next_sge_invalid=%u\n", static_cast<unsigned int>((dataLeKey >> 31U) & 0x1U));
    HCCL_INFO("  le_key lkey=%u\n", static_cast<unsigned int>(dataLeKey & ~ROCE_WQE_NEXT_SGE_INVALID));
}

inline void PrintRoce3Doorbell(uint64_t dbAddr, uint64_t dbValue)
{
    HCCL_INFO("[Hcomm-1825-doorbell]\n");
    HCCL_INFO("  addr value=%llu\n", static_cast<unsigned long long>(dbAddr));
    HCCL_INFO("  db_value value=%llu\n", static_cast<unsigned long long>(dbValue));
    HCCL_INFO("  qpn=%u\n", static_cast<unsigned int>(dbValue & 0xfffffULL));
    HCCL_INFO("  cntxSize=%u\n", static_cast<unsigned int>((dbValue >> 20U) & 0x3ULL));
    HCCL_INFO("  r=%u\n", static_cast<unsigned int>((dbValue >> 22U) & 0x1ULL));
    HCCL_INFO("  c=%u\n", static_cast<unsigned int>((dbValue >> 23U) & 0x1ULL));
    HCCL_INFO("  cos=%u\n", static_cast<unsigned int>((dbValue >> 24U) & 0x7ULL));
    HCCL_INFO("  type=%u\n", static_cast<unsigned int>((dbValue >> 27U) & 0x1fULL));
    HCCL_INFO("  pi=%u\n", static_cast<unsigned int>((dbValue >> 32U) & 0xffULL));
    HCCL_INFO("  resv=%u\n", static_cast<unsigned int>((dbValue >> 40U) & 0xffULL));
    HCCL_INFO("  xrcvld=%u\n", static_cast<unsigned int>((dbValue >> 48U) & 0x1ULL));
    HCCL_INFO("  vxlan=%u\n", static_cast<unsigned int>((dbValue >> 49U) & 0x1ULL));
    HCCL_INFO("  mtuShift=%u\n", static_cast<unsigned int>((dbValue >> 50U) & 0x7ULL));
    HCCL_INFO("  sgidIndex=%u\n", static_cast<unsigned int>((dbValue >> 53U) & 0x7fULL));
    HCCL_INFO("  subType=%u\n", static_cast<unsigned int>((dbValue >> 60U) & 0xfULL));
}

inline void PrintRoce3WqeEntry(const Roce3WqeEntry *wqe)
{
    PrintRoce3CtrlSeg(&wqe->ctrl);
    PrintRoce3TaskWqeSeg(&wqe->task);
    PrintRoce3WqeDataSeg(&wqe->data);
}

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
        dbEntry.dw0.bs.mtuShift     = 4;                        // Now Default mtu 4096
        dbEntry.dw0.bs.cos          = 0x7;

        dbAddr  = sqContext_->dbVa;
        dbValue = dbEntry.dw0.db_value;

        PrintRoce3Doorbell(dbAddr, dbValue);

        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 Build Doorbell OK. ", __func__);
        return HCCL_SUCCESS;
    }

    HcclResult BuildCqDoorbell(u64 &dbAddr, u64 &dbValue) override
    {
        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 Build CqDoorbell start. ", __func__);

        if (cqDbFlush_) {
            HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 Build CqDoorbell dbAddr %lu, dbValue %lu. ", __func__, dbAddr, dbValue);
            dbAddr  = cqContext_->dbVa;
            dbValue = Htonl32(cqHead_ & ROCE_CQ_UPDATE_CI_MASK);
        } else {
            HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 No Need CqDoorbell Now. ", __func__);
            dbAddr  = 0;
            dbValue = 0;
        }

        cqDbFlush_ = false;

        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 Build CqDoorbell OK. ", __func__);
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

        PrintRoce3WqeEntry(&wqe);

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

        PrintRoce3WqeEntry(&wqe);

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

    HcclResult WriteInvalidWqebb(uint32_t nextIdx) override
    {
        const uint32_t sqDepth = sqContext_->depth;
        const uint32_t sqMask = sqDepth - 1U;
        uint8_t ownerSl = ((nextIdx & sqDepth) == 0) ? 0xff : 0x7f;

        auto *dst = reinterpret_cast<void *>(
            sqContext_->sqVa + static_cast<uint64_t>(nextIdx & sqMask) * sqContext_->wqeSize);

        auto ret = memcpy_sp(dst, sizeof(ownerSl), &ownerSl, sizeof(ownerSl));
        if (UNLIKELY(ret != 0)) {
            THROW<InternalException>(
                StringFormat("[Rdma1825Ops::%s] write invalid wqebb failed, ret = %d", __func__, ret));
        }
        return HCCL_SUCCESS;
    }

    int32_t PollCqImpl(int32_t numEntries, std::vector<int32_t> &errList)
    {
        int32_t pollNum = 0;
        int32_t ret = CQ_POLL_ERROR;

        while (pollNum < numEntries) {
            ret = PollOne(errList);
            if (ret != CQ_POLL_SUCCESS) {
                if (ret == CQ_EMPTY) {
                    HCCL_INFO("[Rdma1825Ops::%s][Poll cq] CQ empty.", __func__);
                } else {
                    HCCL_ERROR("[Rdma1825Ops::%s][Poll cq] Poll CQ error, ret: %d", __func__, ret);
                }
                break;
            }

            ++pollNum;
        }

        if ((pollNum != 0) || (ret == CQ_POLL_ERROR)) {
            // Need to flush Cq DB
            cqDbFlush_ = true;
        }

        return (ret == CQ_POLL_ERROR) ? ret : pollNum;
    }

private:
    HcclResult FillCtrlSeg(Roce3WqeEntry *wqe, const Roce3PostSendParams &params) const
    {
        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 FillCtrlSeg start", __func__);

        // 赋值本wqe的owner
        uint8_t owner       = (sqHead_ & (sqContext_->depth)) == 0 ? 0 : 1;
        wqe->ctrl.owner_sl  = (owner << ROCE_WQE_OWNERBIT_SHIFT) | ROCE_WQE_CTRL_VALUE;

        // 不产生cqe + task字段的长度
        wqe->ctrl.df_tsl    = 1U << ROCE_SQ_SIGNAL_SHIFT | ROCE_SQ_VA_VALUE;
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
        wqe->task.tskSeg.value      = Htonl32(wqe->task.tskSeg.value);

        wqe->task.dataLen   = Htonl32(params.loc.GetSize());
        wqe->task.immData   = 0;
        wqe->task.dw3.value = (params.opCode == static_cast<uint32_t>(ROCE3_OPCODE::ROCE_OPCODE_RDMA_READ) ? Htonl32(ROCE_WQE_TASK_SEG_LAST_EXT_LEN) : 0);
        wqe->task.va        = Htonll64(params.rmt.GetAddr());
        wqe->task.rkey      = Htonl32(params.rmt.GetRkey());
        wqe->task.ulp       = Htonl32(params.loc.GetLkey() & 0xffff);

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
        wqe->data.leKey     = Htonl32((params.loc.GetLkey() & (~ROCE_WQE_NEXT_SGE_INVALID)) | ROCE_WQE_NEXT_SGE_INVALID);  // 当前sge就是最后一个
        wqe->data.rLen      = Htonl32(params.loc.GetSize());

        HCCL_INFO("[Rdma1825Ops::%s] Hcomm RDMA 1825 FillDataSeg OK", __func__);
        return HCCL_SUCCESS;
    }

    int32_t PollOne(std::vector<int32_t> &errList)
    {
        bool need_poll = true;
        while (need_poll) {
            Roce3CqeEntry *rcqe = NULL;
            rcqe = Roce3GetOneCqe(cqHead_);
            if (rcqe == NULL) {
                HCCL_INFO("[Rdma1825Ops::%s][Poll cq] CQ Is Empty, return CQ_EMPTY. ", __func__);
                return CQ_EMPTY;
            }

            ++cqHead_;

            uint32_t cqe_type = (rcqe->op_sr_wqebb >> ROCE_CQE_OPCODE_SHIFT) & ROCE_CQE_OPCODE_MASK;
            // 存在错误
            if (cqe_type == ROCE_CQE_ERR) {
                const uint32_t syndrome = static_cast<uint32_t>(rcqe->syndrome);
                const uint32_t ownerIdQpn = rcqe->owner_id_qpn;
                const uint32_t cqeErrCode = (ownerIdQpn >> 20U) & 0xfU;
                
                HCCL_INFO("[Rdma1825Ops::%s][Poll cq] CQE error, syndrome[%u], cqeErrCode[%u], wqeCounter[%u]",
                    __func__, syndrome, cqeErrCode, static_cast<uint32_t>(rcqe->wqe_counter));

                // 后续优化为具体ErrorCode
                int32_t ERROR_CODE = 1;
                errList.push_back(ERROR_CODE);
                return CQ_POLL_ERROR;
            }

            HCCL_INFO("[Rdma1825Ops::%s][Poll cq] CQ Is OK, return CQ_POLL_SUCCESS. ", __func__);
            need_poll = false;
        }

        return CQ_POLL_SUCCESS;
    }

    Roce3CqeEntry* Roce3GetOneCqe(uint32_t consIndex)
    {
        auto cqeSize = 64;
        uint32_t cqeMask = 2047;
        HCCL_INFO("[Rdma1825Ops::%s][Poll cq] cqe cqeMask [%u] ", __func__, cqeMask);
        uint32_t cqeSlot = consIndex & cqeMask;
        auto cqeAddr = reinterpret_cast<Roce3CqeEntry *>(
            reinterpret_cast<uint8_t *>(cqContext_->cqVa) + static_cast<size_t>(cqeSlot * cqeSize));

        auto ret = memcpy_sp(&cqeReadback_, sizeof(cqeReadback_), cqeAddr, sizeof(cqeReadback_));
        if (UNLIKELY(ret != 0)) {
            THROW<InternalException>(StringFormat("[Rdma1825Ops::%s] memcpy_sp cqe failed, ret = %d", __func__, ret));
        }

        uint32_t directOpSrWqebb = cqeAddr->op_sr_wqebb;
        uint32_t directOwnerIdQpn = cqeAddr->owner_id_qpn;
        uint32_t directCqeType = (directOpSrWqebb >> ROCE_CQE_OPCODE_SHIFT) & ROCE_CQE_OPCODE_MASK;

        uint32_t opSrWqebb = cqeReadback_.op_sr_wqebb;
        uint32_t ownerIdQpn = cqeReadback_.owner_id_qpn;
        uint32_t cqeType = (opSrWqebb >> ROCE_CQE_OPCODE_SHIFT) & ROCE_CQE_OPCODE_MASK;

        HCCL_INFO("[Rdma1825Ops::%s][Poll cq] cqe readback, consIndex[%u], slot[%u], cqVa[0x%llx], cqeAddr[0x%llx]",
            __func__, consIndex, cqeSlot, static_cast<unsigned long long>(cqContext_->cqVa),
            reinterpret_cast<unsigned long long>(cqeAddr));
        HCCL_INFO("[Rdma1825Ops::%s][Poll cq] cqe direct, owner_id_qpn[%u], op_sr_wqebb[%u], type[%u]",
            __func__, directOwnerIdQpn, directOpSrWqebb, directCqeType);
        HCCL_INFO("[Rdma1825Ops::%s][Poll cq] cqe copy, owner_id_qpn[%u], op_sr_wqebb[%u], type[%u], syndrome[%u], wqeCounter[%u]",
            __func__, ownerIdQpn, opSrWqebb, cqeType,
            static_cast<uint32_t>(cqeReadback_.syndrome), static_cast<uint32_t>(cqeReadback_.wqe_counter));

        if (cqeType == ROCE_CQE_INVALID) {
            HCCL_INFO("[Rdma1825Ops::%s][Poll cq] Hcomm RDMA 1825 Get One Invalid CQE. ", __func__);
            return NULL;
        }

        uint32_t calHwOwner = static_cast<uint32_t>((consIndex & (cqContext_->cqDepth + ROCE_CQE_MAX_GEN_NUM)) == 0);
        uint32_t curCqeOwner = !((ownerIdQpn & (1U << ROCE_CQE_OWNERBIT_SHIFT)) == 0);
        HCCL_INFO("[Rdma1825Ops::%s][Poll cq] calHwOwner[%u], calHwOwner[%u], cqContext_->cqDepth[%u], consIndex[%u]",
            calHwOwner, curCqeOwner, cqContext_->cqDepth, consIndex);
        if ((calHwOwner ^ curCqeOwner) == 0) {
            HCCL_INFO("[Rdma1825Ops::%s][Poll cq] CQE owner not ready, calHwOwner[%u], curCqeOwner[%u].",
                __func__, calHwOwner, curCqeOwner);
            return NULL;
        }

        return &cqeReadback_;
    }

    Roce3CqeEntry cqeReadback_{};
};

}
#endif // RDMA_VENDOR_1825_OPS_H