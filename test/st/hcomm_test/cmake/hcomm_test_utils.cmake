# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software; you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# -----------------------------------------------------------------------------------------------------------
# EnsureSharedOrStub：找不到真实库时自动生成极简 stub shared lib 保链接（迁自 hcomm-dev test/hlt CMakeLists）。
# 用法: EnsureSharedOrStub(<name> <out_var> [<path1> <path2> ...])
# -----------------------------------------------------------------------------------------------------------
function(EnsureSharedOrStub name out_var)
    set(_paths ${ARGN})
    find_library(_found NAMES ${name} PATHS ${_paths})
    if(_found)
        set(${out_var} ${_found} PARENT_SCOPE)
        return()
    endif()

    # 生成极简 C++ stub
    set(_dir ${CMAKE_BINARY_DIR}/stubs)
    file(MAKE_DIRECTORY ${_dir})
    set(_src ${_dir}/${name}_stub.cpp)
    file(WRITE ${_src} "extern \"C\" int __stub_placeholder_${name}(void) { return 0; }\n")

    set(_target ${name}_stub_target)
    if(NOT TARGET ${_target})
        add_library(${_target} SHARED ${_src})
        set_target_properties(${_target} PROPERTIES OUTPUT_NAME "${name}" LINKER_LANGUAGE CXX)
    endif()

    set(${out_var} ${_target} PARENT_SCOPE)
endfunction()
