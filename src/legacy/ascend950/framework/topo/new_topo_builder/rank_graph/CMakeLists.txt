# V2 host rank graph owner moved to src/coll_communicator_mgr/rank_graphs.

if(TARGET ccl_kernel)
    target_sources(ccl_kernel PRIVATE
        net_instance.cc
        rank_graph.cc
    )
endif()
