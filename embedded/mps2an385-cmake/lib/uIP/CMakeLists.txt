cmake_minimum_required(VERSION 3.12)
project(uip LANGUAGES C)

include(FetchContent)

# Fetch content using git clone (same pattern as LVGL / FreeRTOS-Kernel)
set(UIP_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/code")

# Only declare and fetch if the source directory doesn't already exist
if(NOT EXISTS "${UIP_SOURCE_DIR}")
  FetchContent_Declare(
    uip-source
    GIT_REPOSITORY https://github.com/adamdunkels/uip.git
    GIT_TAG        uip-1-0
    SOURCE_DIR     "${UIP_SOURCE_DIR}"
    GIT_SHALLOW    TRUE
    GIT_PROGRESS   TRUE
  )

  message(STATUS "Fetching uIP source into ${UIP_SOURCE_DIR}")
  FetchContent_MakeAvailable(uip-source)
else()
  message(STATUS "uIP already exists at ${UIP_SOURCE_DIR}, skipping fetch.")
endif()

# Upstream uIP ships without CMake support. Build it from here without
# modifying anything under code/.

add_library(uip STATIC
  code/uip/uip.c
  code/uip/uip_arp.c
  code/uip/timer.c
  code/uip/uiplib.c
  code/uip/psock.c
)

# Upstream headers are marked SYSTEM so their warnings do not leak into
# consumer targets; the local config dir stays a normal include path.
target_include_directories(uip
  PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/config
  SYSTEM PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/code/uip
    # uip-conf.h includes webserver.h for UIP_APPCALL / uip_tcp_appstate_t
    ${CMAKE_CURRENT_LIST_DIR}/code/apps/webserver
)

set_target_properties(uip PROPERTIES
  C_STANDARD 99
  C_STANDARD_REQUIRED ON
)

# Silence warnings in unmodified upstream uIP v1.0 code (old C style).
# -Wno-header-guard is PUBLIC because lc-switch.h's guard typo triggers
# in every consumer that includes uip.h.
target_compile_options(uip
  PUBLIC
    -Wno-header-guard
  PRIVATE
    -Wno-unused-label
    -Wno-unused-const-variable
    -Wno-pointer-sign
    -Wno-unused-but-set-variable
)

# Upstream web server application (httpd)
add_library(uip_apps_webserver STATIC
  code/apps/webserver/httpd.c
  code/apps/webserver/http-strings.c
  code/apps/webserver/httpd-fs.c
  code/apps/webserver/httpd-cgi.c
)

target_include_directories(uip_apps_webserver
  SYSTEM PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/code/apps/webserver
)

target_link_libraries(uip_apps_webserver PUBLIC uip)

set_target_properties(uip_apps_webserver PROPERTIES
  C_STANDARD 99
  C_STANDARD_REQUIRED ON
)

target_compile_options(uip_apps_webserver PRIVATE
  -Wno-pointer-sign
  -Wno-unused-but-set-variable
)

add_subdirectory(port)
