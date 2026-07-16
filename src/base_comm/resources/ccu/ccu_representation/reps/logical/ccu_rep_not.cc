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

CcuRepNot::CcuRepNot(const Variable &varC, const Variable &varB, CcuInsGeneraterBase* insGenPtr)
    : subType(NotSubType::VAR_EQUALS_NOT_VAR), varB(varB), varC(varC), insGenPtr(insGenPtr)
{
    type       = CcuRepType::NOT;
    instrCount = insGenPtr->GetInstrCount(type);
}

bool CcuRepNot::Translate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, const TransDep &dep)
{
    this->instrId = curInstrId;
    translated    = true;
    instrCount = insGenPtr->GetInstrCount(type);
    insGenPtr->CcuRepNotTranslate(ccuKernel, instr, this, dep);
    curInstrId += instrCount;
    return translated;
}

std::string CcuRepNot::Describe()
{
    switch (subType) {
        case NotSubType::VAR_EQUALS_NOT_VAR: {
            return Hccl::StringFormat("Variable[%u] = ~Variable[%u]", varC.Id(), varB.Id());
        }
        default: {
            return Hccl::StringFormat("Invalid Not");
        }
    }
}

}; // namespace CcuRep
}; // namespace hcomm