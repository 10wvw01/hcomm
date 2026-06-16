if(TARGET hccl_v2)
    target_include_directories(hccl_v2 PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_sources(hccl_v2 PRIVATE
            prim_queue.cc
            prim_translator.cc
            primitive.cc
            prim_rules.cc
    )
endif()

if(TARGET ccl_kernel)
    target_include_directories(ccl_kernel PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_sources(ccl_kernel PRIVATE
            prim_queue.cc
            prim_translator.cc
            primitive.cc
            prim_rules.cc
    )
endif()
