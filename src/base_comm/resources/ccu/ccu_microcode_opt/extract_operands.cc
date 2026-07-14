/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * Description: Operand extraction for V2 microcode.
 */

#include "extract_operands.h"

#include "config/barrier_config.h"

namespace hcomm {
namespace CcuOpt {

namespace {

inline void AddRead(std::vector<RegOperand> &out, RegType type, uint16_t regId)
{
    if (regId == 0 && type == RegType::CKE) {
        // CKE id == 0 表示"无 CKE" (SetCKE/ClearCKE 允许通过参数 0 关闭 wait),
        // 屏障机制已经把真实 CKE 同步的场景兜底, 这里不再当作读.
        return;
    }
    out.push_back(RegOperand{type, regId, /*isDef=*/false});
}

inline void AddWrite(std::vector<RegOperand> &out, RegType type, uint16_t regId)
{
    if (regId == 0 && type == RegType::CKE) {
        return;
    }
    out.push_back(RegOperand{type, regId, /*isDef=*/true});
}

// V2 中绝大多数指令都携带 setCKEId 字段, 提取为一次 def.
// 对 SetCKE 等本身写 CKE 的指令, 由 caller 单独处理.
inline void AddSetCkeIfAny(std::vector<RegOperand> &out, const CcuRep::CcuInstr &instr)
{
    uint16_t setCke  = 0;
    uint16_t waitCke = 0;
    ExtractCkeFieldsV2(instr, setCke, waitCke);
    // 只提取 setCKE 作为 def; waitCKE 只在 SetCKE / ClearCKE / Wait 上出现,
    // 那三条已经是屏障, 不需要另外表达读依赖.
    if (setCke != 0) {
        AddWrite(out, RegType::CKE, setCke);
    }
}

void ExtractLoadType(std::vector<RegOperand> &out, const CcuRep::CcuInstr &instr)
{
    using namespace InstrCodeV2;
    switch (instr.header.code) {
        case LOADSQEARGSTOX_CODE:
            AddWrite(out, RegType::XN, instr.v2.loadSqeArgsToX.xnId);
            break;
        case LOADIMDTOX_CODE:
            AddWrite(out, RegType::XN, instr.v2.loadImdToX.xnId);
            break;
        case LOADSTOREX_CODE:
            // Xd = *Xs, *Xdo = Xso (读改写形式), 保守全部当作读写.
            AddRead(out, RegType::XN, instr.v2.loadStoreX.xsId);
            AddRead(out, RegType::XN, instr.v2.loadStoreX.xsoId);
            AddRead(out, RegType::XN, instr.v2.loadStoreX.xdoId);
            AddWrite(out, RegType::XN, instr.v2.loadStoreX.xdId);
            break;
        case CLEARX_CODE:
            // ClearX 语义为把指定 Xn / Xm 清零, 两者都是 def.
            AddWrite(out, RegType::XN, instr.v2.clearX.xnId);
            AddWrite(out, RegType::XN, instr.v2.clearX.xmId);
            break;
        case NOP_CODE:
            // 无寄存器操作数.
            break;
        case LOAD_CODE:
            AddRead(out, RegType::XN, instr.v2.load.xsId);
            AddRead(out, RegType::XN, instr.v2.load.xstId);
            AddRead(out, RegType::XN, instr.v2.load.xlId);
            AddWrite(out, RegType::XN, instr.v2.load.xdId);
            break;
        case STORE_CODE:
            AddRead(out, RegType::XN, instr.v2.store.xdId);
            AddRead(out, RegType::XN, instr.v2.store.xdtId);
            AddRead(out, RegType::XN, instr.v2.store.xsId);
            AddRead(out, RegType::XN, instr.v2.store.xlId);
            AddRead(out, RegType::XN, instr.v2.store.xhId);
            break;
        // Operator 系列: Add / Sub / Mul / And / Or / Xor / Shl / Shr / Popcnt
        // Xd = Xn @ Xm (parMode == 1) 或 Xd = Xn @ imm16 (parMode == 0);
        // Not / Popcnt 仅使用 Xn.
        case ADD_CODE:
        case SUB_CODE:
        case MUL_CODE:
        case AND_CODE:
        case OR_CODE:
        case XOR_CODE:
        case SHL_CODE:
        case SHR_CODE:
        case POPCNT_CODE: {
            AddWrite(out, RegType::XN, instr.v2.operate.xdId);
            AddRead(out, RegType::XN, instr.v2.operate.xnId);
            if (instr.v2.operate.parMode == 1) {
                AddRead(out, RegType::XN, instr.v2.operate.xmId);
            }
            break;
        }
        case NOT_CODE: {
            AddWrite(out, RegType::XN, instr.v2.operate.xdId);
            AddRead(out, RegType::XN, instr.v2.operate.xnId);
            break;
        }
        default:
            break;
    }
    AddSetCkeIfAny(out, instr);
}

void ExtractCtrlType(std::vector<RegOperand> &out, const CcuRep::CcuInstr &instr)
{
    using namespace InstrCodeV2;
    switch (instr.header.code) {
        case LOOP_CODE:
            // xmId = IterNum, xnId = Offset, xpId = ContextId; 三者都是 Xn 寄存器.
            AddRead(out, RegType::XN, instr.v2.loop.xmId);
            AddRead(out, RegType::XN, instr.v2.loop.xnId);
            AddRead(out, RegType::XN, instr.v2.loop.xpId);
            break;
        case LOOPGROUP_CODE:
            AddRead(out, RegType::XN, instr.v2.loopGroup.xnId);
            AddRead(out, RegType::XN, instr.v2.loopGroup.xmId);
            AddRead(out, RegType::XN, instr.v2.loopGroup.xpId);
            break;
        case SETCKBIT_CODE:
            // clearType==1 时, 硬件 wait 到 <waitCKEId, waitCKEMask> 后会自动清零该位,
            // 因此 waitCKEId 既是 use 也是 def; clearType==0 时只 wait 不清.
            // (waitCKEId==0 时 Add* 会被兜底丢弃, 无需额外分支.)
            AddRead(out, RegType::CKE, instr.v2.setCKE.waitCKEId);
            AddWrite(out, RegType::CKE, instr.v2.setCKE.setCKEId);
            if (instr.v2.setCKE.clearType == 1) {
                AddWrite(out, RegType::CKE, instr.v2.setCKE.waitCKEId);
            }
            break;
        case CLEARCKBIT_CODE:
            // 语义与 SetCKE 相同: clearType==1 表示 wait 完自动清零 waitCKEId.
            // 生产路径 (EventWait / NotifyWait) 走的正是这条: clearCKEId=0, clearType=1,
            // 真正的清零动作发生在 waitCKEId 上, 而不是 clearCKEId 通道.
            AddRead(out, RegType::CKE, instr.v2.clearCKE.waitCKEId);
            AddWrite(out, RegType::CKE, instr.v2.clearCKE.clearCKEId);
            if (instr.v2.clearCKE.clearType == 1) {
                AddWrite(out, RegType::CKE, instr.v2.clearCKE.waitCKEId);
            }
            break;
        case JMP_CODE:
            AddRead(out, RegType::XN, instr.v2.jmp.relTarInstrXnId);
            AddRead(out, RegType::XN, instr.v2.jmp.conditionXnId);
            AddRead(out, RegType::XN, instr.v2.jmp.expectedXnId);
            break;
        case WAIT_CODE:
            AddRead(out, RegType::XN, instr.v2.wait.conditionXnId);
            AddRead(out, RegType::XN, instr.v2.wait.expectedXnId);
            break;
        case FENCE_CODE:
            break;
        default:
            break;
    }
}

void ExtractTransType(std::vector<RegOperand> &out, const CcuRep::CcuInstr &instr)
{
    using namespace InstrCodeV2;
    switch (instr.header.code) {
        case TRANSLOCMEMTOLOCMS_CODE:
            AddRead(out, RegType::XN,  instr.v2.transLocMemToLocMS.xsId);
            AddRead(out, RegType::XN,  instr.v2.transLocMemToLocMS.xstId);
            AddRead(out, RegType::XN,  instr.v2.transLocMemToLocMS.xlId);
            AddRead(out, RegType::XN,  instr.v2.transLocMemToLocMS.xoId);
            AddWrite(out, RegType::MS, instr.v2.transLocMemToLocMS.msId);
            break;
        case TRANSLOCMSTOLOCMEM_CODE:
            AddRead(out, RegType::MS,  instr.v2.transLocMSToLocMem.msId);
            AddRead(out, RegType::XN,  instr.v2.transLocMSToLocMem.xdId);
            AddRead(out, RegType::XN,  instr.v2.transLocMSToLocMem.xdtId);
            AddRead(out, RegType::XN,  instr.v2.transLocMSToLocMem.xlId);
            AddRead(out, RegType::XN,  instr.v2.transLocMSToLocMem.xoId);
            break;
        case TRANSLOCMSTOLOCMS_CODE:
            AddRead(out, RegType::MS,  instr.v2.transLocMSToLocMS.mssId);
            AddRead(out, RegType::XN,  instr.v2.transLocMSToLocMS.xlId);
            AddRead(out, RegType::XN,  instr.v2.transLocMSToLocMS.xoId);
            AddWrite(out, RegType::MS, instr.v2.transLocMSToLocMS.msdId);
            break;
        case TRANSLOCMEMTOLOCMEM_CODE:
            AddRead(out, RegType::XN, instr.v2.transLocMemToLocMem.xdId);
            AddRead(out, RegType::XN, instr.v2.transLocMemToLocMem.xdtId);
            AddRead(out, RegType::XN, instr.v2.transLocMemToLocMem.xsId);
            AddRead(out, RegType::XN, instr.v2.transLocMemToLocMem.xstId);
            AddRead(out, RegType::XN, instr.v2.transLocMemToLocMem.xlId);
            // usedMSId / msNum 描述临时 MS 区段, 保守视作 read.
            AddRead(out, RegType::MS, instr.v2.transLocMemToLocMem.usedMSId);
            break;
        case TRANSMEM_CODE:
            AddRead(out, RegType::XN, instr.v2.transMem.xdId);
            AddRead(out, RegType::XN, instr.v2.transMem.xdtId);
            AddRead(out, RegType::XN, instr.v2.transMem.xsId);
            AddRead(out, RegType::XN, instr.v2.transMem.xstId);
            AddRead(out, RegType::XN, instr.v2.transMem.xlId);
            AddRead(out, RegType::XN, instr.v2.transMem.xcId);
            AddRead(out, RegType::XN, instr.v2.transMem.xnId);
            AddRead(out, RegType::XN, instr.v2.transMem.xntId);
            break;
        case SYNCWTX_CODE:
            AddRead(out, RegType::XN, instr.v2.syncWtX.xdId);
            AddRead(out, RegType::XN, instr.v2.syncWtX.xdtId);
            AddRead(out, RegType::XN, instr.v2.syncWtX.xsId);
            AddRead(out, RegType::XN, instr.v2.syncWtX.xcId);
            if (instr.v2.syncWtX.notifyValid != 0) {
                AddRead(out, RegType::XN, instr.v2.syncWtX.xnId);
                AddRead(out, RegType::XN, instr.v2.syncWtX.xntId);
            }
            break;
        case SYNCATX_CODE:
            AddRead(out, RegType::XN, instr.v2.syncAtX.xdId);
            AddRead(out, RegType::XN, instr.v2.syncAtX.xdtId);
            AddRead(out, RegType::XN, instr.v2.syncAtX.xsId);
            AddRead(out, RegType::XN, instr.v2.syncAtX.xcId);
            break;
        default:
            break;
    }
    AddSetCkeIfAny(out, instr);
}

void ExtractReduceType(std::vector<RegOperand> &out, const CcuRep::CcuInstr &instr)
{
    // ReduceAdd / ReduceMax / ReduceMin: MSA~MSH reduce to MSA, msId[0] 既读又写.
    uint16_t cntInInstr = instr.v2.reduce.count;
    // cntInInstr 是 "count - 2" 后存进去的, 实际 ms 数 = count_field + 2.
    uint16_t realCnt = (cntInInstr & 0x7) + 2;
    if (realCnt > CcuRep::CCU_REDUCE_MAX_MS) realCnt = CcuRep::CCU_REDUCE_MAX_MS;

    AddRead(out, RegType::MS,  instr.v2.reduce.msId[0]);
    AddWrite(out, RegType::MS, instr.v2.reduce.msId[0]);
    for (uint16_t i = 1; i < realCnt; ++i) {
        AddRead(out, RegType::MS, instr.v2.reduce.msId[i]);
    }
    AddRead(out, RegType::XN, instr.v2.reduce.XnIdLength);

    AddSetCkeIfAny(out, instr);
}

} // namespace

std::vector<RegOperand> ExtractOperandsV2(const CcuRep::CcuInstr &instr)
{
    using namespace InstrCodeV2;
    std::vector<RegOperand> out;
    out.reserve(8);
    switch (instr.header.type) {
        case LOAD_TYPE:   ExtractLoadType(out, instr);   break;
        case CTRL_TYPE:   ExtractCtrlType(out, instr);   break;
        case TRANS_TYPE:  ExtractTransType(out, instr);  break;
        case REDUCE_TYPE: ExtractReduceType(out, instr); break;
        default: break;
    }
    return out;
}

} // namespace CcuOpt
} // namespace hcomm
