LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_MODULE := libra

LOCAL_LDFLAGS += -ldl -lrt


# LOCAL_PATH����build���ļ���LOCAL_SRC_FILES��ϳ�Դ�ļ�, �����Ҫ����
# Դ�����ļ�. ����ҪPATH_BRIDGE����ȥ, PATH_BRIDGE��LOCAL_PATH��ϳ�build
# ������Ҫ��Դ����·��
PATH_BRIDGE		:=

LOCAL_SRC_FILES :=

LOCAL_SRC_FILES += $(PATH_BRIDGE)ra_host.c $(PATH_BRIDGE)ra_host_verbs.c


LOCAL_C_INCLUDES:= 

#������ͷ�ļ�����·��
LOCAL_C_INCLUDES+=$(TOPDIR)inc/network $(TOPDIR)hccl/src/platform/hccp/rdma_agent/inc \
			$(TOPDIR)inc/toolchain $(TOPDIR)inc/driver \
			$(TOPDIR)hccl/src/platform/hccp/rdma_agent/hdc \
			$(TOPDIR)drivers/network/include \
			$(TOPDIR)libc_sec/include \
			$(TOPDIR)hccl/src/platform/hccp/rdma_agent/comm \
                        $(TOPDIR)hccl/src/platform/hccp/rdma_agent/peer
#������������·��
LOCAL_LD_DIRS :=  

LOCAL_CFLAGS += -Werror -std=c11
## add more LOCAL_SRC_FILES and LOCAL_C_INCLUDES

LOCAL_SHARED_LIBRARIES := libc_sec libslog libra_hdc stub/libascend_hal

include $(BUILD_HOST_SHARED_LIBRARY)
