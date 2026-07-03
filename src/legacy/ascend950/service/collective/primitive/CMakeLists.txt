if(TARGET hccl_v2)
    target_sources(hccl_v2 PRIVATE
            prim_queue.cc
            prim_translator.cc
            primitive.cc
            prim_rules.cc
    )
endif()

if(TARGET ccl_kernel AND NOT ASC_COMM_ENABLED)
    target_sources(ccl_kernel PRIVATE
            prim_queue.cc
            prim_translator.cc
            primitive.cc
            prim_rules.cc
    )
endif()
