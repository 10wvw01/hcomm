if(TARGET hccl_v2)
    target_sources(hccl_v2 PRIVATE
            ins_v2_all_to_all_v_sole_executor.cc
    )
endif()

if(TARGET ccl_kernel)
    target_sources(ccl_kernel PRIVATE
    )
endif()