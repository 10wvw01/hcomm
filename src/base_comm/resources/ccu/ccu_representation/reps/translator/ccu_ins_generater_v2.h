/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * Description: ccu representation base header file
 * Create: 2026-03-18
 */
#ifndef CCU_INS_GENERATER_V2
#define CCU_INS_GENERATER_V2

#include <iostream>
#include <string>
#include "ccu_ins_generater_base.h"

namespace hcomm {

namespace CcuRep {

class CcuInsGeneraterV2 : public CcuInsGeneraterBase {
public:
    CcuInsGeneraterV2() {}

    // 虚析构函数，确保派生类对象正确析构
    virtual ~CcuInsGeneraterV2() = default;

    // data
    void CcuRepBufLocReadTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepBufLocRead* repBufLocRead, const TransDep &dep) override;
    void CcuRepBufLocWriteTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepBufLocWrite* repBufLocWrite, const TransDep &dep) override;
    void CcuRepBufReadTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepBufRead* repBufRead, const TransDep &dep) override;
    void CcuRepBufReduceTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepBufReduce* ccuRepBufReduce) override;
    void CcuRepBufWriteTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepBufWrite* ccuRepBufWrite, const TransDep &dep) override;
    void CcuRepLocCpyTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepLocCpy* ccuRepLocCpy, const TransDep &dep) override;
    void CcuRepReadTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepRead* repRemMem) override;
    void CcuRepRemMemTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepRemMem* repRemMem) override;
    void CcuRepWriteTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepWrite* repWrite) override;
    HcclResult CcuRepWriteWithArriveNotifyTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepWriteWithArriveNotify* repWriteNotify) override;

    // sync
    void CcuRepLocRecordEventTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepLocRecordEvent* ccuRepLocRecordEvent) override;
    void CcuRepLocWaitEventTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepLocWaitEvent* ccuRepLocWaitEvent) override;
    void CcuRepLocWaitNotifyTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepLocWaitNotify* ccuRepLocWaitNotify) override;
    void CcuRepRecordSharedNotifyTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepRecordSharedNotify* ccuRepRecordSharedNotify, const TransDep &dep) override;
    void CcuRepRemWaitSemTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepRemWaitSem* cuRepRemWaitSem) override;
    void CcuRepRemPostVarTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepRemPostVar* ccuRepRemPostVar) override;
    void CcuRepRemPostSemTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepRemPostSem* ccuRepRemPostSem, const TransDep &dep) override;
    HcclResult CcuRepRecordExpectCountTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepRecordExpectCount* ccuRepRecordExpectCount, const TransDep &dep) override;
    HcclResult CcuRepWaitAllPeersArriveNotifyTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepWaitAllPeersArriveNotify* ccuRepWaitNotify, const TransDep &dep) override;

    // logical
    HcclResult CcuRepAndTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepAnd* ccuRepAnd, const TransDep &dep) override;
    HcclResult CcuRepNotTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepNot* ccuRepNot, const TransDep &dep) override;
    HcclResult CcuRepOrTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepOr* ccuRepOr, const TransDep &dep) override;
    HcclResult CcuRepXorTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepXor* ccuRepXor, const TransDep &dep) override;

    // shift
    HcclResult CcuRepShLTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepShL* ccuRepShL, const TransDep &dep) override;
    HcclResult CcuRepShRTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepShR* ccuRepShR, const TransDep &dep) override;

    // arithmetic
    void CcuRepAddTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepAdd* ccuRepAdd, const TransDep &dep) override;
    void CcuRepAssignTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepAssign* ccuRepAssign, const TransDep &dep) override;
    void CcuRepMulTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepMul* ccuRepMul) override;
    void CcuRepSubTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepSub* ccuRepSub) override;

    // control
    HcclResult CcuRepFuncBlockTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &instrId, CcuRepFuncBlock* funcBlockPtr,
        const TransDep &dep, uint32_t step) override;
    HcclResult CcuRepFuncCallTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepFuncCall* funcCallPtr, const TransDep &dep) override;
    HcclResult CcuRepJumpTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJump* jumpPtr, const TransDep &dep) override;
    HcclResult CcuRepJumpNETranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJumpNE* jumpNEPtr, const TransDep &dep) override;
    HcclResult CcuRepJumpEQTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJumpEQ* jumpEQPtr, const TransDep &dep) override;
    HcclResult CcuRepJumpLETranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJumpLE* jumpLEPtr, const TransDep &dep) override;
    HcclResult CcuRepJumpGETranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJumpGE* jumpGEPtr, const TransDep &dep) override;
    HcclResult CcuRepJumpGTTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJumpGT* jumpGTPtr, const TransDep &dep) override;
    HcclResult CcuRepJumpLTTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJumpLT* jumpLTPtr, const TransDep &dep) override;
    
    // loop
    // HcclResult CcuRepLoopTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepLoop* loopPtr) override;
    // HcclResult CcuRepLoopCallTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepLoopCall* loopCallPtr, const TransDep &dep) override;
    // HcclResult CcuRepLoopGroupTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepLoopGroup* loopGroupPtr,
    //     const TransDep &dep, uint32_t loopInsInterv) override;
    // HcclResult CcuRepSetLoopTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepSetLoop* setLoopPtr) override;
    
    // common
    HcclResult CcuRepLoadTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepLoad* loadPtr, const TransDep &dep) override;
    HcclResult CcuRepLoadVarTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepLoadVar* loadVarPtr, const TransDep &dep) override;
    HcclResult CcuRepLoadArgTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepLoadArg* loadArgPtr, const TransDep &dep) override;
    HcclResult CcuRepNopTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepNop* nopPtr, const TransDep &dep) override;
    HcclResult CcuRepStoreTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepStore* storePtr, const TransDep &dep) override;
    HcclResult CcuRepStoreVarTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepStoreVar* storeVarPtr, const TransDep &dep) override;
    HcclResult CcuRepClearAllPeersArriveNotifyTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepClearAllPeersArriveNotify* clearNotifyPtr, const TransDep &dep) override;

    uint32_t GetInstrCount(CcuRepType repType) override;

    HcclResult PrepareConstValue(const CcuRepBase* repPtr, const TransDep &dep, CcuKernel *ccuKernel) override;

private:
    HcclResult CcuRepJumpTranslateV2Base(CcuInstr *&curInstr, uint16_t &curInstrId, CcuRepJumpBase* jumpBasePtr,
                                        uint64_t expected, const Variable &condition, const Variable &expectedVar,
                                        ConditionType condType);
    // needtodo locMemToLocMem 申请中转MStmp

    std::unordered_map<CcuRepType, uint32_t> repTypeInstrCount = {
        {CcuRepType::READ, 1},
        {CcuRepType::WRITE, 1},
        {CcuRepType::REM_MEM, 2},
        {CcuRepType::BUF_READ, 1},
        {CcuRepType::LOCAL_CPY, 1},
        {CcuRepType::LOCAL_REDUCE, 1},
        {CcuRepType::BUF_WRITE, 1},
        {CcuRepType::BUF_REDUCE, 1},
        {CcuRepType::BUF_LOC_READ, 1},
        {CcuRepType::BUF_LOC_WRITE, 1},

        {CcuRepType::LOC_RECORD_EVENT, 1},
        {CcuRepType::LOC_WAIT_EVENT, 1},
        {CcuRepType::LOC_WAIT_NOTIFY, 1},
        {CcuRepType::RECORD_SHARED_NOTIFY, 1},
        {CcuRepType::REM_POST_SEM, 1},
        {CcuRepType::REM_POST_VAR, 1},
        {CcuRepType::REM_WAIT_SEM, 1},

        {CcuRepType::ASSIGN, 1},
        {CcuRepType::ADD, 1},
        {CcuRepType::MUL, 1},
        {CcuRepType::SUB, 1},

        {CcuRepType::FUNC_BLOCK, 11},
        {CcuRepType::FUNC_CALL, 13},
        {CcuRepType::JUMP, 2},
        {CcuRepType::JUMP_NE, 3},
        {CcuRepType::JUMP_EQ, 3},
        {CcuRepType::LOOP, 1},
        {CcuRepType::LOOPGROUP, 1},
        {CcuRepType::SET_LOOP, 1},

        {CcuRepType::LOAD, 3},
        {CcuRepType::LOAD_VAR, 3},
        {CcuRepType::LOAD_ARG, 1},
        {CcuRepType::STORE, 3},
        {CcuRepType::STORE_VAR, 3},

        {CcuRepType::WRITE_WITH_ARRIVE_NOTIFY, 1},
        {CcuRepType::CLEAR_ALL_ARRIVE_NOTIFY, 1},
        {CcuRepType::RECORD_EXPECT_COUNT, 1},
        {CcuRepType::WAIT_ALL_PEERS_ARRIVE_NOTIFY, 1}
    };
};
}
}

#endif