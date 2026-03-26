# nDPI: prefer system install (Linux: libndpi-dev, macOS: brew install ndpi)
# Windows MSVC: provide NDPI_ROOT / CMAKE_PREFIX_PATH with headers + ndpi.lib, or use -DNETPULSE_USE_NDPI=OFF
option(NETPULSE_USE_NDPI "Link nDPI for L7 classification (recommended)" ON)

set(NETPULSE_HAVE_NDPI FALSE)

if(NETPULSE_USE_NDPI)
  find_path(NDPI_INCLUDE_DIR NAMES ndpi_api.h PATHS
    "${NDPI_ROOT}/include"
    "${NDPI_ROOT}/include/ndpi"
    "${CMAKE_PREFIX_PATH}/include"
    /usr/include /usr/local/include
    /opt/homebrew/include
    PATH_SUFFIXES ndpi ""
  )
  find_library(NDPI_LIBRARY NAMES ndpi libndpi PATHS
    "${NDPI_ROOT}/lib"
    "${CMAKE_PREFIX_PATH}/lib"
    /usr/lib /usr/local/lib
    /opt/homebrew/lib
  )
  if(NDPI_INCLUDE_DIR AND NDPI_LIBRARY)
    set(NETPULSE_HAVE_NDPI TRUE)
    message(STATUS "nDPI: ${NDPI_LIBRARY}")
  else()
    if(NOT WIN32)
      find_package(PkgConfig QUIET)
      if(PkgConfig_FOUND)
        pkg_check_modules(PC_NDPI QUIET libndpi)
        if(PC_NDPI_FOUND)
          set(NDPI_INCLUDE_DIR ${PC_NDPI_INCLUDE_DIRS})
          set(NDPI_LIBRARY ${PC_NDPI_LINK_LIBRARIES})
          set(NETPULSE_HAVE_NDPI TRUE)
          message(STATUS "nDPI (pkg-config): ${PC_NDPI_VERSION}")
        endif()
      endif()
    endif()
  endif()

  if(NOT NETPULSE_HAVE_NDPI)
    message(WARNING "nDPI not found — building with heuristic L4-only classification. "
      "Install libndpi (e.g. apt install libndpi-dev, brew install ndpi) or set NDPI_ROOT.")
  endif()
endif()
