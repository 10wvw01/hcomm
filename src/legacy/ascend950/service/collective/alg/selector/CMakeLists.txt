if(TARGET hccl_v2)
    target_include_directories(hccl_v2 PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_sources(hccl_v2 PRIVATE
            execute_selector.cc
            base_selector.cc
            mc2_selector.cc
            selector_registry.cc
            auto_selector_base.cc
            all_gather_auto_selector.cc
            all_gather_v_auto_selector.cc
            all_reduce_auto_selector.cc
            reduce_scatter_auto_selector.cc
            alltoall_auto_selector.cc
            alltoallv_auto_selector.cc
            alltoallvc_auto_selector.cc
            batch_send_recv_auto_selector.cc
            broadcast_auto_selector.cc
            reduce_auto_selector.cc
            scatter_auto_selector.cc
            send_recv_auto_selector.cc
            all_gather_v_auto_selector.cc
            reduce_scatter_v_auto_selector.cc
    )
endif()
if(TARGET ccl_kernel)
    target_include_directories(ccl_kernel PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()
