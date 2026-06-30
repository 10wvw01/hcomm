# V2 host rank graph owner moved to src/coll_communicator_mgr/rank_graphs.
# Keep this legacy directory for device-side and compatibility source history.

if(TARGET ccl_kernel)
    target_sources(ccl_kernel PRIVATE
        conn_interface.cc
    )
endif()
