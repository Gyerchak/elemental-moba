**@BUILD@**

### What’s new

- **[Collection → OwnGames](@SOURCE@/docs/own-games.md)** lets you create games with separate maps, rules, packs and versions. Pick a default or choose a version for practice, hosting or a dedicated server. Your private games stay on your machine.
- **[Options → Controls](@SOURCE@/docs/playing.md#desktop-controls)** adds a WASD layout alongside click-to-move. You can tune joystick dead zones, targeting and aim sensitivity.
- **Shop** adds a pinnable quick-buy shelf, recommendation cards, multiword search and a queue that shows the gold you still need.
- **Battlefield** improves ground contrast, character shading and projectile trails. Four team combinations now use the available Air Blade skill.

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
