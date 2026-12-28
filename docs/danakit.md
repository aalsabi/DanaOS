# DanaKit SDK 1

The rebuilt shared library has SONAME libDanaKitDesktop.so.1. Rebuild earlier SDK clients. Apps, dana-agent and dana-share use the private original libDanaKit.so.1 under /usr/lib/dana-apps. The installed CMake target is DanaKit::DanaKit. The API uses UTF-8 std::string, callbacks and opaque application and window implementations. Build consumers with a compatible C++20 compiler, standard library and ABI. The SDK avoids embedding Qt headers in clients.

The [independent editor](../examples/Editor) constructs the Application before the Window and keeps both alive until the event loop ends. After installing the runtime and development DEBs, try

```sh
cmake -S examples/Editor -B build/editor -G Ninja
cmake --build build/editor
build/editor/example-editor
```

Window::action takes a stable identifier, menu group, title, shortcut and callback. Window::enable changes the underlying action. Actions are owned by the window. Capture objects whose lifetimes cover the callback. Window::addEditor supports text, selection, UTF-8 loading and atomic save. The default close guard asks about unsaved changes. A custom confirmClose callback replaces that guard. The message method presents a modal informational dialog.

Window also supports buttons, text and password fields, switches and sliders. Some controls such as the splitter and file list are internal widgets. The larger standalone control library and ABI compatibility matrix in the specification are pending. The scripts package libdanakit1 and libdanakit-dev separately. Third-party app packages should depend on the corresponding runtime version.
