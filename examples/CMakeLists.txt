add_executable(StratiumEngine.2D.Demo
    2DPhysicsDemo.cpp
)
target_link_libraries(StratiumEngine.2D.Demo PRIVATE Stratium::Core)
stratium_copy_mingw_runtime(StratiumEngine.2D.Demo)

add_executable(StratiumEngine.3D.Demo
    3DRendererDemo.cpp
)
target_link_libraries(StratiumEngine.3D.Demo PRIVATE Stratium::Core)
stratium_copy_mingw_runtime(StratiumEngine.3D.Demo)
