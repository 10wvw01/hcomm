# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software; you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").

ifndef ASCEND_HOME_PATH
    $(error "ASCEND_HOME_PATH is not set; source /path/to/Ascend/cann/set_env.sh first")
endif

HCOMM_INCLUDE_DIR ?= $(ASCEND_HOME_PATH)/include/hcomm
HCOMM_LIB_DIR ?= $(ASCEND_HOME_PATH)/lib64
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Werror -fstack-protector-strong
INCS := -I$(HCOMM_INCLUDE_DIR) -I$(ASCEND_HOME_PATH)/include
LIBS := -L$(HCOMM_LIB_DIR) -lhcomm -L$(ASCEND_HOME_PATH)/lib64 -lascendcl \
        -Wl,-rpath,$(HCOMM_LIB_DIR) -Wl,-rpath,$(ASCEND_HOME_PATH)/lib64 \
        -Wl,--copy-dt-needed-entries
TARGET := endpoint_desc_query

.PHONY: all test test-create clean

all:
	g++ $(CXXFLAGS) main.cc $(INCS) $(LIBS) -o $(TARGET)

test: all
	LD_LIBRARY_PATH=$(HCOMM_LIB_DIR):$(ASCEND_HOME_PATH)/lib64:$$LD_LIBRARY_PATH ./$(TARGET) 0

test-create: all
	LD_LIBRARY_PATH=$(HCOMM_LIB_DIR):$(ASCEND_HOME_PATH)/lib64:$$LD_LIBRARY_PATH ./$(TARGET) 0 --create

clean:
	rm -f $(TARGET)
