if(TARGET hccl_v2)
    target_sources(hccl_v2 PRIVATE
        changed_rank_info.cc
    )
endif()

if(TARGET ccl_kernel)
    target_sources(ccl_kernel PRIVATE
    )
endif()