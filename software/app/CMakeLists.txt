cmake_minimum_required(VERSION 3.16)
project(atxovp_app VERSION 0.11.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets SerialPort Sql)
find_package(Qt6 COMPONENTS Pdf PdfWidgets)   # optional: built-in PDF viewer for the POST code library (R54)

add_subdirectory(../protocol protocol)

add_executable(atxovp WIN32
    src/main.cpp
    src/links.h src/links.cpp
    src/simulator.h src/simulator.cpp
    src/stripchart.h src/stripchart.cpp
    src/railbox.h src/railbox.cpp
    src/isasignals.h src/isasignals.cpp
    src/simbus.h src/simbus.cpp
    src/logicview.h src/logicview.cpp
    src/analyzer.h src/analyzer.cpp
    src/capture.h src/capture.cpp
    src/capturepanel.h src/capturepanel.cpp
    src/boardtest.h src/boardtest.cpp
    src/postlib.h src/postlib.cpp
    src/protdlg.h src/protdlg.cpp
    src/radiopanel.h src/radiopanel.cpp
    src/ripplepanel.h src/ripplepanel.cpp
    src/seqedit.h src/seqedit.cpp
    src/fwupdate.h src/fwupdate.cpp
    src/serialpanel.h src/serialpanel.cpp
    src/rommerge.h
    src/screenpanel.h src/screenpanel.cpp
    src/snooppanel.h src/snooppanel.cpp
    src/testloop.h src/testloop.cpp
    src/beeps.h src/beeps.cpp
    src/mainwindow.h src/mainwindow.cpp
    src/machinedb.h src/machinedb.cpp
    res/app.qrc
)
add_executable(test_rommerge tests/test_rommerge.cpp)   # run by CI before packaging
add_executable(test_capture tests/test_capture.cpp src/capture.cpp)
find_package(Threads REQUIRED)
target_link_libraries(test_capture PRIVATE Threads::Threads)
target_link_libraries(atxovp PRIVATE Threads::Threads)

if(WIN32)
    foreach(t atxovp test_capture)   # fast capture: sockets and the rev 15 card's second USB port
        target_link_libraries(${t} PRIVATE ws2_32 setupapi winusb)
    endforeach()
    target_sources(atxovp PRIVATE res/app.rc)   # exe icon (x86 chip, tools/make_app_icon.py)
endif()
target_link_libraries(atxovp PRIVATE Qt6::Widgets Qt6::SerialPort Qt6::Sql atxovp_proto)
target_compile_definitions(atxovp PRIVATE ATXOVP_APP_VERSION="${PROJECT_VERSION}")
if(Qt6PdfWidgets_FOUND)
    target_link_libraries(atxovp PRIVATE Qt6::Pdf Qt6::PdfWidgets)
    target_compile_definitions(atxovp PRIVATE ATXOVP_HAVE_QTPDF)
    message(STATUS "POST library: built-in PDF viewer ON")
else()
    message(STATUS "POST library: Qt PDF not found - PDFs open in the system viewer")
endif()
