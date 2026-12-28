# Build environment

Debian 13 amd64 workspace. Packages for the isolated toolchain were extracted under a private prefix from the Debian trixie main archive, after verification against the signed package index. CMake and pkg-config were pointed to this prefix. The live-build helper's VERSION path was adjusted within the private prefix. No host display manager was changed.

| Component | Tested version |
|---|---|
| g++ | 14.2.0 |
| CMake | 3.31.6 |
| Qt Core, Gui, Widgets, DBus, Test | 6.8.2 |
| Qt Wayland | 6.8.2-4 |
| LayerShellQt | 6.3.4-1 |
| Wayfire and development headers | 0.9.0-5 |
| wlroots | 0.18.2-3 |
| JsonCpp | 1.9.6-3 |
| live-build | 20250505+deb13u1 |

The plugin is constrained to Wayfire 0.9 and must be rebuilt for ABI changes. See tools/package for package relationships. Debian Qt Wayland also depends on compositor packages and the LayerShellQt development package refers to a QML module. The source and dynamic library audit is distinct from certification of an installed OS. Re-run tools/audit-deps --image against an unpacked system and inspect runtime module maps before release.
