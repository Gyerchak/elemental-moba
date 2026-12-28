**@BUILD@**

### What’s new

- **[Seasons and patches](@SOURCE@/docs/season-patches.md)** let you group builds by season and change just the settings that differ from a parent version. This works with the base game, OwnGames and creator sets.
- **[Match rules](@SOURCE@/docs/own-games.md#match-settings-and-combat-profiles)** can isolate the shop, stats and damage types, hide celestial effects, fix a champion’s Q, and let an attack finish when its target moves out of range. Empty abilities leave no blank buttons. Ranked passives accept skill points.
- **[Rune pages](@SOURCE@/docs/rune-pages.md)** support three selectable eras, with separate saved choices. See the guide for supported mechanics and remaining approximations.
- **[Custom skins](@SOURCE@/docs/skin-import.md)** can be supplied locally and cached for the main game or an OwnGame. The renderer supports a second texture for transformed characters.
- **Map tools** share objective positions with the simulation. They also support mirrored camps, terrain clearance, stationary encounters and timed pickups.

Update the server and every client together to **protocol 47**. Private OwnGames and local skins stay outside these installers.

### Downloads

All desktop downloads include the game, server and editors. Choose a package below or follow the [installation guide](@SOURCE@/docs/install.md).

| Platform | Download and install |
| --- | --- |
| Windows 10/11 x64 | Run the [Windows installer](@BASE@/elemental-moba-setup-@VERSION@.exe). |
| Apple silicon Mac | Open the [disk image](@BASE@/elemental-moba-@VERSION@-macos.dmg) and drag the app into Applications. The app is ad hoc signed. |
| Android ARM64 | Open the [APK](@BASE@/elemental-moba-@VERSION@-android.apk) on your device. Check the [mobile guide](@SOURCE@/docs/MOBILE.md) before upgrading. |
| iPhone / iPad, iOS 17+ | [Unsigned IPA](@BASE@/elemental-moba-@VERSION@-unsigned.ipa) · [Sign and install](@SOURCE@/docs/MOBILE.md#ios-ipa) |
| Arch and derivatives | [pacman package](@BASE@/elemental-moba-@VERSION@-1-x86_64.pkg.tar.zst) |
| Ubuntu 24.04+ and Debian 13+ | [DEB package](@BASE@/elemental-moba_@VERSION@-1_amd64.deb) |
| Fedora | [RPM package](@BASE@/elemental-moba-@VERSION@-1.x86_64.rpm) |
| Portable Linux | [AppImage](@BASE@/elemental-moba-@VERSION@-x86_64.AppImage) · [tar.gz with installer](@BASE@/elemental-moba-@VERSION@-linux-x86_64.tar.gz) |
| Linux containers | [Offline Docker/Podman image](@BASE@/elemental-moba-@VERSION@-container-linux-x86_64.tar.gz) · [Launcher](@BASE@/elemental-moba-container.sh) |

### Linux x86-64

Download the [helper](@BASE@/elemental-moba-linux.sh) once. Run it as your usual user. It checks the SHA-256 of each download before launching the package manager.

```bash
curl -fLO @BASE@/elemental-moba-linux.sh
```

| System | Install | Run in a container instead |
| --- | --- | --- |
| Arch | `bash elemental-moba-linux.sh arch` | `bash elemental-moba-linux.sh container` |
| Ubuntu | `bash elemental-moba-linux.sh ubuntu` | `bash elemental-moba-linux.sh container` |
| Fedora | `bash elemental-moba-linux.sh fedora` | `bash elemental-moba-linux.sh container` |
| Debian | `bash elemental-moba-linux.sh debian` | `bash elemental-moba-linux.sh container` |

Start a native install with `elemental-moba`. A graphical container needs Podman or Docker, a local Wayland/X11 session and a Mesa Vulkan driver. For a dedicated server, run `bash elemental-moba-linux.sh server` to publish UDP 7777. See [container setup](@SOURCE@/docs/install.md#linux-containers) for sound, voice and saved data.

[SHA256SUMS](@BASE@/SHA256SUMS) covers the binaries and both helpers.
