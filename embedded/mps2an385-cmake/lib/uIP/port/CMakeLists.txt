cmake_minimum_required(VERSION 3.12)
project(uip_port LANGUAGES C)

# MPS2-AN385 / QEMU LAN9118 Ethernet driver + uIP clock port
add_library(uip_port STATIC
  lan9118_uip.c
  clock_arch.c
  uip_port.c
)

target_include_directories(uip_port
  PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}
)

target_link_libraries(uip_port PUBLIC uip CMSDK_CM3)
