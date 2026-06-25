/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2024-2024. All rights reserved.
 * Description: ccu representation implementation file
 * Author: sunzhepeng
 * Create: 2024-06-17
 */

#include "ccu_rep_v1.h"
#include "ccu_ins_generater_v1.h"
#include "ccu_ins_generater_v2.h"
#include "string_util.h"
#include "exception_util.h"
#include "ccu_api_exception.h"
#include "ccu_kernel.h"

namespace hcomm {
namespace CcuRep {

void CcuRepSub::SetCommonInfo()
{
    type       = CcuRepType::SUB;
    instrCount = 1;
}

CcuRepSub::CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Variable &varC, const Variable &varA, const Variable &varB)
    : insGenPtr(insGenPtr), subType(MinusSubType::VAR_MINUS_VAR_TO_VAR), varA(varA), varB(varB), varC(varC)
{
    SetCommonInfo();
}

CcuRepSub::CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Variable &varC, const Variable &varA, uint16_t immedB)
    : insGenPtr(insGenPtr), subType(MinusSubType::VAR_MINUS_IMMED_TO_VAR), varA(varA), varC(varC), immedB(immedB)
{
    SetCommonInfo();
}

CcuRepSub::CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Variable &varA, const Variable &varB)
    : insGenPtr(insGenPtr), subType(MinusSubType::SELF_SUB_VAR_VARIABLE), varA(varA), varB(varB)
{
    SetCommonInfo();
}

CcuRepSub::CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Variable &varA, uint16_t immedB)
    : insGenPtr(insGenPtr), subType(MinusSubType::SELF_SUB_IMMED_VARIABLE), varA(varA), immedB(immedB)
{
    SetCommonInfo();
}

CcuRepSub::CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Address &addrC, const Address &addrA, const Variable &varB)
    : insGenPtr(insGenPtr), subType(MinusSubType::ADDR_MINUS_VAR_TO_ADDR), varB(varB), addrA(addrA), addrC(addrC)
{
    SetCommonInfo();   
}

CcuRepSub::CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Address &addrC, const Address &addrA, const uint16_t immedB)
    : insGenPtr(insGenPtr), subType(MinusSubType::ADDR_MINUS_IMMED_TO_ADDR), addrA(addrA), addrC(addrC), immedB(immedB)
{
    SetCommonInfo();
}

CcuRepSub::CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Address &addrA, const Variable &varB)
    : insGenPtr(insGenPtr), subType(MinusSubType::SELF_SUB_VAR_ADDRESS), varB(varB), addrA(addrA)
{
    SetCommonInfo();
}

CcuRepSub::CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Address &addrA, const uint16_t immedB)
    : insGenPtr(insGenPtr), subType(MinusSubType::SELF_SUB_IMMED_ADDRESS), addrA(addrA), immedB(immedB)
{
    SetCommonInfo();
}

CcuRepSub::CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Address &addrC, const Variable &varA, const uint16_t immedB)
    : insGenPtr(insGenPtr), subType(MinusSubType::VAR_MINUS_IMMED_TO_ADDR), varA(varA), addrC(addrC), immedB(immedB)
{
    SetCommonInfo();
}
CcuRepSub::CcuRepSub(CcuInsGeneraterBase* insGenPtr, const Variable &varC, const Address &addrA, const uint16_t immedB)
    : insGenPtr(insGenPtr), subType(MinusSubType::ADDR_MINUS_IMMED_TO_VAR), varC(varC), addrA(addrA), immedB(immedB)
{
    SetCommonInfo();
}

bool CcuRepSub::Translate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &instrId, const TransDep &dep)
{
    Hccl::CHECK_NULLPTR(instr, "[CcuRepSub::Translate] instr is nullptr!");
    this->instrId = instrId;
    translated    = true;

    insGenPtr->CcuRepSubTranslate(ccuKernel, instr, this);
    
    CHK_PRT_THROW((instrId > UINT16_MAX - instrCount),
                        HCCL_ERROR("[CcuRepSub::Translate]uint16 integer overflow occurs, instrId = [%hu], instrCount = [%hu]", instrId, instrCount),
                          Hccl::InternalException, "integer overflow");
    instrId += instrCount;

    return translated;
}

std::string CcuRepSub::Describe()
{
    switch (subType) {
        case MinusSubType::VAR_MINUS_VAR_TO_VAR: {
            return Hccl::StringFormat("Variable[%u] = Variable[%u] - Variable[%u]", varC.Id(), varA.Id(), varB.Id());
        }
        case MinusSubType::VAR_MINUS_IMMED_TO_VAR: {
            return Hccl::StringFormat("Variable[%u] = Variable[%u] - Immed[%u]", varC.Id(), varA.Id(), immedB);
        }
        case MinusSubType::SELF_SUB_VAR_VARIABLE: {
            return Hccl::StringFormat("Variable[%u] -= Variable[%u]", varA.Id(), varB.Id());
        }
        case MinusSubType::SELF_SUB_IMMED_VARIABLE: {
            return Hccl::StringFormat("Variable[%u] -= Immed[%u]", varA.Id(), immedB);
        }
        case MinusSubType::ADDR_MINUS_VAR_TO_ADDR: {
            return Hccl::StringFormat("address[%u] = address[%u] - Variable[%u]", addrC.Id(), addrA.Id(), varB.Id());
            break;
        }
        case MinusSubType::ADDR_MINUS_IMMED_TO_ADDR: {
            return Hccl::StringFormat("address[%u] = address[%u] - Immed[%u]", addrC.Id(), addrA.Id(), immedB);
            break;
        }
        case MinusSubType::SELF_SUB_VAR_ADDRESS: {
            return Hccl::StringFormat("address[%u] -= Variable[%u]", addrA.Id(), varB.Id());
            break;
        }
        case MinusSubType::SELF_SUB_IMMED_ADDRESS: {
            return Hccl::StringFormat("address[%u] -= Immed[%u]", addrA.Id(), immedB);
            break;
        }
        case MinusSubType::VAR_MINUS_IMMED_TO_ADDR: {
            return Hccl::StringFormat("address[%u] = Variable[%u] - Immed[%u]", addrC.Id(), varA.Id(), immedB);
            break;
        }
        case MinusSubType::ADDR_MINUS_IMMED_TO_VAR: {
            return Hccl::StringFormat("Variable[%u] = address[%u] - Immed[%u]", varC.Id(), addrA.Id(), immedB);
            break;
        }
        default: {
            return Hccl::StringFormat("Invalid Sub");
        }
    }
}

Address CcuRepSub::GetAddrA()
{
    return addrA;
}

Address CcuRepSub::GetAddrB()
{
    return addrB;
}

Address CcuRepSub::GetAddrC()
{
    return addrC;
}

Variable CcuRepSub::GetVarA()
{
    return varA;
}

Variable CcuRepSub::GetVarB()
{
    return varB;
}

Variable CcuRepSub::GetVarC()
{
    return varC;
}

uint16_t CcuRepSub::GetImmedB()
{
    return immedB;
}

MinusSubType CcuRepSub::GetSubType()
{
    return subType;
}
}; // namespace CcuRep
}; // namespace hcomm