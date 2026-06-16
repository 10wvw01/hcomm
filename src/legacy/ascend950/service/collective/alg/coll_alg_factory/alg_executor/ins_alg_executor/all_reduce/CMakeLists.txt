if(TARGET hccl_v2)
    target_include_directories(hccl_v2 PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_sources(hccl_v2 PRIVATE
            ins_all_reduce_parallel_executor.cc
            ins_all_reduce_sole_executor.cc
            ins_v2_all_reduce_sole_executor.cc
            ins_all_reduce_parallel_executor_opt.cc
    )
endif()

if(TARGET ccl_kernel)
    target_include_directories(ccl_kernel PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_sources(ccl_kernel PRIVATE
            ins_all_reduce_parallel_executor.cc
            ins_all_reduce_sole_executor.cc
            ins_v2_all_reduce_sole_executor.cc
            ins_all_reduce_parallel_executor_opt.cc
    )
endif()