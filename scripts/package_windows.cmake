cmake_minimum_required(VERSION 3.24)

foreach(required BUILD_DIR OUTPUT_DIR OPENSSL_LICENSE)
  if(NOT DEFINED ${required})
    message(FATAL_ERROR "Pass -D${required}=<absolute path>")
  endif()
endforeach()

set(root "${CMAKE_CURRENT_LIST_DIR}/..")
set(plugin "${BUILD_DIR}/package/XPlaneTogether")
set(stage "${BUILD_DIR}/windows-dist")
set(tester "${stage}/XPlaneTogether-NetworkTester")
set(plugin_name XPlaneTogether-Windows.zip)
set(tester_name XPlaneTogether-NetworkTester-Windows.zip)
if(NOT EXISTS "${plugin}/win_x64/XPlaneTogether.xpl" OR
   NOT EXISTS "${BUILD_DIR}/XPlaneTogether-NetworkTester.exe" OR
   NOT EXISTS "${plugin}/Resources/CSL/XPT_Generic/Generic.obj")
  message(FATAL_ERROR "Build the Windows x64 plugin, resources and tester before packaging")
endif()

file(REMOVE_RECURSE "${stage}")
file(MAKE_DIRECTORY "${OUTPUT_DIR}" "${tester}/Licenses" "${stage}/XPlaneTogether/Licenses")
file(COPY "${plugin}/win_x64" "${plugin}/Resources" DESTINATION "${stage}/XPlaneTogether")
file(COPY "${root}/resources/csl/" DESTINATION "${stage}/XPlaneTogether/Resources/CSL")
file(COPY "${BUILD_DIR}/XPlaneTogether-NetworkTester.exe" DESTINATION "${tester}")
foreach(bundle IN ITEMS "${stage}/XPlaneTogether" "${tester}")
  file(COPY "${root}/THIRD_PARTY_NOTICES.md" "${root}/NETWORK_TROUBLESHOOTING.md" "${root}/TEST_RESULTS.md"
       DESTINATION "${bundle}")
  file(COPY_FILE "${OPENSSL_LICENSE}" "${bundle}/Licenses/OpenSSL-LICENSE.txt")
  file(COPY_FILE "${root}/dependencies/libdatachannel/LICENSE" "${bundle}/Licenses/libdatachannel-LICENSE")
  file(COPY_FILE "${root}/dependencies/libdatachannel/deps/libjuice/LICENSE" "${bundle}/Licenses/libjuice-LICENSE")
  file(COPY_FILE "${root}/dependencies/libdatachannel/deps/usrsctp/LICENSE.md" "${bundle}/Licenses/usrsctp-LICENSE.md")
  file(COPY_FILE "${root}/dependencies/libdatachannel/deps/plog/LICENSE" "${bundle}/Licenses/plog-LICENSE")
endforeach()
file(COPY "${root}/INSTALLATION.md" "${root}/README.md" "${root}/AIRCRAFT_COMPATIBILITY.md" "${root}/KNOWN_ISSUES.md"
     DESTINATION "${stage}/XPlaneTogether")
file(COPY_FILE "${root}/dependencies/XPMP2/LICENSE" "${stage}/XPlaneTogether/Licenses/XPMP2-LICENSE")
file(COPY_FILE "${root}/dependencies/xpsdk/license.txt" "${stage}/XPlaneTogether/Licenses/XPlaneSDK-license.txt")

execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${OUTPUT_DIR}/${plugin_name}" --format=zip XPlaneTogether
                WORKING_DIRECTORY "${stage}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${OUTPUT_DIR}/${tester_name}" --format=zip XPlaneTogether-NetworkTester
                WORKING_DIRECTORY "${stage}" COMMAND_ERROR_IS_FATAL ANY)
