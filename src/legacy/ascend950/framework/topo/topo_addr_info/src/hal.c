/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "hal.h"
#include <stdio.h>
#include <time.h>
#include <dlfcn.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <net/if_arp.h>
#include <errno.h>
#include <pthread.h>
#include <syslog.h>
#include "securec.h"

#define MAX_LINE_LENGTH 256          // 每行最大长度
#define TARGET_KEY "Driver_Install_Path_Param"  // 要查找的key

#define DRIVER_DRFAULT_INSTALL_PATH "/usr/local/Ascend"
#define DRIVER_TOPO_FILE_DIR_PATH "driver/topo/950"
#define MAX_TOPO_FILENAME_LEN   (64)

#define HAL_TRUE  (1)
#define HAL_FALSE (0)

#define INVALID_LOGICID (0xFFFFFFFF)
#define INVALID_MAINBOARD_ID (0xFFFFFFFF)
#define MAX_NPU_NUM (128)   // OS中最大的npu数量,定义一个较大的值
#define MAX_RETRY_TIME (5)

enum dcmi_main_cmd {
    DCMI_MAIN_CMD_DVPP = 0,
    DCMI_MAIN_CMD_ISP,
    DCMI_MAIN_CMD_TS_GROUP_NUM,
    DCMI_MAIN_CMD_CAN,
    DCMI_MAIN_CMD_UART,
    DCMI_MAIN_CMD_UPGRADE = 5,
    DCMI_MAIN_CMD_UFS,
    DCMI_MAIN_CMD_OS_POWER,
    DCMI_MAIN_CMD_LP,
    DCMI_MAIN_CMD_MEMORY,
    DCMI_MAIN_CMD_RECOVERY,
    DCMI_MAIN_CMD_TS,
    DCMI_MAIN_CMD_CHIP_INF,
    DCMI_MAIN_CMD_QOS,
    DCMI_MAIN_CMD_SOC_INFO,
    DCMI_MAIN_CMD_HCCS = 16,
    DCMI_MAIN_CMD_TEMP = 50,
    DCMI_MAIN_CMD_SVM = 51,
    DCMI_MAIN_CMD_VDEV_MNG,
    DCMI_MAIN_CMD_SIO = 56,
    DCMI_MAIN_CMD_DEVICE_SHARE = 0x8001,
    DCMI_MAIN_CMD_MAX
};

typedef enum {
    DCMI_CHIP_INFO_SUB_CMD_CHIP_ID,
    DCMI_CHIP_INFO_SUB_CMD_SPOD_INFO,
    DCMI_CHIP_INFO_SUB_CMD_MAX = 0xFF,
}DCMI_CHIP_INFO_SUB_CMD;



static int (*dcmi_init)(void);

static int (*dcmiv2_get_urma_device_cnt)(int npu_id, unsigned int *dev_cnt);

static int (*dcmiv2_get_eid_list_by_urma_dev_index)(int npu_id,
                                                    int urma_dev_index,
                                                    dcmi_urma_eid_info_t* eid_list,
                                                    int* eid_cnt);

static int (*dcmiv2_get_mainboard_id)(int npu_id, unsigned int* mainboard_id);

static int (*dcmiv2_get_device_pcie_info)(int npu_id, struct dcmi_pcie_info_all* pcie_info);

static int (*dcmiv2_get_device_info)(int npu_id, enum dcmi_main_cmd main_cmd, unsigned int sub_cmd, void *buf, unsigned int*size);

static int (*get_logicid_from_phyid)(unsigned int phy_id, unsigned int* logic_id);

void* hal_dlopen(const char *filename, int flag)
{
    return dlopen(filename, flag);
}

void* hal_dlsym(void *handle, const char *symbol)
{
    return dlsym(handle, symbol);
}

int load_dcmi()
{
    static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    static void* dcmi = NULL;
    static int isInit = HAL_FALSE;
    pthread_mutex_lock(&mutex);
    if (dcmi != NULL && isInit == HAL_TRUE) {
        pthread_mutex_unlock(&mutex);
        return 0;
    }
    if(dcmi == NULL) {
        dcmi = hal_dlopen("libdcmi.so", RTLD_LAZY);
    }
    if(dcmi == NULL) {
        pthread_mutex_unlock(&mutex);
        return -1;
    }
    dcmi_init = hal_dlsym(dcmi, "dcmiv2_init");
    dcmiv2_get_urma_device_cnt = hal_dlsym(dcmi, "dcmiv2_get_urma_device_cnt");
    dcmiv2_get_eid_list_by_urma_dev_index = hal_dlsym(dcmi, "dcmiv2_get_eid_list_by_urma_dev_index");
    dcmiv2_get_mainboard_id = hal_dlsym(dcmi, "dcmiv2_get_mainboard_id");
    dcmiv2_get_device_pcie_info = hal_dlsym(dcmi, "dcmiv2_get_device_pcie_info");
    dcmiv2_get_device_info = hal_dlsym(dcmi, "dcmiv2_get_device_info");
    get_logicid_from_phyid = hal_dlsym(dcmi, "dcmiv2_get_dev_id_by_chip_phy_id");
    if (get_logicid_from_phyid == NULL) {
        get_logicid_from_phyid = hal_dlsym(dcmi, "dcmiv2_get_dev_id_from_chip_phyid");
    }

    if ((dcmi_init == NULL)
     || (dcmiv2_get_urma_device_cnt == NULL)
     || (dcmiv2_get_eid_list_by_urma_dev_index == NULL) || (dcmiv2_get_mainboard_id == NULL)
     || (dcmiv2_get_device_pcie_info ==NULL) || (dcmiv2_get_device_info == NULL)
     || (get_logicid_from_phyid == NULL)) {
        pthread_mutex_unlock(&mutex);
        return -1;
    }
    (void)dcmi_init(); //  dcmi_init可能已经调用过了
    isInit = HAL_TRUE;
    pthread_mutex_unlock(&mutex);
    return 0;
}

int hal_get_mainboard_id(int phyId, unsigned int* mainboardId)
{
    static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    static int isInit = HAL_FALSE;
    static unsigned int mainboardIdCache[MAX_NPU_NUM] = {INVALID_MAINBOARD_ID};
    if (phyId < 0 || phyId >= MAX_NPU_NUM) {
        return -1;
    }
    pthread_mutex_lock(&mutex);
    if (isInit == HAL_FALSE) {
        for (int i = 0; i < MAX_NPU_NUM; ++i) {
            mainboardIdCache[i] = INVALID_MAINBOARD_ID;
        }
        isInit = HAL_TRUE;
    }
    if (mainboardIdCache[phyId] != INVALID_MAINBOARD_ID) {
        *mainboardId = mainboardIdCache[phyId];
        pthread_mutex_unlock(&mutex);
        return 0;
    }
    pthread_mutex_unlock(&mutex);

    unsigned int logicId = 0;
    if (hal_get_logicid_from_phyid((unsigned int)phyId, &logicId) != 0) {
        return -1;
    }
    int ret = -1;
    for (int i = 0; i < MAX_RETRY_TIME; ++i) {
        ret = dcmiv2_get_mainboard_id(logicId, mainboardId);
        if (ret == 0) {
            pthread_mutex_lock(&mutex);
            mainboardIdCache[phyId] = *mainboardId;
            pthread_mutex_unlock(&mutex);
            break;
        }
        sleep(1);
    }
    return ret;
}


#define MAX_IFREQ_NUM (16)
int get_server_id(char* server_id, size_t len) {
    int sock_fd;
    struct ifconf ifc;
    struct ifreq ifr[MAX_IFREQ_NUM];
    int if_count, i;

    if ((sock_fd =  socket(AF_INET, SOCK_DGRAM, 0)) < 0) {
        return -1;
    }

    ifc.ifc_len = sizeof(ifr);
    ifc.ifc_buf = (char*)ifr;
    if (ioctl(sock_fd, SIOCGIFCONF, &ifc) < 0) {
        close(sock_fd);
        return -1;
    }

    if_count = ifc.ifc_len / sizeof(struct ifreq);
    for (i = 0; i < if_count; ++i) {
        if (strcmp(ifr[i].ifr_name, "lo") == 0) {
            continue;
        }
        if (ioctl(sock_fd, SIOCGIFHWADDR, &ifr[i]) < 0) {
            continue;
        }
        if (ifr[i].ifr_hwaddr.sa_family != ARPHRD_ETHER) {
            continue;
        }
        unsigned char *mac = (unsigned char*)ifr[i].ifr_hwaddr.sa_data;
        sprintf_s(server_id, len, "%02X%02X%02X%02X%02X%02X",
                mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        close(sock_fd);
        return 0;
    }
    close(sock_fd);
    return -1;
}

int hal_get_eid_list_by_phy_id(int phyId, dcmi_urma_eid_info_t* eidList, size_t* eidCnt)
{
    unsigned int logicId = 0;
    if (hal_get_logicid_from_phyid((unsigned int)phyId, &logicId) != 0) {
        return -1;
    }
    unsigned int dev_cnt = 0;
    int ret = dcmiv2_get_urma_device_cnt((int)logicId, &dev_cnt);
    if (ret != 0) {
        return ret;
    }
    size_t eid_current_cnt = 0;
    size_t eid_space_left = (*eidCnt);
    for (size_t i = 0; i < dev_cnt; ++i) {
        int left = (int)eid_space_left;
        ret = dcmiv2_get_eid_list_by_urma_dev_index((int)logicId, i, &eidList[eid_current_cnt], &left);
        if (ret != 0) {
            continue;
        }
        eid_space_left -= left;
        eid_current_cnt += left;
    }
    (*eidCnt) = eid_current_cnt;
    return 0;
}

int HalGetUBEntityList(int phyId, UEList *ueList)
{
    if (ueList == NULL) {
        return 0;
    }
    (void)memset_s(ueList, sizeof(UEList), 0x00, sizeof(UEList));
    unsigned int logicId = 0;
    if (hal_get_logicid_from_phyid((unsigned int)phyId, &logicId) != 0) {
        return -1;
    }
    int ret = dcmiv2_get_urma_device_cnt((int)logicId, &ueList->ueNum);
    if (ret != 0) {
        return ret;
    }
    for (size_t i = 0; i < ueList->ueNum; ++i) {
        int num = MAX_EID_PER_UE;
        ret = dcmiv2_get_eid_list_by_urma_dev_index((int)logicId, i,
        ueList->ueList[i].eidList, &num);
        if (ret != 0) {
            continue;
        }
        ueList->ueList[i].eidNum = (unsigned int)num;
    }
    return 0;
}

int hal_get_device_pcie_info(int phyId, struct dcmi_pcie_info_all* pcieInfo)
{
    unsigned int logicId = 0;
    if (hal_get_logicid_from_phyid((unsigned int)phyId, &logicId) != 0) {
        return -1;
    }
    return dcmiv2_get_device_pcie_info(logicId, pcieInfo);
}

int hal_get_spod_info(int phyId, struct dcmi_spod_info* spodInfo)
{
    unsigned int logicId = 0;
    if (hal_get_logicid_from_phyid((unsigned int)phyId, &logicId) != 0) {
        return -1;
    }
    unsigned int bufSize = sizeof(struct dcmi_spod_info);
    return dcmiv2_get_device_info(logicId, DCMI_MAIN_CMD_CHIP_INF, DCMI_CHIP_INFO_SUB_CMD_SPOD_INFO, spodInfo, &bufSize);
}

int hal_get_npu_count()
{
#define MAX_NPU_COUNT (64)
#define MAX_DAVINCI_DEV_LEN (64)
    int count = 0;
    for (int i = 0; i < MAX_NPU_COUNT; ++i) {
        char davinci_dev[MAX_DAVINCI_DEV_LEN] = {0};
        sprintf_s(davinci_dev, sizeof(davinci_dev), "/dev/davinci%d", i);
        if (access(davinci_dev, F_OK) == 0) {
            count++;
        }
    }
    return count;
}

int hal_get_logicid_from_phyid(unsigned int phyId, unsigned int* logicId)
{
    if (phyId >= MAX_NPU_NUM) {
        return -1;
    }
    static unsigned int idCache[MAX_NPU_NUM] = {0};
    static int isInit = 0;
    static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&mutex);
    if (isInit == 0) {
        for (int i = 0; i < MAX_NPU_NUM; ++i) {
            idCache[i] = INVALID_LOGICID;
        }
        isInit = 1;
    }

    if (idCache[phyId] != INVALID_LOGICID) {
        *logicId = idCache[phyId];
        pthread_mutex_unlock(&mutex);
        return 0;
    }
    pthread_mutex_unlock(&mutex);
    if (load_dcmi() != 0) {
        return -1;
    }
    int ret = -1;
    for (int i = 0; i < MAX_RETRY_TIME; ++i) {
        ret = get_logicid_from_phyid(phyId, logicId);
        if (ret == 0) {
            pthread_mutex_lock(&mutex);
            idCache[phyId] = *logicId;
            pthread_mutex_unlock(&mutex);
            break;
        }
        sleep(1);
    }
    return ret;
}


// 去除字符串首尾的空白字符
static char* trim_whitespace(char *str) {
    char *end;

    // 去除开头空格
    while(isspace((unsigned char)*str)){
        str++;
    }
    // 如果字符串全是空格，返回空字符串
    if(*str == 0) {
        return str;
    }

    // 去除结尾空格
    end = str + strlen(str) - 1;
    while(end > str && isspace((unsigned char)*end)) {
        end--;
    }
    // 添加字符串结束符
    end[1] = '\0';
    return str;
}

/**
 * @brief 解析ascend_install.info文件，获取指定key的value
 * @param value_buf 存储结果的缓冲区
 * @param buf_size 缓冲区大小
 * @return 成功返回0，失败返回-1值
 */
int hal_get_driver_install_path(char *value_buf, size_t buf_size) {
    FILE *fp = NULL;
    char *line = NULL;
    size_t len = 0;
    ssize_t read;
    // 参数合法性检查
    if (value_buf == NULL || buf_size == 0) {
        return -1;
    }
    // 初始化缓冲区
    value_buf[0] = '\0';

    // 打开文件
    fp = fopen("/etc/ascend_install.info", "r");
    if (fp == NULL) {
        if (strcpy_s(value_buf, buf_size, DRIVER_DRFAULT_INSTALL_PATH) != 0) {
            return -1;
        }
        return 0;
    }

    // 逐行读取文件
    while ((read = getline(&line, &len, fp)) != -1) {
        // 去除换行符
        char *newline = strchr(line, '\n');
        if (newline) *newline = '\0';

        // 查找等号位置
        char *equal_sign = strchr(line, '=');
        if (equal_sign == NULL) {
            continue;  // 跳过没有等号的行
        }

        // 分割key和value
        *equal_sign = '\0';
        char *key = trim_whitespace(line);
        char *value = trim_whitespace(equal_sign + 1);

        // 匹配目标key
        if (strcmp(key, TARGET_KEY) == 0) {
            // 检查缓冲区大小
            if (strlen(value) + 1 > buf_size) {
                break;
            }
            // 复制value到缓冲区
            errno_t ret = strcpy_s(value_buf, buf_size, value);
            if (ret != 0) {
                break;
            }
            value_buf[buf_size - 1] = '\0';
            break;
        }
    }

    // 释放资源
    if (line) {
        free(line);
    }
    if (fp) {
        fclose(fp);
    }
    if (strlen(value_buf) == 0) {
        // 默认值兜底
        if (strcpy_s(value_buf, buf_size, DRIVER_DRFAULT_INSTALL_PATH) != 0) {
            return -1;
        }
    }
    return 0;
}
