# V2 rank graph sources live under src/coll_communicator_mgr/rank_graph.
# hcomm owns the host implementation; hccl_v2 keeps only the bridge used by legacy callers.

if(TARGET ccl_kernel)
    target_sources(ccl_kernel PRIVATE
        net_instance.cc
        rank_graph.cc
    )
endif()
