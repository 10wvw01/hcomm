if(TARGET hccl_v2)
    target_include_directories(hccl_v2 PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_sources(hccl_v2 PRIVATE
            ccu_context_broadcast_mesh1d_mem2mem.cc
            ccu_context_broadcast_mesh1d.cc
            ccu_context_broadcast_mesh2d_mem2mem.cc
            ccu_context_broadcast_mesh2d.cc
            ccu_context_broadcast_nhr1d_mem2mem.cc
    )
endif()
if(TARGET ccl_kernel)
    target_include_directories(ccl_kernel PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()
