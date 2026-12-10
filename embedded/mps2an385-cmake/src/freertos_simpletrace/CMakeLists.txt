# freertos_simpletrace
cmake_minimum_required(VERSION 3.12)
project(freertos_simpletrace LANGUAGES C ASM)

# Set module name
set(MODULE_NAME freertos_simpletrace)

# Source files
file(GLOB SRCS *.c)

# Create executable
add_executable_with_binaries(${MODULE_NAME} ${SRCS})

# Link libraries
target_link_libraries(${MODULE_NAME}
    CMSDK_CM3
    CMSIS
    freertos_kernel
    freertos_config
    freertos_hook
)

# Include directories
target_include_directories(${MODULE_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Clock source: 1 = FreeRTOS SysTick (default), 0 = CMSDK TIMER0
# Switch: cmake -B out/freertos_simpletrace -DTRACE_CLOCK=0
set(TRACE_CLOCK 1 CACHE STRING "trace clock source: 1=SysTick, 0=CMSDK TIMER0")
target_compile_definitions(${MODULE_NAME} PRIVATE TRACE_CLOCK=${TRACE_CLOCK})
