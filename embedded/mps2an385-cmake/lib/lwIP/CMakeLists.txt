cmake_minimum_required(VERSION 3.12)
project(lwip LANGUAGES C)

include(FetchContent)

# Fetch content using git clone (same pattern as uIP / LVGL / FreeRTOS-Kernel)
set(LWIP_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/code")

# Only declare and fetch if the source directory doesn't already exist
if(NOT EXISTS "${LWIP_SOURCE_DIR}")
  FetchContent_Declare(
    lwip-source
    GIT_REPOSITORY https://github.com/lwip-tcpip/lwip.git
    GIT_TAG        STABLE-2_2_1_RELEASE
    SOURCE_DIR     "${LWIP_SOURCE_DIR}"
    GIT_SHALLOW    TRUE
    GIT_PROGRESS   TRUE
  )

  message(STATUS "Fetching lwIP source into ${LWIP_SOURCE_DIR}")
  FetchContent_MakeAvailable(lwip-source)
else()
  message(STATUS "lwIP already exists at ${LWIP_SOURCE_DIR}, skipping fetch.")
endif()

# Upstream lwIP ships without a bare-metal CMake target (its CMakeLists.txt only
# builds the unix example app). Build the core from here without modifying
# anything under code/.
set(LWIP_DIR "${LWIP_SOURCE_DIR}")

add_library(lwip STATIC
  code/src/core/init.c
  code/src/core/def.c
  code/src/core/dns.c
  code/src/core/inet_chksum.c
  code/src/core/ip.c
  code/src/core/mem.c
  code/src/core/memp.c
  code/src/core/netif.c
  code/src/core/pbuf.c
  code/src/core/raw.c
  code/src/core/stats.c
  code/src/core/sys.c
  code/src/core/altcp.c
  code/src/core/altcp_alloc.c
  code/src/core/altcp_tcp.c
  code/src/core/tcp.c
  code/src/core/tcp_in.c
  code/src/core/tcp_out.c
  code/src/core/timeouts.c
  code/src/core/udp.c
  code/src/core/ipv4/acd.c
  code/src/core/ipv4/autoip.c
  code/src/core/ipv4/dhcp.c
  code/src/core/ipv4/etharp.c
  code/src/core/ipv4/icmp.c
  code/src/core/ipv4/igmp.c
  code/src/core/ipv4/ip4_frag.c
  code/src/core/ipv4/ip4.c
  code/src/core/ipv4/ip4_addr.c
  code/src/netif/ethernet.c
)

# Upstream lwIP HTTP server app
add_library(lwip_apps_http STATIC
  code/src/apps/http/httpd.c
  code/src/apps/http/fs.c
)

# Upstream headers are marked SYSTEM so their warnings do not leak into
# consumer targets; the local config dir stays a normal include path.
target_include_directories(lwip
  PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/config
  SYSTEM PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/code/src/include
)

target_include_directories(lwip_apps_http
  SYSTEM PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/code/src/include
    ${CMAKE_CURRENT_LIST_DIR}/code/src/apps/http
)

target_link_libraries(lwip_apps_http PUBLIC lwip)

set_target_properties(lwip lwip_apps_http PROPERTIES
  C_STANDARD 99
  C_STANDARD_REQUIRED ON
)

# Silence warnings in unmodified upstream lwIP code.
target_compile_options(lwip
  PRIVATE
    -Wno-unused-parameter
    -Wno-sign-compare
    -Wno-type-limits
    -Wno-address
    -Wno-missing-field-initializers
)

target_compile_options(lwip_apps_http
  PRIVATE
    -Wno-unused-parameter
    -Wno-sign-compare
    -Wno-address
    -Wno-missing-field-initializers
    -Wno-unused-but-set-variable
)

add_subdirectory(port)
