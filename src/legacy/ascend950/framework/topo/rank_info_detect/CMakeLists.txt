if(TARGET hccl_v2)
    target_sources(hccl_v2 PRIVATE
        preempt_port_manager.cc
    )
endif()
