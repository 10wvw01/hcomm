if(TARGET hccl_v2)
    target_sources(hccl_v2 PRIVATE
        conn_interface.cc
    )
endif()

if(TARGET ccl_kernel AND NOT ASC_COMM_ENABLED)
    target_sources(ccl_kernel PRIVATE
        conn_interface.cc
    )
endif()