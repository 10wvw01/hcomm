/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2025-2025. All rights reserved.
 * Description: ccu representation base header file
 * Create: 2025-08-05
 */

#ifndef HCCL_CCU_REPRESENTATION_SHR_V121_H
#define HCCL_CCU_REPRESENTATION_SHR_V121_H

#include "ccu_rep_base_v1.h"
#include "ccu_datatype_v1.h"

namespace hcomm {
namespace CcuRep {

class CcuRepShR : public CcuRepBase {
public:
    explicit CcuRepShR(const Variable &varD, const Variable &varN, const Variable &varM, CcuInsGeneraterBase* insGenPtr);
    explicit CcuRepShR(const Variable &varD, const Variable &varM, CcuInsGeneraterBase* insGenPtr);
    explicit CcuRepShR(const Address &addrD, const Variable &varN, const Variable &varM, CcuInsGeneraterBase* insGenPtr);
    explicit CcuRepShR(const Address &addrD, const Variable &varM, CcuInsGeneraterBase* insGenPtr);
    bool Translate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, const TransDep &dep) override;
    ShiftSubType GetShiftSubType()
    {
        return subType;
    }

    ShiftType GetShiftType()
    {
        return shiftType;
    }

    Variable GetVarN()
    {
        return varN;
    }

    Variable GetVarM()
    {
        return varM;
    }

    Variable GetVarD()
    {
        return varD;
    }

    Address GetAddressD()
    {
        return addrD;
    }

    std::string Describe() override;

private:
    ShiftSubType subType{ShiftSubType::INVALID};

    ShiftType shiftType{ShiftType::INVALID};

    Variable varN;
    Variable varM;
    Variable varD;
    Address addrD;

    CcuInsGeneraterBase* insGenPtr{nullptr};
};

};     // namespace CcuRep
};     // namespace hcomm
#endif // HCCL_CCU_REPRESENTATION_SHR_V121_H