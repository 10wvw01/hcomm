/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2025-2025. All rights reserved.
 * Description: ccu representation base header file
 * Create: 2025-07-28
 */

#ifndef HCCL_CCU_REPRESENTATION_OR_H
#define HCCL_CCU_REPRESENTATION_OR_H

#include "ccu_rep_base_v1.h"
#include "ccu_datatype_v1.h"

namespace hcomm {
namespace CcuRep {

class CcuRepOr : public CcuRepBase {
public:
    explicit CcuRepOr(const Variable &varC, const Variable &varA, const Variable &varB, CcuInsGeneraterBase* insGenPtr);
    explicit CcuRepOr(const Variable &varC, const Variable &varB, CcuInsGeneraterBase* insGenPtr);
    bool Translate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, const TransDep &dep) override;
    Variable GetVarA()
    {
        return varA;
    }
    Variable GetVarB()
    {
        return varB;
    }

    Variable GetVarC()
    {
        return varC;
    }

    OrSubType GetSubType()
    {
        return subType;
    }

    std::string Describe() override;

private:
    OrSubType subType{OrSubType::INVALID};

    Variable varA;
    Variable varB;
    Variable varC;

    CcuInsGeneraterBase* insGenPtr{nullptr};
};

}; // namespace CcuRep
}; // namespace hcomm
#endif // HCCL_CCU_REPRESENTATION_OR_H