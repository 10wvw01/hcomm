/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2025-2025. All rights reserved.
 * Description: ccu representation implementation file
 * Create: 2025-08-05
 */

#include "string_util.h"
#include "exception_util.h"
#include "ccu_api_exception.h"
#include "ccu_rep_v1.h"
#include "ccu_ins_generater_v1.h"
#include "ccu_ins_generater_v2.h"
#include "ccu_kernel.h"
namespace hcomm {
namespace CcuRep {

CcuRepShR::CcuRepShR(const Variable &varD, const Variable &varN, const Variable &varM, CcuInsGeneraterBase* insGenPtr)
    : subType(ShiftSubType::VAR_EQUALS_VAR_SHIFT_VAR), shiftType(ShiftType::LOGICAL_SHIFT), varN(varN), varM(varM),
      varD(varD), insGenPtr(insGenPtr)
{
    type       = CcuRepType::SHR;
    instrCount = insGenPtr->GetInstrCount(type);
}

CcuRepShR::CcuRepShR(const Variable &varD, const Variable &varM, CcuInsGeneraterBase* insGenPtr)
    : subType(ShiftSubType::VAR_SHIFT_ASSIGN_VAR), shiftType(ShiftType::LOGICAL_SHIFT), varM(varM), varD(varD), insGenPtr(insGenPtr)
{
    type       = CcuRepType::SHR;
    instrCount = insGenPtr->GetInstrCount(type);
}

CcuRepShR::CcuRepShR(const Address &addrD, const Variable &varN, const Variable &varM, CcuInsGeneraterBase *insGenPtr)
    : subType(ShiftSubType::ADDR_EQUALS_VAR_SHIFT_VAR), shiftType(ShiftType::LOGICAL_SHIFT), varN(varN), varM(varM),
      addrD(addrD), insGenPtr(insGenPtr)
{
    type       = CcuRepType::SHR;
    instrCount = insGenPtr->GetInstrCount(type);
}

CcuRepShR::CcuRepShR(const Address &addrD, const Variable &varM, CcuInsGeneraterBase *insGenPtr)
    : subType(ShiftSubType::ADDR_SHIFT_ASSIGN_VAR), shiftType(ShiftType::LOGICAL_SHIFT), varM(varM), addrD(addrD), insGenPtr(insGenPtr)
{
    type       = CcuRepType::SHR;
    instrCount = insGenPtr->GetInstrCount(type);
}

bool CcuRepShR::Translate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, const TransDep &dep)
{
    this->instrId = curInstrId;
    translated    = true;
    instrCount = insGenPtr->GetInstrCount(type);
    insGenPtr->CcuRepShRTranslate(ccuKernel, instr, this, dep);
    curInstrId += instrCount;
    return translated;
}

std::string CcuRepShR::Describe()
{
    if (shiftType == ShiftType::LOGICAL_SHIFT) {
        switch (subType) {
            case ShiftSubType::VAR_EQUALS_VAR_SHIFT_VAR: {
                return Hccl::StringFormat("Variable[%u] = Variable[%u] >> Variable[%u]", varD.Id(), varN.Id(), varM.Id());
            }
            case ShiftSubType::VAR_SHIFT_ASSIGN_VAR: {
                return Hccl::StringFormat("Variable[%u] >>= Variable[%u]", varD.Id(), varM.Id());
            }
            case ShiftSubType::ADDR_EQUALS_VAR_SHIFT_VAR: {
                return Hccl::StringFormat("Address[%u] = Variable[%u] >>= Variable[%u]", addrD.Id(), varN.Id(), varM.Id());
            }
            case ShiftSubType::ADDR_SHIFT_ASSIGN_VAR: {
                return Hccl::StringFormat("Address[%u] >>= Variable[%u]", addrD.Id(), varM.Id());
            }
            default: {
                return Hccl::StringFormat("Invalid Shift");
            }
        }
    }
    return nullptr;
}

};  // namespace CcuRep
}; // namespace hcomm