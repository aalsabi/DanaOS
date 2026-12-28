add_executable(dana-login login/main.cpp)
target_include_directories(dana-login PRIVATE kit/backend/qt)
target_link_libraries(dana-login PRIVATE DanaKit Qt6::Widgets Qt6::DBus Qt6::Concurrent)
install(TARGETS dana-login RUNTIME DESTINATION bin COMPONENT login)
install(PROGRAMS login/greeter-session login/greeter-client DESTINATION lib/danaos COMPONENT login)
install(FILES login/greeter.ini login/greetd.toml DESTINATION share/danaos COMPONENT login)
install(PROGRAMS lock/dana-lock-monitor DESTINATION libexec/danaos COMPONENT lock)
install(FILES lock/dana-lock@.service DESTINATION lib/systemd/user COMPONENT lock)
install(PROGRAMS lock/dana-lock DESTINATION bin COMPONENT lock)
install(PROGRAMS session/dana-idle DESTINATION libexec/danaos COMPONENT session)
install(PROGRAMS session/dana-session session/dana-shell-supervisor session/dana-keymap DESTINATION bin COMPONENT session)
install(FILES session/dana.desktop DESTINATION share/wayland-sessions COMPONENT session)
install(FILES session/wayfire.ini DESTINATION share/danaos COMPONENT session)
install(FILES session/services/danaos-portals.conf DESTINATION share/xdg-desktop-portal COMPONENT session)
install(DIRECTORY packaging/icons/ DESTINATION share/icons/hicolor/128x128/apps COMPONENT apps)
install(DIRECTORY packaging/icons-hidpi/ DESTINATION share/icons/hicolor/512x512/apps COMPONENT apps)

# The recovered SDK has a different ABI from the reconstructed library.
# Give the launcher alone a private copy and keep its process separate.
find_package(PkgConfig REQUIRED)
pkg_check_modules(APP_GIO REQUIRED IMPORTED_TARGET gio-unix-2.0 wayland-client)
set(original "${CMAKE_SOURCE_DIR}/recovery/packages")
set(appkit "${original}/libdanakit1/usr/lib/x86_64-linux-gnu/libDanaKit.so.1.0.0")
add_executable(dana-apps apps/Apps/main.cpp kit/backend/qt/launcherart.cpp)
set_target_properties(dana-apps PROPERTIES AUTOMOC OFF
    BUILD_RPATH "${original}/libdanakit1/usr/lib/x86_64-linux-gnu"
    INSTALL_RPATH "$ORIGIN/../lib/dana-apps")
target_include_directories(dana-apps PRIVATE "${original}/libdanakit-dev/usr/include")
target_link_libraries(dana-apps PRIVATE "${appkit}" PkgConfig::APP_GIO Qt6::Gui)
install(TARGETS dana-apps RUNTIME DESTINATION bin COMPONENT apps)
install(FILES "${appkit}" DESTINATION lib/dana-apps RENAME libDanaKit.so.1 COMPONENT apps)
install(FILES "${original}/libdanakit1/usr/share/doc/libdanakit1/copyright"
    DESTINATION share/doc/dana-apps RENAME copyright.DanaKit COMPONENT apps)
install(FILES apps/Apps/org.danaos.Apps.desktop DESTINATION share/applications COMPONENT apps)
install(FILES apps/Apps/org.danaos.Apps.svg DESTINATION share/icons/hicolor/scalable/apps COMPONENT apps)

# Reuse the unmodified recovered helpers with their original, private ABI.
foreach(helper IN ITEMS dana-share dana-agent)
 install(PROGRAMS "${original}/dana-session/usr/libexec/danaos/${helper}"
         DESTINATION lib/dana-apps COMPONENT session)
 configure_file(session/helper.in "${CMAKE_CURRENT_BINARY_DIR}/${helper}" @ONLY)
 install(PROGRAMS "${CMAKE_CURRENT_BINARY_DIR}/${helper}" DESTINATION libexec/danaos COMPONENT session)
endforeach()
install(FILES "${original}/dana-session/usr/share/doc/dana-session/copyright"
        DESTINATION share/doc/dana-session RENAME copyright.helpers COMPONENT session)
install(FILES "${original}/dana-session/etc/xdg/xdg-desktop-portal-wlr/DanaOS"
        DESTINATION share/xdg-desktop-portal-wlr COMPONENT session)
install(DIRECTORY "${original}/libdanakit1/usr/share/danaos/i18n" DESTINATION share/danaos COMPONENT apps)
install(FILES "${original}/dana-login/usr/lib/tmpfiles.d/dana-login.conf" DESTINATION lib/tmpfiles.d COMPONENT login)
install(FILES session/dana-session.xml DESTINATION share/wayfire/metadata COMPONENT session)
install(FILES session/services/dana-agent.service session/services/dana-session.target
              session/services/dana-idle.service session/services/dana-reader.service DESTINATION lib/systemd/user COMPONENT session)

install(FILES session/display-env DESTINATION lib/danaos COMPONENT session)
install(PROGRAMS session/dana-chromium session/dana-cloud session/dana-display session/dana-flat-style DESTINATION libexec/danaos COMPONENT session)
install(FILES session/services/dana-cloud-session.service session/services/dana-cloud.timer
              session/services/dana-cloud.service session/services/dana-cloud-once.service
              DESTINATION lib/systemd/user COMPONENT session)

install(DIRECTORY session/gtk/DanaOS DESTINATION share/themes COMPONENT session)
install(DIRECTORY session/gtk/light session/gtk/dark DESTINATION share/danaos/gtk COMPONENT session)
install(FILES session/gtk/defaults DESTINATION share/danaos/gtk COMPONENT session)
install(PROGRAMS session/dana-admin session/dana-pair session/dana-translate session/dana-hidden-wifi DESTINATION libexec/danaos COMPONENT apps)
install(DIRECTORY session/boot-ar DESTINATION share/danaos COMPONENT apps)
install(FILES session/unlock-ar.png DESTINATION share/danaos COMPONENT apps)
install(FILES session/updates.sources DESTINATION share/danaos COMPONENT apps)
install(FILES session/services/dana-recover.service session/services/dana-update.service session/services/dana-update.timer DESTINATION lib/systemd/system COMPONENT apps)
install(FILES session/org.danaos.maintenance.policy DESTINATION share/polkit-1/actions COMPONENT apps)
