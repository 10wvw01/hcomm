/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef CCU_MICROCODE_OPT_RAW_LATENCY_CONFIG_H
#define CCU_MICROCODE_OPT_RAW_LATENCY_CONFIG_H

#include <cstdint>

#include "barrier_config.h"
#include "ccu_microcode_v1.h"

namespace hcomm {
namespace CcuOpt {

struct RawLatencyConfig {
    uint32_t opLatency     = 10;     // 普通运算 / Load Imd / Clear / Nop / Operator 等
    uint32_t loadLatency   = 300;    // 外部 Load (Mem -> Xn, LoadSqeArgs 等)
    uint32_t storeLatency  = 300;    // Store 类 (Xn -> Mem)
    uint32_t transLatency  = 10000;  // 数据搬运 (Mem<->MS, TransMem, SyncWtX/AtX)
    uint32_t reduceLatency = 10000;  // Reduce 类 (Add / Max / Min)
    uint32_t ctrlLatency   = 10;     // 控制指令 (Loop / Jmp / SetCKE / ClearCKE / Wait / Fence)
};

// 根据 V2 microcode 一条 "write" 指令推断它作为前驱时引入的 RAW latency.
// 注: WAR / WAW 边的 latency = 0, 不走这里.
inline uint32_t GetRawLatencyV2(const CcuRep::CcuInstr &writeInstr, const RawLatencyConfig &cfg = {})
{
    using namespace InstrCodeV2;

    switch (writeInstr.header.type) {
        case LOAD_TYPE: {
            switch (writeInstr.header.code) {
                // 从外部 SQE / Mem 读取 -> 走 loadLatency
                case LOADSQEARGSTOX_CODE:
                case LOAD_CODE:
                case LOADSTOREX_CODE:
                    return cfg.loadLatency;
                // 写外部 Mem -> 走 storeLatency
                case STORE_CODE:
                case STOREX_CODE:
                    return cfg.storeLatency;
                // Nop / Clear / LoadImd / 各种算子 -> 内部 ALU 单周期级
                case NOP_CODE:
                case CLEARX_CODE:
                case LOADIMDTOX_CODE:
                case ADD_CODE:
                case SUB_CODE:
                case MUL_CODE:
                case AND_CODE:
                case OR_CODE:
                case NOT_CODE:
                case XOR_CODE:
                case SHL_CODE:
                case SHR_CODE:
                case POPCNT_CODE:
                default:
                    return cfg.opLatency;
            }
        }
        case CTRL_TYPE:
            return cfg.ctrlLatency;
        case TRANS_TYPE:
            return cfg.transLatency;
        case REDUCE_TYPE:
            return cfg.reduceLatency;
        default:
            return cfg.opLatency;
    }
}

} // namespace CcuOpt
} // namespace hcomm

#endif // CCU_MICROCODE_OPT_RAW_LATENCY_CONFIG_H
