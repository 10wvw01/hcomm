if(TARGET hccl_v2)
    target_include_directories(hccl_v2 PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_sources(hccl_v2 PRIVATE
        rank_info_detect_service.cc
        rank_info_detect_client.cc
        rank_info_detect.cc
        bootstrap_ip.cc
        preempt_port_manager.cc
        rank_info_dispatcher.cc
        socket_agent.cc
    )
endif()
if(TARGET ccl_kernel)
    target_include_directories(ccl_kernel PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()

if(TARGET hcomm)
    target_include_directories(hcomm PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()

if(TARGET hccd)
    target_include_directories(hccd PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()
