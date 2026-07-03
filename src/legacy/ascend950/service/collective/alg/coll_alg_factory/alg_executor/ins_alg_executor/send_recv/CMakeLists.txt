if(TARGET hccl_v2)
    target_sources(hccl_v2 PRIVATE
            ins_batchSendRecv_executor.cc
            ins_recv_executor.cc
            ins_send_executor.cc
            ins_v2_send_executor.cc
            ins_v2_recv_executor.cc
            ins_v2_batchSendRecv_executor.cc
    )
endif()

if(TARGET ccl_kernel AND NOT ASC_COMM_ENABLED)
    target_sources(ccl_kernel PRIVATE
            ins_batchSendRecv_executor.cc
            ins_recv_executor.cc
            ins_send_executor.cc
    )
endif()