add_library(netpulse_core STATIC
  src/engine.cpp
  src/ip_parse.cpp
  src/storage_index.cpp
)

target_include_directories(netpulse_core
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if(NETPULSE_HAVE_NDPI)
  target_include_directories(netpulse_core PRIVATE ${NDPI_INCLUDE_DIR})
  target_link_libraries(netpulse_core PUBLIC ${NDPI_LIBRARY})
endif()
target_compile_definitions(netpulse_core PUBLIC NETPULSE_HAVE_NDPI=$<BOOL:${NETPULSE_HAVE_NDPI}>)

find_package(SQLite3 REQUIRED)
target_link_libraries(netpulse_core PUBLIC SQLite::SQLite3)

if(UNIX AND NOT APPLE)
  target_link_libraries(netpulse_core PUBLIC pthread)
endif()
