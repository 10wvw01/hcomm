/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2025-2025. All rights reserved.
 * Description: ccu representation implementation file
 * Create: 2025-07-28
 */
#include "ccu_rep_v1.h"
#include "string_util.h"
#include "exception_util.h"
#include "ccu_api_exception.h"
#include "ccu_ins_generater_v1.h"
#include "ccu_ins_generater_v2.h"
#include "ccu_kernel.h"
namespace hcomm {
namespace CcuRep {

CcuRepAnd::CcuRepAnd(const Variable &varC, const Variable &varA, const Variable &varB, CcuInsGeneraterBase* insGenPtr)
    : subType(AndSubType::VAR_AND_VAR_TO_VAR), varA(varA), varB(varB), varC(varC), insGenPtr(insGenPtr)
{
    type       = CcuRepType::AND;
    instrCount = insGenPtr->GetInstrCount(type);
}

CcuRepAnd::CcuRepAnd(const Variable &varC, const Variable &varB, CcuInsGeneraterBase* insGenPtr)
    : subType(AndSubType::SELF_AND_VAR_VARIABLE), varB(varB), varC(varC), insGenPtr(insGenPtr)
{
    type       = CcuRepType::AND;
    instrCount = insGenPtr->GetInstrCount(type);
}

bool CcuRepAnd::Translate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, const TransDep &dep)
{
    this->instrId = curInstrId;
    translated    = true;
    instrCount = insGenPtr->GetInstrCount(type);
    insGenPtr->CcuRepAndTranslate(ccuKernel, instr, this, dep);
    curInstrId += instrCount;
    return translated;
}

std::string CcuRepAnd::Describe()
{
    switch (subType) {
        case AndSubType::VAR_AND_VAR_TO_VAR: {
            return Hccl::StringFormat("Variable[%u] = Variable[%u] & Variable[%u]", varC.Id(), varA.Id(), varB.Id());
        }
        case AndSubType::SELF_AND_VAR_VARIABLE: {
            return Hccl::StringFormat("Variable[%u] &= Variable[%u]", varC.Id(), varB.Id());
        }
        default: {
            return Hccl::StringFormat("Invalid And");
        }
    }
}

}; // namespace CcuRep
}; // namespace hcomm