# Locate RapidJSON headers.

find_path(RAPID_JSON_INCLUDE_DIR
    NAMES rapidjson/rapidjson.h
    HINTS
        "$ENV{HOME}/Documents/Barony/deps/rapidjson-include"
        "${CMAKE_SOURCE_DIR}/deps/rapidjson-include"
        "${CMAKE_SOURCE_DIR}/../deps/rapidjson-include"
    PATH_SUFFIXES
        include
)

include(FindPackageHandleStandardArgs)

find_package_handle_standard_args(RapidJson
    REQUIRED_VARS RAPID_JSON_INCLUDE_DIR
)

mark_as_advanced(RAPID_JSON_INCLUDE_DIR)
