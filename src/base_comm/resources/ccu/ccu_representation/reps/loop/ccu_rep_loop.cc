/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2024-2024. All rights reserved.
 * Description: ccu representation implementation file
 * Author: sunzhepeng
 * Create: 2024-06-17
 */

#include "ccu_rep_v1.h"
#include <climits>

#include "string_util.h"
#include "exception_util.h"
#include "ccu_api_exception.h"
#include "ccu_ins_generater_base.h"
#include "ccu_ins_generater_v1.h"
#include "ccu_ins_generater_v2.h"
#include "ccu_kernel.h"

namespace hcomm {
namespace CcuRep {

using namespace Hccl;

CcuRepLoop::CcuRepLoop(CcuInsGeneraterBase* insGeneratorPtr, const std::string &label, const Variable &loopParam) :
    insGeneratorPtr_(insGeneratorPtr), label(label), loopParam(loopParam)
{
    type       = CcuRepType::LOOP;
    instrCount = insGeneratorPtr_->GetInstrCount(type);
    supportCcuV1 = true;
    supportCcuV2 = false;  // 缺少A6格式下必需的loop参数
}

CcuRepLoop::CcuRepLoop(CcuInsGeneraterBase* insGeneratorPtr, const std::string &label,
    const Variable &loopParam, const Variable &loopIterNum, const Variable &loopGsaOffset) :
    insGeneratorPtr_(insGeneratorPtr), label(label), loopParam(loopParam), loopIterNum(loopIterNum), loopGsaOffset(loopGsaOffset)
{
    type       = CcuRepType::LOOP;
    instrCount = insGeneratorPtr_->GetInstrCount(type);
    supportCcuV1 = false;  // loopParam按照A6格式填写，不适用A5
    supportCcuV2 = true;
}

void CcuRepLoop::ValidateInsGeneratorForLoop()
{
    CcuInsGeneraterV1* tmpPtrV1 = dynamic_cast<CcuInsGeneraterV1*>(insGeneratorPtr_);
    CcuInsGeneraterV2* tmpPtrV2 = dynamic_cast<CcuInsGeneraterV2*>(insGeneratorPtr_);
    if (tmpPtrV1 && !supportCcuV1) {
        // 在A5场景下没有使用A5的loop调用方式
        Hccl::THROW<Hccl::CcuApiException>("Cannot translate CcuRepLoop for A5 when supportCcuV1 is false!");
    }
    if (tmpPtrV2 && !supportCcuV2) {
        // 在A6场景下没有使用A6的loop调用方式
        Hccl::THROW<Hccl::CcuApiException>("Cannot translate CcuRepLoop for A6 when supportCcuV2 is false!");
    }
}

const std::string &CcuRepLoop::GetLabel() const
{
    return label;
}

void CcuRepLoop::Reference(std::shared_ptr<CcuRepLoopBlock> refRep)
{
    loopBlock = refRep;
}

std::shared_ptr<CcuRepBase> CcuRepLoop::SetLoopParam(Executor executor, Variable var)
{
    return std::make_shared<CcuRepSetLoop>(insGeneratorPtr_, loopParam, executor, var);
}

bool CcuRepLoop::Translate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &instrId, const TransDep &dep)
{
    (void)dep;
    ValidateInsGeneratorForLoop();

    this->instrId = instrId;
    translated    = true;

    Hccl::CHECK_NULLPTR(loopBlock, "[CcuRepLoop::Translate] LoopBlock is nullptr!");

    if (!loopBlock->Translated()) {
        Hccl::THROW<Hccl::CcuApiException>("Reference To Invalid LoopBlock");
    }

<<<<<<< HEAD
    uint16_t startInstrId = loopBlock->StartInstrId();
    uint16_t loopBlockInstrCount = loopBlock->InstrCount();
    if (loopBlockInstrCount == 0) {
        HCCL_ERROR("[CcuRepLoop][Translate] loopBlockInstrCount[%u] is 0, which causes underflow in endInstrId calculation.",
                    loopBlockInstrCount);
        return false;
    }
    if (startInstrId > USHRT_MAX - loopBlockInstrCount) {
        HCCL_ERROR("[CcuRepLoop][Translate] startInstrId[%u] + loopBlockInstrCount[%u] exceeds the maximum value of unsigned short int.",
                    startInstrId, loopBlockInstrCount);
        return false;
    }

    if (instrId > USHRT_MAX - instrCount) {
        HCCL_ERROR("[CcuRepLoop][Translate] instrId[%u] exceeds the maximum value of unsigned short int.", instrId);
        return false;
    }
    
    uint16_t endInstrId = startInstrId + loopBlockInstrCount - 1;

    LoopInstr(instr++, startInstrId, endInstrId, loopParam.Id());


=======
    CHK_RET_THROW(Hccl::CcuApiException,
        Hccl::StringFormat("[CcuRepLoop][%s] failed to translate repLoop for instrId[%u] ", __func__, instrId),
            insGeneratorPtr_->CcuRepLoopTranslate(ccuKernel, instr, instrId, this));
>>>>>>> d47561b1 (A6 push back to trunk, data plane & ccurep translate)
    instrId += instrCount;

    return translated;
}

std::string CcuRepLoop::Describe()
{
    return Hccl::StringFormat("Loop reference to [%s]", label.c_str());
}

}; // namespace CcuRep
}; // namespace hcomm