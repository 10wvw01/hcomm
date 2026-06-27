/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2025-2025. All rights reserved.
 * Description: ccu representation base header file
 * Create: 2025-02-18
 */

#ifndef HCOMM_CCU_REPRESENTATION_SUB_H
#define HCOMM_CCU_REPRESENTATION_SUB_H

#include "ccu_rep_base_v1.h"
#include "ccu_datatype_v1.h"

namespace hcomm {
namespace CcuRep {

class CcuRepSub : public CcuRepBase {
public:
    explicit CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Variable &varC, const Variable &varA, const Variable &varB);
    explicit CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Variable &varC, const Variable &varA, uint16_t immedB);
    explicit CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Variable &varA, const Variable &varB);
    explicit CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Variable &varA, uint16_t immedB);

    explicit CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Address &addrC, const Address &addrA, const Variable &varB);
    explicit CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Address &addrC, const Address &addrA, const uint16_t immedB);
    explicit CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Address &addrA, const Variable &varB);
    explicit CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Address &addrA, const uint16_t immedB);

    explicit CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Address &addrC, const Variable &varA, const uint16_t immedB);
    explicit CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Variable &varC, const Address &addrA, const uint16_t immedB);

    bool          Translate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &instrId, const TransDep &dep) override;
    std::string   Describe() override;
    Address     GetAddrA();
    Address     GetAddrB();
    Address     GetAddrC();
    Variable    GetVarA();
    Variable    GetVarB();
    Variable    GetVarC();
    uint16_t    GetImmedB();
    MinusSubType  GetSubType();
private:
    void SetCommonInfo();
    CcuInsGeneraterBase* insGenPtr{nullptr};
    MinusSubType subType{MinusSubType::INVALID};

    Variable varA;
    Variable varB;
    Variable varC;

    Address addrA;
    Address addrB;
    Address addrC;

    uint16_t immedB{0};
};

}; // namespace CcuRep
}; // namespace hcomm
#endif // HCOMM_CCU_REPRESENTATION_SUB_H