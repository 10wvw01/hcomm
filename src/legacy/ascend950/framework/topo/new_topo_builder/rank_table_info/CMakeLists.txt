# V2 host rank table owner moved to src/coll_communicator_mgr/rank_graphs.

if(TARGET ccl_kernel)
    target_sources(ccl_kernel PRIVATE
        rank_level_info.cc
        rank_table_info.cc
        new_rank_info.cc
        control_plane.cc
        address_info.cc
    )
endif()
