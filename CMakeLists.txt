cmake_minimum_required(VERSION 3.21) # PROJECT_IS_TOP_LEVEL

project(abo_host
        VERSION 0.1.0
        DESCRIPTION "Anybus ONE host library: Fast SPI driver, message channel and parameter server"
        LANGUAGES C)

# A project adds the library with add_subdirectory() and links abo_host:
#
#   set(ONE_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/config")
#   set(ONE_SETTINGS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/port")
#   add_subdirectory(lib/abo-host)
#   target_link_libraries(my_app PRIVATE abo_host)
#
# The project implements abo_port.h and gives its settings in abo_settings.h.
# Built on its own, the library compiles against the test configuration in
# ci/config and the settings in ci/settings.

# ------------------------------------------------------------------------------
# Options
# ------------------------------------------------------------------------------

if(PROJECT_IS_TOP_LEVEL)
    set(ONE_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ci/config" CACHE PATH
        "Directory holding the Anybus Studio generated headers")
    set(ONE_SETTINGS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ci/settings" CACHE PATH
        "Directory holding the project's abo_settings.h")
endif()
if(ONE_CONFIG_DIR)
    get_filename_component(ONE_CONFIG_DIR "${ONE_CONFIG_DIR}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")
endif()
if(ONE_SETTINGS_DIR)
    get_filename_component(ONE_SETTINGS_DIR "${ONE_SETTINGS_DIR}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")
endif()
if(NOT ONE_CONFIG_DIR)
    message(FATAL_ERROR "Set ONE_CONFIG_DIR to the directory holding the headers Anybus Studio "
        "generated for your configuration, before add_subdirectory() of abo-host.")
endif()

function(abo_host_require_config_header name)
    if(NOT EXISTS "${ONE_CONFIG_DIR}/${name}")
        message(FATAL_ERROR "${ONE_CONFIG_DIR} has no ${name}. Put the headers Anybus Studio "
            "generated for your configuration there.")
    endif()
endfunction()

abo_host_require_config_header(abo_spi_config.h)

if(NOT ONE_SETTINGS_DIR OR NOT EXISTS "${ONE_SETTINGS_DIR}/abo_settings.h")
    message(FATAL_ERROR "Set ONE_SETTINGS_DIR to the directory holding your abo_settings.h, "
        "before add_subdirectory() of abo-host. An empty one keeps every default.")
endif()

if(MSVC)
    set(ABO_HOST_WARNINGS /W4 /wd4204)
else()
    set(ABO_HOST_WARNINGS -Wall -Wextra -pedantic)
endif()

# ------------------------------------------------------------------------------
# The Fast SPI driver
# ------------------------------------------------------------------------------

set(ABO_HOST_DRIVER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/lib/abo-driver-spi")
foreach(submodule abo-driver-spi/inc/abo_spi.h abo-message-channel/inc/msgc/msgc.h)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/lib/${submodule}")
        message(FATAL_ERROR "abo-host has no lib/${submodule}. "
            "Run: git submodule update --init --recursive")
    endif()
endforeach()

add_library(abo_spi STATIC
    "${ABO_HOST_DRIVER_DIR}/src/abo_spi.c"
    "${ABO_HOST_DRIVER_DIR}/src/abo_spi_bytes.c"
    "${ABO_HOST_DRIVER_DIR}/src/abo_spi_frame.c"
    "${ABO_HOST_DRIVER_DIR}/src/abo_spi_channel.c")
target_include_directories(abo_spi PUBLIC "${ABO_HOST_DRIVER_DIR}/inc" "${ONE_CONFIG_DIR}" "${ONE_SETTINGS_DIR}"
    PRIVATE "${ABO_HOST_DRIVER_DIR}/src")
target_compile_definitions(abo_spi PUBLIC ABO_SPI_SETTINGS_FILE="abo_settings.h")
set(ABO_HOST_TARGETS abo_spi)

# What the application links: the driver, abo_port.h, and with a message
# channel everything below.
add_library(abo_host INTERFACE)
target_include_directories(abo_host INTERFACE inc)
target_link_libraries(abo_host INTERFACE abo_spi)

# ------------------------------------------------------------------------------
# The message channel, when the configuration has one: abo_spi_config.h then
# gives the frame a message channel area (ABO_SPI_MSGC_AREA_SIZE above 0), and
# abo_msgc_config.h describes the channel.
# ------------------------------------------------------------------------------

# A new abo_spi_config.h may add or remove the area: configure again when it changes.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ONE_CONFIG_DIR}/abo_spi_config.h")

file(STRINGS "${ONE_CONFIG_DIR}/abo_spi_config.h" ABO_HOST_MSGC_AREA_LINE
     REGEX "^#define[ \t]+ABO_SPI_MSGC_AREA_SIZE[ \t]")
if(ABO_HOST_MSGC_AREA_LINE MATCHES "ABO_SPI_MSGC_AREA_SIZE[ \t]+\\(?(0[xX][0-9A-Fa-f]+|[0-9]+)[uU]?\\)?[ \t]*$")
    math(EXPR ABO_HOST_MSGC_AREA_SIZE "${CMAKE_MATCH_1}")
elseif(ABO_HOST_MSGC_AREA_LINE)
    message(FATAL_ERROR "abo-host cannot read the message channel area size in: ${ABO_HOST_MSGC_AREA_LINE}")
else()
    set(ABO_HOST_MSGC_AREA_SIZE 0)
endif()

if(ABO_HOST_MSGC_AREA_SIZE GREATER 0)
    set(ABO_HOST_WITH_MSGC ON)
    message(STATUS "Message channel area of ${ABO_HOST_MSGC_AREA_SIZE} bytes: building the message channel")
else()
    set(ABO_HOST_WITH_MSGC OFF)
    message(STATUS "No message channel area: cyclic data only")
endif()

if(ABO_HOST_WITH_MSGC)
    abo_host_require_config_header(abo_msgc_config.h)

    # The message channel library. SPI link only: the UART link sources are not built.
    add_subdirectory(lib/abo-message-channel)
    target_include_directories(msgc PUBLIC inc "${ONE_CONFIG_DIR}" "${ONE_SETTINGS_DIR}")
    target_compile_definitions(msgc PUBLIC MSGC_PORT_CONFIG_FILE="abo_msgc_port.h")

    # A msgc channel with its streams, buffers and Configuration ID check from the
    # generated abo_msgc_config.h. Link independent.
    add_library(abo_msgc_channel STATIC src/abo_msgc_channel.c)
    target_include_directories(abo_msgc_channel PUBLIC inc)
    target_link_libraries(abo_msgc_channel PUBLIC msgc)

    # msgc's SPI link on top of the unchanged driver.
    add_library(abo_spi_msgc STATIC src/abo_spi_msgc.c)
    target_include_directories(abo_spi_msgc PUBLIC inc)
    target_link_libraries(abo_spi_msgc PUBLIC abo_spi msgc)

    # The parameter server: msgc service 1, Get and Set through application callbacks.
    add_library(abo_param_server STATIC src/abo_param_server.c)
    target_include_directories(abo_param_server PUBLIC inc)
    target_link_libraries(abo_param_server PUBLIC msgc)

    target_link_libraries(abo_host INTERFACE abo_msgc_channel abo_spi_msgc abo_param_server)
    list(APPEND ABO_HOST_TARGETS msgc abo_msgc_channel abo_spi_msgc abo_param_server)
endif()

foreach(target IN LISTS ABO_HOST_TARGETS)
    target_compile_options(${target} PRIVATE ${ABO_HOST_WARNINGS})
endforeach()
set_target_properties(${ABO_HOST_TARGETS} PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
