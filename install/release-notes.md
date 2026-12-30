**@BUILD@**

### What’s new

- **[Kiting and controls](@SOURCE@/docs/match-controls.md#kiting-and-attack-move)**. Turn on the optional Tab shortcut to attack the closest enemy already in reach and hold Caps Lock for scores. Choose which enemy attack-move prefers, or hide its cursor prompt separately.
- **[Camera and movement](@SOURCE@/docs/RENDER3D.md)**. Fine-tune classic camera tilt in tenths of a degree. Selection follows the visible body across detail changes. Ground picking follows the rendered terrain triangles.
- **Shop and runes**. Buying recipe components now uses the same price and available rune credit as buying directly. Optional match mechanics stay with the selected combat profile and preset.
- **[Local games](@SOURCE@/docs/own-games.md)**. Games can share a roster by explicit opt-in. Maps can position each side’s defenses independently. Fixed queues retain their map and assigned teams.
- **Lane behavior**. Minions keep their route while engaging the same target, advance from the final waypoint and check reach at structure edges. A first wave created before a player joins now uses the selected hitbox system.

The network version remains **protocol 47**. Update clients and servers together. This public download includes the shared engine and public content. Private game data and player settings stay separate.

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
