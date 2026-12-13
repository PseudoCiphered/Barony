# - Locate FMOD library (By Matt Raykowski, OpenNeL Project http://www.opennel.org/)
# http://www.opennel.org/fisheye/browse/~raw,r=1353/NeL/trunk/nel/CMakeModules/FindFMOD.cmake
# (with permission to relicense as LGPL-with-staticlink-exemption by Matt Raykowski)
# This module defines
#  FMOD_LIBRARY, the library to link against
#  FMOD_FOUND, if false, do not try to link to FMOD
#  FMOD_INCLUDE_DIR, where to find headers.

IF(FMOD_LIBRARY AND FMOD_INCLUDE_DIR)
  # in cache already
  SET(FMOD_FIND_QUIETLY TRUE)
ENDIF(FMOD_LIBRARY AND FMOD_INCLUDE_DIR)

FIND_PATH(FMOD_INCLUDE_DIR
  fmod.hpp
  PATHS
  $ENV{FMOD_DIR}/api/core/inc/
  /usr/local/include/
  /usr/local/include/fmodstudio/
  /usr/include/
  /usr/include/fmodstudio/
  /opt/local/include/
  /opt/local/include/fmodstudio/
  /opt/include/
  /opt/include/fmodstudio/
  ${CMAKE_SOURCE_DIR}/../deps/include/
)

# Select a library built for the active target platform. Do not let a cached
# Windows DLL/import library leak into a native Linux build.
if(WIN32)
  FIND_LIBRARY(FMOD_LIBRARY
    NAMES fmod64 fmod libfmod fmod_vc
    PATHS
      "$ENV{FMOD_DIR}/api/core/lib/x86_64/"
      "$ENV{FMOD_DIR}/api/core/lib/"
      "${CMAKE_SOURCE_DIR}/../deps/lib/"
      /usr/local/lib64
      /usr/local/lib
  )
elseif(APPLE)
  FIND_LIBRARY(FMOD_LIBRARY
    NAMES fmod libfmod fmodL
    PATHS
      "$ENV{FMOD_DIR}/api/core/lib/"
      "${CMAKE_SOURCE_DIR}/../deps/lib/"
      /usr/local/lib64
      /usr/local/lib
      /opt/local/lib
  )
else()
  # On native Linux, reject cached Windows paths and search only ELF-friendly
  # library suffixes. The Barony deps/lib copy is preferred; the FMOD SDK path
  # and standard Linux locations remain supported.
  if(FMOD_LIBRARY AND NOT "${FMOD_LIBRARY}" MATCHES "\\.so([.][0-9]+)*$")
    unset(FMOD_LIBRARY CACHE)
    unset(FMOD_LIBRARY)
  endif()
  set(_BARONY_SAVED_FMOD_SUFFIXES "${CMAKE_FIND_LIBRARY_SUFFIXES}")
  set(CMAKE_FIND_LIBRARY_SUFFIXES ".so" ".a")
  FIND_LIBRARY(FMOD_LIBRARY
    NAMES fmodL fmod
    PATHS
      "${CMAKE_SOURCE_DIR}/../deps/lib/"
      "$ENV{FMOD_DIR}/api/core/lib/x86_64/"
      "$ENV{FMOD_DIR}/api/core/lib/"
      /usr/local/lib64
      /usr/local/lib
      /usr/lib64
      /usr/lib
      /opt/local/lib64
      /opt/local/lib
      /opt/lib64
      /opt/lib
  )
  set(CMAKE_FIND_LIBRARY_SUFFIXES "${_BARONY_SAVED_FMOD_SUFFIXES}")
  unset(_BARONY_SAVED_FMOD_SUFFIXES)
endif()

if (FMOD_LIBRARY)
  MESSAGE(STATUS "Found FMOD_LIBRARY: ${FMOD_LIBRARY}")
endif(FMOD_LIBRARY)
if (FMOD_INCLUDE_DIR)
  MESSAGE(STATUS "Found FMOD_INCLUDE_DIR: ${FMOD_INCLUDE_DIR}")
endif(FMOD_INCLUDE_DIR)

IF(FMOD_LIBRARY AND FMOD_INCLUDE_DIR)
  SET(FMOD_FOUND "YES")
  SET( FMOD_LIBRARIES ${FMOD_LIBRARY} )
  IF(NOT FMOD_FIND_QUIETLY)
    MESSAGE(STATUS "Found FMOD: ${FMOD_LIBRARY}")
  ENDIF(NOT FMOD_FIND_QUIETLY)
ELSE(FMOD_LIBRARY AND FMOD_INCLUDE_DIR)
  IF(NOT FMOD_FIND_QUIETLY)
    IF (FMOD_FIND_REQUIRED)
      MESSAGE(FATAL_ERROR "ERROR: Cannot find FMOD!")
    ELSE (FMOD_FIND_REQUIRED)
      MESSAGE(STATUS "Warning: Unable to find FMOD!")
    ENDIF (FMOD_FIND_REQUIRED)
  ENDIF(NOT FMOD_FIND_QUIETLY)
ENDIF(FMOD_LIBRARY AND FMOD_INCLUDE_DIR)
