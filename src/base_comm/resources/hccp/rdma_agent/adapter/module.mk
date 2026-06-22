LOCAL_PATH 		:= 	$(call my-dir)

include $(CLEAR_VARS)

LOCAL_MODULE 	:= 	libra_adp

LOCAL_LDFLAGS	+= 	-lrt


# LOCAL_PATH����build���ļ���LOCAL_SRC_FILES��ϳ�Դ�ļ�, �����Ҫ����
# Դ�����ļ�. ����ҪPATH_BRIDGE����ȥ, PATH_BRIDGE��LOCAL_PATH��ϳ�build
# ������Ҫ��Դ����·��
PATH_BRIDGE		:=

LOCAL_SRC_FILES :=

LOCAL_SRC_FILES += $(PATH_BRIDGE)ra_adp.c $(PATH_BRIDGE)ra_adp_verbs.c

LOCAL_C_INCLUDES :=
#������ͷ�ļ�����·��
LOCAL_C_INCLUDES+= $(TOPDIR)inc/driver \
			$(TOPDIR)inc/network \
			$(TOPDIR)inc/toolchain \
			$(TOPDIR)libc_sec/include \
			$(TOPDIR)drivers/network/include \
			$(TOPDIR)drivers/network/hccp/rdma_agent/inc \
			$(TOPDIR)drivers/network/hccp/rdma_agent/hdc/ \
			$(TOPDIR)drivers/network/hccp/rdma_agent/comm/ \
			$(TOPDIR)drivers/network/hccp/rdma_service
#������������·��
LOCAL_LD_DIRS :=  

LOCAL_CFLAGS += -Werror -L./

## add more LOCAL_SRC_FILES and LOCAL_C_INCLUDES

LOCAL_SHARED_LIBRARIES := librs libascend_hal libc_sec libslog
LOCAL_CFLAGS += -DCONFIG_SSL

include $(BUILD_SHARED_LIBRARY)
