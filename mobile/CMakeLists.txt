cmake_minimum_required(VERSION 3.21)
project(HarborMobile LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Network Test Quick QuickControls2)
enable_testing()
add_library(harbor_protocol protocol.cpp)
target_link_libraries(harbor_protocol PUBLIC Qt6::Core)
target_include_directories(harbor_protocol PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
add_executable(protocol_test tests/protocol_test.cpp)
target_link_libraries(protocol_test PRIVATE harbor_protocol Qt6::Test)
add_test(NAME protocol_test COMMAND protocol_test)

add_library(harbor_client harborclient.cpp helpermanager.cpp contactmodel.cpp conversation.cpp invitations.cpp)
target_link_libraries(harbor_client PUBLIC Qt6::Gui)
target_link_libraries(harbor_client PUBLIC harbor_protocol Qt6::Network)

add_executable(client_test tests/client_test.cpp appcontroller.cpp)
target_compile_definitions(client_test PRIVATE HARBOR_SOURCE_REVISION="fixture")
target_link_libraries(client_test PRIVATE harbor_client Qt6::Test Qt6::Qml)
add_test(NAME client_test COMMAND client_test)

set(HARBOR_TEST_HELPER "" CACHE FILEPATH "Built Harbor helper for disposable integration tests")
if(HARBOR_TEST_HELPER)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_executable(identity_test tests/identity_test.cpp appcontroller.cpp)
    target_compile_definitions(identity_test PRIVATE HARBOR_SOURCE_REVISION="fixture")
    target_link_libraries(identity_test PRIVATE harbor_client Qt6::Test Qt6::Qml)
    add_test(NAME identity_test COMMAND identity_test)
    set_tests_properties(identity_test PROPERTIES
        ENVIRONMENT "HARBOR_MOBILE_TEST_HELPER=${HARBOR_TEST_HELPER}" TIMEOUT 100)
    add_executable(helper_test tests/helper_test.cpp)
    target_link_libraries(helper_test PRIVATE harbor_client Qt6::Test)
    target_compile_definitions(helper_test PRIVATE
        HARBOR_TEST_PYTHON="${Python3_EXECUTABLE}"
        HARBOR_TEST_CLI_PEER="${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_peer.py")
    add_test(NAME helper_test COMMAND helper_test)
    set_tests_properties(helper_test PROPERTIES
        ENVIRONMENT "HARBOR_MOBILE_TEST_HELPER=${HARBOR_TEST_HELPER}" TIMEOUT 65)
endif()

add_executable(contact_test tests/contact_test.cpp)
target_link_libraries(contact_test PRIVATE harbor_client Qt6::Test)
add_test(NAME contact_test COMMAND contact_test)

find_package(Git QUIET)
if(Git_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=12 HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE harbor_revision OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
endif()
if(NOT harbor_revision)
    set(harbor_revision "unknown")
endif()

qt_standard_project_setup(REQUIRES 6.5)
qt_add_executable(harbor-mobile main.cpp)
qt_add_qml_module(harbor-mobile URI Harbor.Mobile
    SOURCES appcontroller.cpp appcontroller.h
    QML_FILES Main.qml)
target_compile_definitions(harbor-mobile PRIVATE HARBOR_SOURCE_REVISION="${harbor_revision}")
target_link_libraries(harbor-mobile PRIVATE harbor_client Qt6::Quick Qt6::QuickControls2)

add_executable(conversation_test tests/conversation_test.cpp
    ../helper/message.c ../helper/store.c ../helper/text.c ../helper/json_io.c ../helper/conversation.c)
target_link_libraries(conversation_test PRIVATE harbor_client Qt6::Test)
add_test(NAME conversation_test COMMAND conversation_test)

add_executable(render_test tests/render_test.cpp appcontroller.cpp)
target_compile_definitions(render_test PRIVATE HARBOR_SOURCE_REVISION="fixture"
    HARBOR_MAIN_QML="${CMAKE_CURRENT_SOURCE_DIR}/Main.qml")
target_link_libraries(render_test PRIVATE harbor_client Qt6::Test Qt6::Quick Qt6::QuickControls2)
add_test(NAME render_test COMMAND render_test)
set_tests_properties(render_test PROPERTIES ENVIRONMENT
    "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic")
