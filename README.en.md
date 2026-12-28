<div align="center">

# DanaOS · دانة

**An Arabic and English desktop built on Debian 13**

[Website](https://aalsabi.github.io/DanaOS/?lang=en) · [العربية](README.md) · [Build guide](docs/BUILD.md#en) · [Project status](STATUS.md#en) · [Update packages](https://github.com/aalsabi/DanaOS/tree/dana-updates) · [App choices in Arabic](docs/applications.md)

<a href="https://aalsabi.github.io/DanaOS/?lang=en"><img src="website/img/files-en.png" width="800" alt="The DanaOS file manager in English"></a>

<img width="54" src="website/img/Apps.png" alt="Applications"> <img width="54" src="website/img/Delver.png" alt="Files"> <img width="54" src="website/img/Software.png" alt="Store"> <img width="54" src="website/img/Settings.png" alt="Settings"> <img width="54" src="website/img/Disks.png" alt="Disks"> <img width="54" src="website/img/Capture.png" alt="Capture"> <img width="54" src="website/img/Notes.png" alt="Notes"> <img width="54" src="website/img/Preview.png" alt="Preview">

</div>

DanaOS brings the launcher, file manager, system settings, menu bar and dock together in a Wayland session. Choose an interface language, adjust local date and number formats, capture a screen, or recognize and translate text with local language data.

**Development build for amd64.** [Download the source ZIP](https://github.com/aalsabi/DanaOS/archive/refs/heads/main.zip) or clone this project to build it in a virtual machine. The installation ISO is unpublished.

```sh
git clone https://github.com/aalsabi/DanaOS.git
cd DanaOS
```

## Find your way around

| Component | Files |
| --- | --- |
| Applications | [Launcher](apps/Apps/), [entry points](apps/main.cpp) and [app and settings views](kit/backend/qt/) |
| DanaKit | [Library](kit/), [developer guide](docs/danakit.md) and [examples](examples/) |
| Desktop | [Menu bar and dock](shell/), [window integration](compat/) and [Wayfire plugins](session/wayfire/) |
| Sign-in and session | [Greeter](login/), [lock screen](lock/) and [session services](session/) |
| Installation and updates | [System administration](session/dana-admin), [boot media configuration](image/) and [packaging](packaging/) |
| Build and test | [Tools](tools/), [test suite](tests/) and [architecture](docs/architecture.md) |
| Website | [Bilingual site source](website/) and [visual tour](https://aalsabi.github.io/DanaOS/?lang=en) |

## Trying the updates

The [dana-updates branch](https://github.com/aalsabi/DanaOS/tree/dana-updates) contains nine packages and APT metadata signed with the development key. Review the [fingerprint](FINGERPRINT) and [checksums](https://github.com/aalsabi/DanaOS/blob/dana-updates/SHA256SUMS). Use a disposable DanaOS environment for package testing.

DanaKit builds from source. The application launcher also depends on three runtime files from earlier packages. The [build helper](tools/prepare-sdk) retrieves and verifies them in the project directory.

[Test results and limitations](STATUS.md#en) · [Credits and rights](docs/credits.md) · [Report an issue](https://github.com/aalsabi/DanaOS/issues)

Original DanaOS code uses [GPLv3](LICENSE). See [third-party notices](docs/credits.md).
