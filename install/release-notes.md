**@BUILD@**

### What’s new

- **[Five optional GPU starter voices](@SOURCE@/docs/live-voice.md#optional-gpu-setup)** are available from the main menu under Options → Voice → RVC model. Choose Install GPU support, then Get five starter voices. The 275 MB voice set downloads directly from the upstream sample library with your confirmation. Each file is verified before use. [Credits and license](@SOURCE@/tools/voice/AISO-LICENSE.md).

- **[Voice chat effects](@SOURCE@/docs/live-voice.md)** are ready in Options → Voice on desktop. Try Stone, Ember, Gale or Tide, or choose By champion. The effects run locally on the speaking computer.
- **[Optional GPU conversion](@SOURCE@/tools/voice/SETUP.md)** supports compatible local RVC v2 models on NVIDIA desktops. The main menu offers a separate installer and model importer for Windows and Linux. It asks before downloading the runtime. No voice model, Python or GPU is required by listeners. A missing or failed assigned model mutes outgoing speech.

- **[Skill sounds](@SOURCE@/docs/champion-audio.md)** now follow the stage of timed recasts and manual projectile splits. Passive triggers and secondary shields, blinks, transformations and terrain-only rings can signal audio without a projectile. Update the server and client together to receive the new cues.

- **[Choose an edition](@SOURCE@/docs/own-games.md#champion-editions)** in a local game. The draft panel groups related kits and labels an earlier, shared, missing or unconfirmed model. If the first champion is unavailable, starting an unfilled draft respects the active roster.
- **[Model-only skins](@SOURCE@/docs/skin-transport.md)** can travel by kit and skin ID without a portrait. Remote players and replay viewers with the matching files can see the selected look. Changing kits clears the previous appearance.
- **[Champion media](@SOURCE@/docs/champion-media/README.md)** includes the voice and skill effects from 0.47.1399. Open `ChampionMedia.html` in the desktop game folder.

The network version remains **protocol 47**. Update clients and servers together to use appearance keys. Earlier clients can still show the base model. Private games and player skins stay outside the installers.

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
