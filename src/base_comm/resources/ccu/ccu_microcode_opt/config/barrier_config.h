/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef CCU_MICROCODE_OPT_BARRIER_CONFIG_H
#define CCU_MICROCODE_OPT_BARRIER_CONFIG_H

#include <cstdint>

#include "ccu_microcode_v1.h"

namespace hcomm {
namespace CcuOpt {

// V2 microcode opcode 常量, 汇总自 ccu_microcode_v2_.cc.
namespace InstrCodeV2 {
constexpr uint16_t LOAD_TYPE   = 0x0;
constexpr uint16_t CTRL_TYPE   = 0x1;
constexpr uint16_t TRANS_TYPE  = 0x2;
constexpr uint16_t REDUCE_TYPE = 0x3;

// LOAD_TYPE
constexpr uint16_t LOADSQEARGSTOX_CODE = 0x1;
constexpr uint16_t LOADIMDTOX_CODE     = 0x2;
constexpr uint16_t LOADSTOREX_CODE     = 0x6;   // (预留, 当前 v2 未生成)
constexpr uint16_t STOREX_CODE         = 0x7;   // (预留)
constexpr uint16_t CLEARX_CODE         = 0x8;
constexpr uint16_t NOP_CODE            = 0x9;
constexpr uint16_t LOAD_CODE           = 0xA;
constexpr uint16_t STORE_CODE          = 0xB;
constexpr uint16_t ADD_CODE            = 0xD;
constexpr uint16_t SUB_CODE            = 0xE;
constexpr uint16_t MUL_CODE            = 0xF;
constexpr uint16_t AND_CODE            = 0x10;
constexpr uint16_t OR_CODE             = 0x11;
constexpr uint16_t NOT_CODE            = 0x12;
constexpr uint16_t XOR_CODE            = 0x13;
constexpr uint16_t SHL_CODE            = 0x14;
constexpr uint16_t SHR_CODE            = 0x15;
constexpr uint16_t POPCNT_CODE         = 0x16;

// CTRL_TYPE
constexpr uint16_t LOOP_CODE       = 0x0;
constexpr uint16_t LOOPGROUP_CODE  = 0x1;
constexpr uint16_t SETCKBIT_CODE   = 0x2;
constexpr uint16_t CLEARCKBIT_CODE = 0x4;
constexpr uint16_t JMP_CODE        = 0x5;
constexpr uint16_t WAIT_CODE       = 0x7;
constexpr uint16_t FENCE_CODE      = 0x8;

// TRANS_TYPE
constexpr uint16_t TRANSLOCMEMTOLOCMS_CODE  = 0x0;
constexpr uint16_t TRANSLOCMSTOLOCMEM_CODE  = 0x2;
constexpr uint16_t TRANSLOCMSTOLOCMS_CODE   = 0x5;
constexpr uint16_t TRANSLOCMEMTOLOCMEM_CODE = 0x6;
constexpr uint16_t TRANSMEM_CODE            = 0x10;
constexpr uint16_t SYNCWTX_CODE             = 0xD;
constexpr uint16_t SYNCATX_CODE             = 0xE;

// REDUCE_TYPE
constexpr uint16_t REDUCE_ADD_CODE = 0x0;
constexpr uint16_t REDUCE_MAX_CODE = 0x1;
constexpr uint16_t REDUCE_MIN_CODE = 0x2;
} // namespace InstrCodeV2

// V2 中一条指令是否为"指令本身即屏障"的类型
// (Jmp / SetCKE / ClearCKE / Loop / LoopGroup / Wait / Fence).
inline bool IsAlwaysBarrierV2(const CcuRep::CcuInstr &instr)
{
    using namespace InstrCodeV2;
    if (instr.header.type != CTRL_TYPE) {
        return false;
    }
    switch (instr.header.code) {
        case LOOP_CODE:
        case LOOPGROUP_CODE:
        case SETCKBIT_CODE:
        case CLEARCKBIT_CODE:
        case JMP_CODE:
        case WAIT_CODE:
        case FENCE_CODE:
            return true;
        default:
            return false;
    }
}

// 给定一条 V2 microcode, 返回它的 (setCKEId, waitCKEId).
// 对没有这些字段的指令, 返回 (0, 0).
inline void ExtractCkeFieldsV2(const CcuRep::CcuInstr &instr, uint16_t &setCKEId, uint16_t &waitCKEId)
{
    using namespace InstrCodeV2;
    using namespace hcomm::CcuRep;

    setCKEId  = 0;
    waitCKEId = 0;

    if (instr.header.type == CTRL_TYPE) {
        if (instr.header.code == SETCKBIT_CODE) {
            setCKEId  = instr.v2.setCKE.setCKEId;
            waitCKEId = instr.v2.setCKE.waitCKEId;
        } else if (instr.header.code == CLEARCKBIT_CODE) {
            waitCKEId = instr.v2.clearCKE.waitCKEId;
        }
        // Loop / LoopGroup / Jmp / Wait / Fence 不带 setCKE / waitCKE 字段.
        return;
    }

    if (instr.header.type == LOAD_TYPE) {
        switch (instr.header.code) {
            case LOADSQEARGSTOX_CODE: setCKEId = instr.v2.loadSqeArgsToX.setCKEId; break;
            case LOADIMDTOX_CODE:     setCKEId = instr.v2.loadImdToX.setCKEId;     break;
            case CLEARX_CODE:         setCKEId = instr.v2.clearX.setCKEId;         break;
            case LOAD_CODE:           setCKEId = instr.v2.load.setCKEId;           break;
            case STORE_CODE:          setCKEId = instr.v2.store.setCKEId;          break;
            case ADD_CODE:
            case SUB_CODE:
            case MUL_CODE:
            case AND_CODE:
            case OR_CODE:
            case NOT_CODE:
            case XOR_CODE:
            case SHL_CODE:
            case SHR_CODE:
            case POPCNT_CODE:
                setCKEId = instr.v2.operate.setCKEId;
                break;
            default: break;
        }
        return;
    }

    if (instr.header.type == TRANS_TYPE) {
        switch (instr.header.code) {
            case TRANSLOCMEMTOLOCMS_CODE:  setCKEId = instr.v2.transLocMemToLocMS.setCKEId;  break;
            case TRANSLOCMSTOLOCMEM_CODE:  setCKEId = instr.v2.transLocMSToLocMem.setCKEId;  break;
            case TRANSLOCMSTOLOCMS_CODE:   setCKEId = instr.v2.transLocMSToLocMS.setCKEId;   break;
            case TRANSLOCMEMTOLOCMEM_CODE: setCKEId = instr.v2.transLocMemToLocMem.setCKEId; break;
            case TRANSMEM_CODE:            setCKEId = instr.v2.transMem.setCKEId;            break;
            case SYNCWTX_CODE:             setCKEId = instr.v2.syncWtX.setCKEId;             break;
            case SYNCATX_CODE:             setCKEId = instr.v2.syncAtX.setCKEId;             break;
            default: break;
        }
        return;
    }

    if (instr.header.type == REDUCE_TYPE) {
        setCKEId = instr.v2.reduce.setCKEId;
        return;
    }
}

// 隐式 CKE 屏障: 指令带非零 setCKEId 或 waitCKEId. SetCKE / ClearCKE / Wait 本身已被
// IsAlwaysBarrierV2 兜底, 此处主要捕获 Load / Trans / Reduce 中的同步语义.
inline bool IsImplicitCkeBarrierV2(const CcuRep::CcuInstr &instr)
{
    uint16_t setCkeId  = 0;
    uint16_t waitCkeId = 0;
    ExtractCkeFieldsV2(instr, setCkeId, waitCkeId);
    return setCkeId != 0 || waitCkeId != 0;
}

// 综合判定: 当前指令是否为调度屏障 (自身位置不变 + 前后不允许跨越搬移).
inline bool IsSchedulingBarrierV2(const CcuRep::CcuInstr &instr)
{
    return IsAlwaysBarrierV2(instr) || IsImplicitCkeBarrierV2(instr);
}

} // namespace CcuOpt
} // namespace hcomm

#endif // CCU_MICROCODE_OPT_BARRIER_CONFIG_H
