cmake_minimum_required(VERSION 3.24)

project(XPlaneTogether VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
  set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "Target macOS architecture")
endif()
if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET 12.0 CACHE STRING "Minimum macOS version")
endif()

option(XPT_BUILD_PLUGIN "Build the X-Plane plugin" ON)
option(XPT_BUILD_NETWORK "Build WebRTC transport and tester" ON)
option(XPT_BUILD_TESTS "Build simulator-independent tests" ON)
option(XPT_ENABLE_XPMP2 "Build remote-aircraft rendering support" ON)

if(MINGW)
  # Ship binaries without MinGW runtime DLLs. The compiler provides C++ threads.
  add_link_options(-static -static-libgcc -static-libstdc++)
  set(MINGW_STDTHREADS_GENERATE_STDHEADERS OFF CACHE BOOL "Use the compiler's thread headers")
  # XPMP2 bundles a helper with an older minimum CMake version.
  set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
endif()

add_library(xpt_core STATIC
  plugin/config/src/Settings.cpp
  plugin/core/src/Crc32.cpp
  plugin/protocol/src/Packet.cpp
  plugin/protocol/src/StateCodec.cpp
  plugin/protocol/src/CockpitWire.cpp
  plugin/protocol/src/B738AvionicsWire.cpp
  plugin/protocol/src/Sf50Wire.cpp
  plugin/protocol/src/CockpitPanelWire.cpp
  plugin/protocol/src/SessionWire.cpp
  plugin/protocol/src/EnvironmentWire.cpp
  plugin/protocol/src/NativeFlightPlanWire.cpp
  plugin/session/src/ControlOwnership.cpp
  plugin/session/src/CockpitLink.cpp
  plugin/session/src/FlightTransitionGeometry.cpp
  plugin/networking/src/ConnectionHealth.cpp
  plugin/session/src/B738LeverSync.cpp
  plugin/session/src/ModeTransition.cpp
  plugin/synchronization/src/Interpolator.cpp
  plugin/aircraft_profiles/src/AircraftProfile.cpp
)
target_include_directories(xpt_core PUBLIC plugin)
target_compile_features(xpt_core PUBLIC cxx_std_20)
set_target_properties(xpt_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_options(xpt_core PRIVATE /W4 /permissive- /EHsc)
else()
  target_compile_options(xpt_core PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

set(XPT_HAS_DATA_CHANNEL OFF)
if(XPT_BUILD_NETWORK)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/libdatachannel/CMakeLists.txt")
    set(OPENSSL_USE_STATIC_LIBS TRUE CACHE BOOL "Link OpenSSL statically for portable packages" FORCE)
    set(NO_MEDIA ON CACHE BOOL "" FORCE)
    set(NO_WEBSOCKET ON CACHE BOOL "" FORCE)
    set(NO_EXAMPLES ON CACHE BOOL "" FORCE)
    set(NO_TESTS ON CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
    add_subdirectory(dependencies/libdatachannel EXCLUDE_FROM_ALL)
    add_library(xpt_network STATIC
      plugin/networking/src/Base64.cpp
      plugin/networking/src/PeerTransport.cpp
      plugin/networking/src/SeparateSession.cpp
    )
    target_include_directories(xpt_network PUBLIC plugin)
    target_link_libraries(xpt_network PUBLIC xpt_core datachannel)
    target_compile_features(xpt_network PUBLIC cxx_std_20)
    set_target_properties(xpt_network PROPERTIES POSITION_INDEPENDENT_CODE ON)
    set(XPT_HAS_DATA_CHANNEL ON)

    add_executable(xpt_network_tester tools/network_tester/main.cpp tools/network_tester/CockpitFixture.cpp
      tools/network_tester/TransitionFixture.cpp)
    target_link_libraries(xpt_network_tester PRIVATE xpt_network)
    set_target_properties(xpt_network_tester PROPERTIES
      OUTPUT_NAME XPlaneTogether-NetworkTester
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<0:>"
    )
  else()
    message(WARNING "libdatachannel not found; network targets disabled")
  endif()
endif()

if(XPT_BUILD_PLUGIN)
  set(XPlaneSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/xpsdk" CACHE PATH "X-Plane SDK")
  if(NOT EXISTS "${XPlaneSDK_DIR}/CHeaders/XPLM/XPLMPlugin.h")
    message(FATAL_ERROR "X-Plane SDK 4.4 headers not found at ${XPlaneSDK_DIR}")
  endif()

  if(XPT_ENABLE_XPMP2 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/XPMP2/CMakeLists.txt")
    set(XPMP2_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(INCLUDE_FMOD_SOUND OFF CACHE BOOL "" FORCE)
    add_subdirectory(dependencies/XPMP2 EXCLUDE_FROM_ALL)
    if(MINGW)
      # XPMP2's log formatter uses C99 conversions such as %zu.
      target_compile_definitions(XPMP2 PRIVATE __USE_MINGW_ANSI_STDIO=1)
    endif()
  endif()

  add_library(XPlaneTogether MODULE
    plugin/xplane/XPlanePlugin.cpp
    plugin/xplane/LocalAircraft.cpp
    plugin/multiplayer/RemoteAircraft.cpp
    plugin/shared_cockpit/XPlaneDatarefs.cpp
    plugin/shared_cockpit/B738Cockpit.cpp
    plugin/shared_cockpit/B738Avionics.cpp
    plugin/shared_cockpit/Sf50Cockpit.cpp
    plugin/shared_cockpit/ExpandedPanel.cpp
    plugin/shared_cockpit/NavigationMirror.cpp
    plugin/shared_cockpit/SimulatorCockpit.cpp
    plugin/ui/NativeWindow.cpp
    plugin/ui/B738FmcWindow.cpp
    plugin/ui/CockpitRouteWindow.cpp
    plugin/ui/SettingsWindow.cpp
  )
  target_include_directories(XPlaneTogether PRIVATE
    plugin
    "${XPlaneSDK_DIR}/CHeaders/XPLM"
    "${XPlaneSDK_DIR}/CHeaders/Widgets"
  )
  target_compile_definitions(XPlaneTogether PRIVATE
    APL=$<BOOL:${APPLE}>
    IBM=$<BOOL:${WIN32}>
    LIN=$<AND:$<BOOL:${UNIX}>,$<NOT:$<BOOL:${APPLE}>>>
    XPLM200=1 XPLM210=1 XPLM300=1 XPLM301=1 XPLM303=1
    XPLM400=1 XPLM411=1 XPLM420=1 XPLM430=1 XPLM440=1
  )
  if(XPT_HAS_DATA_CHANNEL)
    target_sources(XPlaneTogether PRIVATE plugin/shared_cockpit/SharedFlight.cpp plugin/xplane/EnvironmentSync.cpp)
    target_link_libraries(XPlaneTogether PRIVATE xpt_network)
    target_compile_definitions(XPlaneTogether PRIVATE XPT_HAS_DATA_CHANNEL=1)
  else()
    target_link_libraries(XPlaneTogether PRIVATE xpt_core)
  endif()
  if(TARGET XPMP2)
    target_link_libraries(XPlaneTogether PRIVATE XPMP2)
    target_compile_definitions(XPlaneTogether PRIVATE XPT_HAS_XPMP2=1)
  endif()
  if(APPLE)
    enable_language(OBJCXX)
    set_target_properties(XPlaneTogether PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES)
    target_sources(XPlaneTogether PRIVATE plugin/ui/ClipboardMac.mm plugin/xplane/PrimaryMouseMac.mm)
    set_source_files_properties(plugin/ui/ClipboardMac.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    find_library(XPT_APPKIT AppKit REQUIRED)
    target_link_libraries(XPlaneTogether PRIVATE "${XPT_APPKIT}")
    target_link_options(XPlaneTogether PRIVATE "-undefined" "dynamic_lookup")
  elseif(WIN32)
    target_sources(XPlaneTogether PRIVATE plugin/ui/ClipboardWin.cpp plugin/xplane/PrimaryMouseWin.cpp)
    target_link_libraries(XPlaneTogether PRIVATE "${XPlaneSDK_DIR}/Libraries/Win/XPLM_64.lib" user32 ws2_32 iphlpapi)
  else()
    target_sources(XPlaneTogether PRIVATE plugin/ui/ClipboardStub.cpp)
  endif()
  if(WIN32)
    set(XPT_PLUGIN_PLATFORM win_x64)
  elseif(APPLE)
    set(XPT_PLUGIN_PLATFORM mac_x64)
  else()
    set(XPT_PLUGIN_PLATFORM lin_x64)
  endif()
  set(XPT_PLUGIN_FOLDER "${CMAKE_BINARY_DIR}/package/XPlaneTogether/${XPT_PLUGIN_PLATFORM}")
  set_target_properties(XPlaneTogether PROPERTIES
    PREFIX ""
    SUFFIX ".xpl"
    OUTPUT_NAME "XPlaneTogether"
    LIBRARY_OUTPUT_DIRECTORY "${XPT_PLUGIN_FOLDER}/$<0:>"
    RUNTIME_OUTPUT_DIRECTORY "${XPT_PLUGIN_FOLDER}/$<0:>"
  )
  add_custom_command(TARGET XPlaneTogether POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/package/XPlaneTogether/Resources"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/XPMP2/Resources"
      "${CMAKE_BINARY_DIR}/package/XPlaneTogether/Resources"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${CMAKE_CURRENT_SOURCE_DIR}/resources/aircraft_profiles"
      "${CMAKE_BINARY_DIR}/package/XPlaneTogether/Resources/aircraft_profiles"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${CMAKE_CURRENT_SOURCE_DIR}/resources/csl"
      "${CMAKE_BINARY_DIR}/package/XPlaneTogether/Resources/CSL"
    VERBATIM
  )
endif()

if(XPT_BUILD_TESTS)
  enable_testing()
  add_executable(xpt_tests
    tests/TestMain.cpp
    tests/ProtocolTests.cpp
    tests/CockpitTests.cpp
    tests/OwnershipTests.cpp
    tests/TransitionTests.cpp
    tests/InterpolationTests.cpp
    tests/QueueTests.cpp
    tests/ProfileTests.cpp
  )
  target_link_libraries(xpt_tests PRIVATE xpt_core)
  target_include_directories(xpt_tests PRIVATE tests plugin)
  add_test(NAME xpt_tests COMMAND xpt_tests)
endif()
