/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "coll_operator_check.h"
#include "log.h"
#include "adapter_error_manager_pub.h"

namespace Hccl {

HcclResult ReportOpCheckFailed(const std::string &paraName, const std::string &localPara, const std::string &remotePara, const OpType& optype, const std::string& optag)
{
    std::string opInfo = "Unknown";
    for (const auto& pair : HCOM_OP_TYPE_STR_MAP_V2) {
        if (pair.second == optype) {
            opInfo = std::string(pair.first);
            break;
        }
    }
    RPT_INPUT_ERR(true, "EI0005", std::vector<std::string>({"ccl_op", "group", "para_name", "local_para", "remote_para"}),
                            std::vector<std::string>({opInfo, optag, paraName, localPara, remotePara}));
    HCCL_ERROR("op information%s group%s %s check fail. local[%s], remote[%s]",
               opInfo.c_str(), optag.c_str(), paraName.c_str(), localPara.c_str(), remotePara.c_str());
    return HCCL_E_INTERNAL;
}

HcclResult ReportOpCheckFailed(const std::string &paraName, uint32_t localPara, uint32_t remotePara, const OpType& optype, const std::string& optag)
{
    std::string opInfo = "Unknown";
    for (const auto& pair : HCOM_OP_TYPE_STR_MAP_V2) {
        if (pair.second == optype) {
            opInfo = std::string(pair.first);
            break;
        }
    }
    RPT_INPUT_ERR(true, "EI0005", std::vector<std::string>({"ccl_op", "group", "para_name", "local_para", "remote_para"}),
                            std::vector<std::string>({opInfo, optag, paraName, std::to_string(localPara), std::to_string(remotePara)}));
    HCCL_ERROR("op information%s group%s %s check fail. local[%u], remote[%u]",
               opInfo.c_str(), optag.c_str(), paraName.c_str(), localPara, remotePara);
    return HCCL_E_INTERNAL;
}

HcclResult CompareDataDesOp(const CollOperator &localOpData, const CollOperator &remoteOpData)
{
    if (localOpData.dataDes.dataCount != remoteOpData.dataDes.dataCount) {
        return ReportOpCheckFailed("dataDes.dataCount", localOpData.dataDes.dataCount, remoteOpData.dataDes.dataCount, localOpData.opType, localOpData.opTag);
    }

    if (localOpData.dataDes.dataType != remoteOpData.dataDes.dataType) {
        return ReportOpCheckFailed("dataDes.dataType", localOpData.dataDes.dataType.Describe(),
                            remoteOpData.dataDes.dataType.Describe(), localOpData.opType, localOpData.opTag);
    }

    if (localOpData.dataDes.strideCount != remoteOpData.dataDes.strideCount) {
        return ReportOpCheckFailed("dataDes.strideCount", localOpData.dataDes.strideCount, remoteOpData.dataDes.strideCount, localOpData.opType, localOpData.opTag);
    }
    return HCCL_SUCCESS;
}

HcclResult CompareVDataDesOp(const CollOperator &localOpData, const CollOperator &remoteOpData)
{
    if (localOpData.vDataDes.dataType != remoteOpData.vDataDes.dataType) {
        return ReportOpCheckFailed("vDataDes.dataType", localOpData.vDataDes.dataType.Describe(),
                            remoteOpData.vDataDes.dataType.Describe(), localOpData.opType, localOpData.opTag);
    }
    return HCCL_SUCCESS;
}

HcclResult CompareAlltoAllOp(const CollOperator &localOpData, const CollOperator &remoteOpData)
{
    if (localOpData.all2AllDataDes.sendType != remoteOpData.all2AllDataDes.recvType) {
        return ReportOpCheckFailed("all2AllDataDes.sendType", localOpData.all2AllDataDes.sendType.Describe(),
                            remoteOpData.all2AllDataDes.recvType.Describe(), localOpData.opType, localOpData.opTag);
    }

    if (localOpData.all2AllDataDes.recvType != remoteOpData.all2AllDataDes.sendType) {
        return ReportOpCheckFailed("all2AllDataDes.recvType", localOpData.all2AllDataDes.recvType.Describe(),
                            remoteOpData.all2AllDataDes.sendType.Describe(), localOpData.opType, localOpData.opTag);
    }

    if (localOpData.all2AllDataDes.sendCount != remoteOpData.all2AllDataDes.recvCount) {
        return ReportOpCheckFailed("all2AllDataDes.sendCount", localOpData.all2AllDataDes.sendCount,
                            remoteOpData.all2AllDataDes.recvCount, localOpData.opType, localOpData.opTag);
    }

    if (localOpData.all2AllDataDes.recvCount != remoteOpData.all2AllDataDes.sendCount) {
        return ReportOpCheckFailed("all2AllDataDes.recvCount", localOpData.all2AllDataDes.recvCount,
                            remoteOpData.all2AllDataDes.sendCount, localOpData.opType, localOpData.opTag);
    }
    return HCCL_SUCCESS;
}

HcclResult CompareAlltoAllVOp(const CollOperator &localOpData, const CollOperator &remoteOpData)
{
    if (localOpData.all2AllVDataDes.sendType != remoteOpData.all2AllVDataDes.recvType) {
        return ReportOpCheckFailed("all2AllVDataDes.sendType", localOpData.all2AllVDataDes.sendType.Describe(),
                            remoteOpData.all2AllVDataDes.recvType.Describe(), localOpData.opType, localOpData.opTag);
    }

    if (localOpData.all2AllVDataDes.recvType != remoteOpData.all2AllVDataDes.sendType) {
        return ReportOpCheckFailed("all2AllVDataDes.recvType", localOpData.all2AllVDataDes.recvType.Describe(),
                            remoteOpData.all2AllVDataDes.sendType.Describe(), localOpData.opType, localOpData.opTag);
    }
    return HCCL_SUCCESS;
}

HcclResult CompareAlltoAllVCOp(const CollOperator &localOpData, const CollOperator &remoteOpData)
{
    if (localOpData.all2AllVCDataDes.sendType != remoteOpData.all2AllVCDataDes.recvType) {
        return ReportOpCheckFailed("all2AllVCDataDes.sendType", localOpData.all2AllVCDataDes.sendType.Describe(),
                            remoteOpData.all2AllVCDataDes.recvType.Describe(), localOpData.opType, localOpData.opTag);
    }
 
    if (localOpData.all2AllVCDataDes.recvType != remoteOpData.all2AllVCDataDes.sendType) {
        return ReportOpCheckFailed("all2AllVCDataDes.recvType", localOpData.all2AllVCDataDes.recvType.Describe(),
                            remoteOpData.all2AllVCDataDes.sendType.Describe(), localOpData.opType, localOpData.opTag);
    }
    return HCCL_SUCCESS;
}

HcclResult CompareNormalOp(const CollOperator &localOpData, const CollOperator &remoteOpData)
{
    if (localOpData.opMode != remoteOpData.opMode) {
        return ReportOpCheckFailed("opMode", localOpData.opMode.Describe(), remoteOpData.opMode.Describe(), localOpData.opType, localOpData.opTag);
    }

    if (localOpData.opType == OpType::SEND) {
        if (remoteOpData.opType != OpType::RECV) {
            return ReportOpCheckFailed("opType", localOpData.opType.Describe(), remoteOpData.opType.Describe(), localOpData.opType, localOpData.opTag);
        }
    } else if (localOpData.opType == OpType::RECV) {
        if (remoteOpData.opType != OpType::SEND) {
            return ReportOpCheckFailed("opType", localOpData.opType.Describe(), remoteOpData.opType.Describe(), localOpData.opType, localOpData.opTag);
        }
    } else if (localOpData.opType != remoteOpData.opType) {
        return ReportOpCheckFailed("opType", localOpData.opType.Describe(), remoteOpData.opType.Describe(), localOpData.opType, localOpData.opTag);
    }

    if (localOpData.reduceOp != remoteOpData.reduceOp) {
        return ReportOpCheckFailed("reduceOp", localOpData.reduceOp.Describe(), remoteOpData.reduceOp.Describe(), localOpData.opType, localOpData.opTag);
    }

    if (localOpData.dataType != remoteOpData.dataType) {
        return ReportOpCheckFailed("dataType", localOpData.dataType.Describe(), remoteOpData.dataType.Describe(), localOpData.opType, localOpData.opTag);
    }

    if (localOpData.opType != OpType::ALLGATHERV && localOpData.opType != OpType::REDUCESCATTERV) {
        if (localOpData.dataCount != remoteOpData.dataCount) {
            return ReportOpCheckFailed("dataCount", localOpData.dataCount, remoteOpData.dataCount, localOpData.opType, localOpData.opTag);
        }
    }

    if (localOpData.root != remoteOpData.root) {
        return ReportOpCheckFailed("root", localOpData.root, remoteOpData.root, localOpData.opType, localOpData.opTag);
    }

    if (localOpData.opType == OpType::SEND || localOpData.opType == OpType::RECV) {
        if (localOpData.myRank != remoteOpData.sendRecvRemoteRank) {
            return ReportOpCheckFailed("sendRecvRemoteRank", localOpData.myRank, remoteOpData.sendRecvRemoteRank, localOpData.opType, localOpData.opTag);
        }
    }

    if (localOpData.opTag !=  remoteOpData.opTag) {
        return ReportOpCheckFailed("opTag", localOpData.opTag, remoteOpData.opTag, localOpData.opType, localOpData.opTag);
    }

    if (localOpData.staticAddr != remoteOpData.staticAddr) {
        return ReportOpCheckFailed("staticAddr",
                    static_cast<uint32_t>(localOpData.staticAddr), static_cast<uint32_t>(remoteOpData.staticAddr), localOpData.opType, localOpData.opTag);
    }

    if (localOpData.staticShape != remoteOpData.staticShape) {
        return ReportOpCheckFailed("staticShape",
                    static_cast<uint32_t>(localOpData.staticShape), static_cast<uint32_t>(remoteOpData.staticShape), localOpData.opType, localOpData.opTag);
    }

    if (localOpData.outputDataType != remoteOpData.outputDataType) {
        return ReportOpCheckFailed("outputDataType", localOpData.outputDataType.Describe(),
                            remoteOpData.outputDataType.Describe(), localOpData.opType, localOpData.opTag);
    }
    return HCCL_SUCCESS;
}

/*
当前校验类型不支持vDataDes和all2AllVCDataDes相关内容；batchSendRecvDataDes中的itemNum字段没有校验的必要，双端该值可能不相等
*/
HcclResult CheckCollOperator(const CollOperator &localOpData, const CollOperator &remoteOpData)
{
    HcclResult ret = CompareNormalOp(localOpData, remoteOpData);
    CHK_RET(ret);

    if (localOpData.opType == OpType::BATCHSENDRECV) {
        return HCCL_SUCCESS;
    }

    if (localOpData.opType == OpType::ALLTOALL) {
        return CompareAlltoAllOp(localOpData, remoteOpData);
    }

    if (localOpData.opType == OpType::ALLTOALLV) {
        return CompareAlltoAllVOp(localOpData, remoteOpData);
    }

    if (localOpData.opType == OpType::ALLTOALLVC) {
        return CompareAlltoAllVCOp(localOpData, remoteOpData);
    }

    if (localOpData.opType == OpType::ALLGATHERV || localOpData.opType == OpType::REDUCESCATTERV) {
        return CompareVDataDesOp(localOpData, remoteOpData);
    }

    return CompareDataDesOp(localOpData, remoteOpData);
}
} // namesapce Hccl
