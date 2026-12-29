cmake_minimum_required(VERSION 3.12)
project(lwip_port LANGUAGES C)

# MPS2-AN385 / QEMU LAN9118 Ethernet netif + lwIP sys glue
add_library(lwip_port STATIC
  lan9118_netif.c
  lwip_sys.c
)

target_include_directories(lwip_port
  PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}
)

target_link_libraries(lwip_port PUBLIC lwip CMSDK_CM3)
