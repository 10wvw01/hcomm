if(TARGET hccl_v2)
    target_include_directories(hccl_v2 PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_sources(hccl_v2 PRIVATE
                ccu_context_all_to_all_mesh1d.cc
                ccu_context_all_to_all_mesh1d_2Die.cc
                ccu_context_all_to_all_mesh2d.cc
                ccu_context_all_to_all_v_mesh1d.cc
                ccu_context_all_to_all_v_mesh2d.cc
                ccu_context_all_to_all_v_mesh2die.cc
                ccu_context_half_alltoallv_mesh1d.cc
    )
endif()
if(TARGET ccl_kernel)
    target_include_directories(ccl_kernel PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()
