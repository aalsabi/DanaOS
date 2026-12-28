# Sources and distribution

The DanaOS implementation, QPainter landscape and application glyphs in this tree were written for this reconstruction. The visual reference is the project owner's earlier DanaOS test imagery. The website uses DanaOS test screenshots, app icons and wallpapers from the project. The original chat attachments, reference screenshots, personal data, credentials and previous codebases are excluded.

The owner has not selected a source license for this reconstruction. The public source includes no blanket grant of redistribution rights. Third-party components retain their own terms. See the notices in recovery/packages and session/wayfire.

Builds dynamically use Qt 6 (Qt Project and contributors, LGPL-3.0 option for these modules), LayerShellQt (KDE contributors, LGPL options), Wayfire and wlroots (MIT), JsonCpp (MIT). The build uses Debian-provided tools. Session services include greetd, swaylock and optionally Flatpak. Package copyright files and complete terms are distributed by Debian under /usr/share/doc/<package>/copyright. Inter and Noto fonts are loaded at runtime from the system. No Apple binaries, fonts or wallpaper files are included.

The optional cloud build uses the [upstream rclone 1.76.1 amd64 Debian package](https://downloads.rclone.org/v1.76.1/). Its README under /usr/share/doc/rclone includes the MIT license and credits. Check upstream updates separately. The package version and verified release checksum are pinned in tools/cloud-package.

DanaOS Frames uses the scene and transaction lifecycle adapted from [Wayfire 0.9.0](https://github.com/WayfireWM/wayfire/tree/v0.9.0/plugins/decor) by Iliya Bozhinov. The new module is built separately as libdana-frame.so. Its [MIT notice](../session/wayfire/LICENSE.wayfire) is installed in the dana-session documentation directory. Cairo and Pango handle the artwork and text. The image includes the Debian libdbusmenu-glib4 package for clients which load the exporter at runtime.

On-device translation uses the [Argos Translate models](https://github.com/argosopentech/argos-translate) for Arabic and English and [CTranslate2](https://github.com/OpenNMT/CTranslate2) 4.9.5. The dana-text-data package includes the sources and notices under /usr/share/doc/dana-text-data and each model’s README. The image uses Debian's SentencePiece and [Tesseract](https://github.com/tesseract-ocr/tesseract) packages and Arabic and English recognition data. The language data is separate from the DanaKit binaries.
