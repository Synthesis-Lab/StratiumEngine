add_executable(StratiumEngine.2D.Demo
    2DPhysicsDemo.cpp
)
target_link_libraries(StratiumEngine.2D.Demo PRIVATE Stratium::Core)
stratium_copy_mingw_runtime(StratiumEngine.2D.Demo)

add_executable(StratiumEngine.2D.Renderer.Demo
    2DRendererDemo.cpp
)
target_link_libraries(StratiumEngine.2D.Renderer.Demo PRIVATE Stratium::Core)
stratium_copy_mingw_runtime(StratiumEngine.2D.Renderer.Demo)

add_executable(StratiumEngine.3D.Demo
    3DRendererDemo.cpp
)
target_link_libraries(StratiumEngine.3D.Demo PRIVATE Stratium::Core)
stratium_copy_mingw_runtime(StratiumEngine.3D.Demo)

add_executable(StratiumEngine.3D.Physics.Demo
    3DPhysicsDemo.cpp
)
target_link_libraries(StratiumEngine.3D.Physics.Demo PRIVATE Stratium::Core)
stratium_copy_mingw_runtime(StratiumEngine.3D.Physics.Demo)
