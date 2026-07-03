/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_CCU_RES_TYPE_CONVERTER_H
#define HCOMM_CCU_RES_TYPE_CONVERTER_H

#include "ccu_types.h"
#include "unified_platform/ccu/ccu_device/ccu_device_manager.h"

namespace hcomm {

inline CcuResult ConvertCcuResTypeToHcclResType(CcuResType ccuResType, Hccl::ResType &hcclResType)
{
    switch (ccuResType) {
        case CCU_RESTYPE_LOOP:
            hcclResType = Hccl::ResType::LOOP;
            return CcuResult::CCU_SUCCESS;
        case CCU_RESTYPE_BUFFER:
            hcclResType = Hccl::ResType::MS;
            return CcuResult::CCU_SUCCESS;
        case CCU_RESTYPE_VARIABLE:
            hcclResType = Hccl::ResType::XN;
            return CcuResult::CCU_SUCCESS;
        case CCU_RESTYPE_ADDRESS:
            hcclResType = Hccl::ResType::GSA;
            return CcuResult::CCU_SUCCESS;
        case CCU_RESTYPE_EVENT:
            hcclResType = Hccl::ResType::CKE;
            return CcuResult::CCU_SUCCESS;
        case CCU_RESTYPE_THREAD:
            hcclResType = Hccl::ResType::MISSION;
            return CcuResult::CCU_SUCCESS;
        case CCU_RESTYPE_INSTRUCTION:
            hcclResType = Hccl::ResType::INS;
            return CcuResult::CCU_SUCCESS;
        default:
            return CcuResult::CCU_E_PARA;
    }
}

inline CcuResult ConvertHcclResTypeToCcuResType(Hccl::ResType hcclResType, CcuResType &ccuResType)
{
    switch (static_cast<Hccl::ResType::Value>(hcclResType)) {
        case Hccl::ResType::LOOP:
            ccuResType = CCU_RESTYPE_LOOP;
            return CcuResult::CCU_SUCCESS;
        case Hccl::ResType::MS:
            ccuResType = CCU_RESTYPE_BUFFER;
            return CcuResult::CCU_SUCCESS;
        case Hccl::ResType::XN:
            ccuResType = CCU_RESTYPE_VARIABLE;
            return CcuResult::CCU_SUCCESS;
        case Hccl::ResType::GSA:
            ccuResType = CCU_RESTYPE_ADDRESS;
            return CcuResult::CCU_SUCCESS;
        case Hccl::ResType::CKE:
            ccuResType = CCU_RESTYPE_EVENT;
            return CcuResult::CCU_SUCCESS;
        case Hccl::ResType::MISSION:
            ccuResType = CCU_RESTYPE_THREAD;
            return CcuResult::CCU_SUCCESS;
        case Hccl::ResType::INS:
            ccuResType = CCU_RESTYPE_INSTRUCTION;
            return CcuResult::CCU_SUCCESS;
        default:
            return CcuResult::CCU_E_PARA;
    }
}

} // namespace hcomm

#endif // HCOMM_CCU_RES_TYPE_CONVERTER_H
