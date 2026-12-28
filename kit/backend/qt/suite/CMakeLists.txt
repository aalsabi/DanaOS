# Keep the media and terminal dependencies private to the application suite.
find_path(VLC_INC vlc/vlc.h REQUIRED)
find_library(VLC_LIB vlc REQUIRED)
find_path(QTERM_INC qtermwidget6/qtermwidget.h REQUIRED)
find_library(QTERM_LIB qtermwidget6 REQUIRED)
add_library(DanaSuiteBackend STATIC launch.cpp personal.cpp documents.cpp system.cpp media.cpp extra.cpp)
target_include_directories(DanaSuiteBackend PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} PRIVATE .. ${QTERM_INC} ${VLC_INC})
target_link_libraries(DanaSuiteBackend PRIVATE DanaKit Qt6::Widgets Qt6::DBus Qt6::Concurrent ${QTERM_LIB} ${VLC_LIB})
