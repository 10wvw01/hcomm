if(TARGET hccl_v2)
    target_include_directories(hccl_v2 PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_sources(hccl_v2 PRIVATE
            ccu_context_alg_base.cc
            ccu_context_utils.cc
    )
endif()
add_subdirectory(all_gather)
add_subdirectory(all_reduce)
add_subdirectory(all_to_all)
add_subdirectory(broadcast)
add_subdirectory(reduce)
add_subdirectory(reduce_scatter)
add_subdirectory(scatter)

if(TARGET ccl_kernel)
    target_include_directories(ccl_kernel PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()
