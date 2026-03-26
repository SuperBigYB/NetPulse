add_executable(netpulse-desktop
  src/main.cpp
  src/http_server.cpp
  src/capture_service.cpp
)

target_include_directories(netpulse-desktop PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(netpulse-desktop PRIVATE
  netpulse_core
  PcapPlusPlus::Pcap++
)

if(TARGET hv_static)
  target_link_libraries(netpulse-desktop PRIVATE hv_static)
elseif(TARGET hv)
  target_link_libraries(netpulse-desktop PRIVATE hv)
else()
  message(FATAL_ERROR "libhv target not found")
endif()

if(UNIX AND NOT APPLE)
  target_link_libraries(netpulse-desktop PRIVATE pthread)
endif()

if(WIN32)
  target_link_libraries(netpulse-desktop PRIVATE ws2_32)
endif()

if(DEFINED libhv_SOURCE_DIR)
  target_include_directories(netpulse-desktop PRIVATE
    ${libhv_SOURCE_DIR}
    ${libhv_SOURCE_DIR}/include
    ${libhv_BINARY_DIR}
  )
endif()
