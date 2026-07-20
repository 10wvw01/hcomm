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
#include "ccu_res_desc.h"

namespace hcomm {

/**
 * @note 职责：管理通信域持有的CCU资源
 */
class CcuInstance {
public:
    explicit CcuInstance(){};
    ~CcuInstance();
    CcuResult InitByInsType(const CcuInstanceType insType);
    // 基于资源描述符数组初始化（新接口路径，资源数量由 resDesc 驱动）
    CcuResult InitByResDescs(const CcuResDesc *descs[], uint32_t descNum);
    // 用全部资源初始化（当前不管入参 dieIds/dieNum，直接申请两个 die 的全部资源）
    CcuResult InitByAllRes();
    // 查询实例持有的资源描述符
    const CcuResRepository &GetResRepo();
    CcuResult Reset();
    CcuResPack *GetResPack();
    CcuResult SaveKernel(const CcuKernelHandle kernelHandle);
    const std::vector<CcuKernelHandle> &GetUntranslatedKernels();

    CcuResult BeginRegister();
    CcuResult CheckRegistering() const;
    CcuResult EndRegister();
    void AbortRegister();

private:
    enum class RegisterState { IDLE, REGISTERING, REGISTER_ABORTED };
    RegisterState registerState_{RegisterState::IDLE};
    int32_t devLogicId_{INT32_MAX};
    std::shared_ptr<hcomm::CcuDrvHandle> ccuDrvHandle_{};
    std::unique_ptr<CcuResPack> resPack_{};
    std::vector<CcuKernelHandle> kernelHandles_{};
    std::vector<CcuKernelHandle> untranslatedKernelHandles_{};
};

} // namespace hcomm
#endif // CCU_RES_CONTAINER_H