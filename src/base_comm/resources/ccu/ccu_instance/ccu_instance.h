/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef CCU_RES_CONTAINER_H
#define CCU_RES_CONTAINER_H

#include <memory>
#include <vector>

#include "ccu_types.h"
#include "ccu_res_pack.h"
#include "ccu_drv_handle.h"
#include "ccu_device_res.h"
#include "ccu_res_desc_mgr.h"

namespace hcomm {

/**
 * @note 职责：管理通信域持有的CCU资源
 */
class CcuInstance {
public:
    explicit CcuInstance(CcuInstanceType insType) : insType_(insType) {};
    ~CcuInstance();
    CcuResult Init();
    // 基于资源描述符数组初始化（新接口路径，资源数量由 resDesc 驱动）
    CcuResult InitByResDescs(const CcuResDesc *descs[], uint32_t descNum);
    // 基于指定 ioDie 上的默认资源初始化（用全部资源创建实例的路径）
    CcuResult InitByDieIds(const uint32_t dieIds[], uint32_t dieNum);
    CcuResult Reset();
    CcuResPack *GetResPack();
    CcuResult SaveKernel(const CcuKernelHandle kernelHandle);
    const std::vector<CcuKernelHandle> &GetUntranslatedKernels();

    CcuResult BeginRegister();
    CcuResult CheckRegistering() const;
    CcuResult EndRegister();
    void AbortRegister();

    // 通信域绑定引用计数：>0 表示已被通信域绑定，由通信域管理实例生命周期
    void IncBindRef() { bindRefCount_++; }
    uint32_t DecBindRef() { return (bindRefCount_ > 0) ? --bindRefCount_ : 0; }
    uint32_t GetBindRef() const { return bindRefCount_; }

private:
    enum class RegisterState { IDLE, REGISTERING, REGISTER_ABORTED };
    RegisterState registerState_{RegisterState::IDLE};
    CcuInstanceType insType_{CcuInstanceType::CCU_UNUSED};
    int32_t devLogicId_{INT32_MAX};
    std::shared_ptr<hcomm::CcuDrvHandle> ccuDrvHandle_{};
    std::unique_ptr<CcuResPack> resPack_{};
    std::vector<CcuKernelHandle> kernelHandles_{};
    std::vector<CcuKernelHandle> untranslatedKernelHandles_{};
    uint32_t bindRefCount_{0}; // 当前绑定了该实例的通信域数量
};

} // namespace hcomm
#endif // CCU_RES_CONTAINER_H