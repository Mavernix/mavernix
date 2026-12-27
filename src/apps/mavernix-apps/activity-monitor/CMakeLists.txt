add_executable(mavernix-activity-monitor
    src/main.cpp
    src/Sampler.cpp
    src/Monitor.cpp)
mavernix_app(mavernix-activity-monitor)
install(FILES data/mavernix-activity-monitor.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
