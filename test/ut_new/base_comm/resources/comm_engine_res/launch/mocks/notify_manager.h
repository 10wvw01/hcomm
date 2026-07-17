/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef NOTIFY_MANAGER_H
#define NOTIFY_MANAGER_H

#include <string>
#include <vector>
#include <memory>
#include "hccl_common.h"
#include "local_notify.h"

namespace hccl {

class NotifyManager {
public:
    NotifyManager() = default;
    ~NotifyManager() = default;

    static std::string GetBinNotifys(std::vector<std::unique_ptr<LocalNotify>> &newNotifys,
        const NotifyLoadType notifyType);

    static HcclResult ParseBinNotifys(const std::string& uniqueIdStr,
        std::vector<std::unique_ptr<LocalNotify>> &newNotifys);
};

}

#endif  // NOTIFY_MANAGER_H
