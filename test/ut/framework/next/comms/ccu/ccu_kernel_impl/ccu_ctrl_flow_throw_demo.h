/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef CCU_CTRL_FLOW_THROW_DEMO_H
#define CCU_CTRL_FLOW_THROW_DEMO_H

#include "ccu_primitives.hpp"
#include "ccu_types.h"

namespace ccu = ::AscendC::ccu;

namespace ccu_ctrl_flow_throw_demo {

// 单例式 side-effect counter，避免头文件在 C++14 下出现多 TU 定义。
inline int &SideEffectCounter()
{
    static int counter = 0;
    return counter;
}

inline void ResetSideEffectCounter()
{
    SideEffectCounter() = 0;
}

inline int GetSideEffectCounter()
{
    return SideEffectCounter();
}

}  // namespace ccu_ctrl_flow_throw_demo

// -------- 场景 A：ccu::Loop body 内 CCU_IF 抛异常后，后续用户 C++ 代码不应再执行 --------
inline CcuResult CcuIfInLoopSkipsSubsequentDemoKernel(CcuKernelArg arg)
{
    (void)arg;
    ccu_ctrl_flow_throw_demo::ResetSideEffectCounter();
    ccu::Variable v{};
    v = 0;
    ccu::Func body([&]() {
        CCU_IF(v == 0) {  // 命中 IfBegin 的 LOOP_BLOCK 校验，立即抛
            ccu::Variable t{};
            t = v + v;
        }
        // 修复前：body 静默跳过，此行仍会执行，counter=1；
        // 修复后：CCU_IF 已抛异常，此行不会执行，counter 保持 0。
        ccu_ctrl_flow_throw_demo::SideEffectCounter() += 1;
    });
    ccu::LoopConfig dummyCfg{};
    ccu::Loop loop(dummyCfg, body);
    return CcuResult::CCU_SUCCESS;
}

// -------- 场景 B：ccu::Loop body 内 CCU_WHILE 同理 --------
inline CcuResult CcuWhileInLoopSkipsSubsequentDemoKernel(CcuKernelArg arg)
{
    (void)arg;
    ccu_ctrl_flow_throw_demo::ResetSideEffectCounter();
    ccu::Variable v{};
    v = 1;
    ccu::Func body([&]() {
        CCU_WHILE(v != 0) {  // 命中 WhileBegin 的 LOOP_BLOCK 校验，立即抛
            ccu::Variable one{};
            one = 1;
        }
        ccu_ctrl_flow_throw_demo::SideEffectCounter() += 1;
    });
    ccu::LoopConfig dummyCfg{};
    ccu::Loop loop(dummyCfg, body);
    return CcuResult::CCU_SUCCESS;
}

// -------- 场景 C：ccu::Loop body 内 CCU_DO ... CCU_WHILE 同理 --------
inline CcuResult CcuDoWhileInLoopSkipsSubsequentDemoKernel(CcuKernelArg arg)
{
    (void)arg;
    ccu_ctrl_flow_throw_demo::ResetSideEffectCounter();
    ccu::Variable v{};
    v = 0;
    ccu::Func body([&]() {
        CCU_DO {  // 命中 DoWhileBegin 的 LOOP_BLOCK 校验，立即抛
            ccu::Variable one{};
            one = 1;
        } CCU_WHILE(v != 0);
        ccu_ctrl_flow_throw_demo::SideEffectCounter() += 1;
    });
    ccu::LoopConfig dummyCfg{};
    ccu::Loop loop(dummyCfg, body);
    return CcuResult::CCU_SUCCESS;
}

// -------- 场景 D：顶层孤立 CCU_ELSE 应立即抛异常，body 不得执行 --------
inline CcuResult CcuOrphanElseInvalidDemoKernel(CcuKernelArg arg)
{
    (void)arg;
    ccu_ctrl_flow_throw_demo::ResetSideEffectCounter();
    CCU_ELSE {
        // 修复前：_CcuIfStackPopForElse 返回 nullptr，外层 for 静默跳过 body，
        //         counter 保持 0，但 HcommCcuKernelRegister 也照样 SUCCESS —— 错误吞掉；
        // 修复后：CcuCtrlThrowIfNull 抛 CcuException(CCU_E_INTERNAL)，
        //         同样 counter 保持 0，但 HcommCcuKernelRegister 返回非 SUCCESS。
        ccu_ctrl_flow_throw_demo::SideEffectCounter() += 1;
    }
    return CcuResult::CCU_SUCCESS;
}

// -------- 场景 E：ccu::Loop body 内 CCU_IF + CCU_ELSE 组合 --------
inline CcuResult CcuIfElseInLoopInvalidDemoKernel(CcuKernelArg arg)
{
    (void)arg;
    ccu_ctrl_flow_throw_demo::ResetSideEffectCounter();
    ccu::Variable v{};
    v = 1;
    ccu::Func body([&]() {
        CCU_IF(v == 1) {          // 命中 IfBegin 的 LOOP_BLOCK 校验，立即抛
            ccu::Variable a{};
            a = v + v;
        } CCU_ELSE {
            ccu::Variable b{};
            b = v + v;
        }
        // 修复前：CCU_IF 静默失败 + CCU_ELSE 孤立静默失败 → 此行仍执行 → counter=1；
        // 修复后：CCU_IF 已抛异常，此行不会执行 → counter=0。
        ccu_ctrl_flow_throw_demo::SideEffectCounter() += 1;
    });
    ccu::LoopConfig dummyCfg{};
    ccu::Loop loop(dummyCfg, body);
    return CcuResult::CCU_SUCCESS;
}

#endif // CCU_CTRL_FLOW_THROW_DEMO_H
