# Install Elemental MOBA

Open [GitHub Releases](https://github.com/Gyerchak/elemental-moba/releases/latest) and download an asset for your system. The source archives contain the project files. Each release includes a client and server protocol number. Players and the server need matching protocols.

## Desktop and phone packages

| System | Installation |
| --- | --- |
| Windows 10/11, x64 | Run the setup EXE. Choose a destination and optional shortcut, then launch **Elemental MOBA** from Start. |
| macOS, Apple silicon | Open the DMG and drag the app into **Applications**. Read the included first-run instructions. The app is ad hoc signed. Check the minimum macOS version in the image. |
| Android, ARM64 | Open the APK on the device. Android asks for permission to install from the app that opened the file. An update needs the same signing key. If the build uses a different key, back up your data before replacing the previous app. |
| iOS / iPadOS 17+, ARM64 | The IPA is compiled and unsigned. [Sign it for your device](MOBILE.md#ios-ipa) before installation. |

The desktop packages include the dedicated server and creator programs. Phones run the client. A 64-bit Linux PC or handheld needs Vulkan for the game. A dedicated server needs no display.

## Native Linux packages

The Linux builds target x86-64 and glibc 2.39 or newer. Use the container option on older bases. The release workflow checks Arch, Ubuntu 24.04, Fedora 43 and Debian 13. Choose the parent distribution for a derivative.

### Quick install

Download this script again to pick up a newer release. Each copy pins its own version and verifies the SHA-256 hashes of the files it downloads. Review the script before running it. Run the script as your usual user. It asks for administrator rights through the package manager only for native installs.

```bash
curl -fLO https://github.com/Gyerchak/elemental-moba/releases/latest/download/elemental-moba-linux.sh
```

| System | Install | Uninstall |
| --- | --- | --- |
| Arch or Arch-based | `bash elemental-moba-linux.sh arch` | `sudo pacman -R elemental-moba` |
| Ubuntu 24.04+ or Ubuntu-based | `bash elemental-moba-linux.sh ubuntu` | `sudo apt remove elemental-moba` |
| Fedora or Fedora-based | `bash elemental-moba-linux.sh fedora` | `sudo dnf remove elemental-moba` |
| Debian 13+ or Debian-based | `bash elemental-moba-linux.sh debian` | `sudo apt remove elemental-moba` |

Start from the applications menu or run `elemental-moba`. For the server, run `elemental-moba --app=em_server --nogui --unranked`. For a desktop editor, try `elemental-moba --app=em_champion_maker`.

### Install a downloaded file directly

Use an empty download folder. Save the matching package and `SHA256SUMS` from the same release there, then check the downloaded files.

```bash
sha256sum --check --ignore-missing SHA256SUMS
```

Check that your filename is printed with **OK**. Choose the command for your package.

```bash
# Arch
sudo pacman -U ./elemental-moba-*-x86_64.pkg.tar.zst

# Ubuntu or Debian
sudo apt install ./elemental-moba_*_amd64.deb

# Fedora
sudo dnf install ./elemental-moba-*.x86_64.rpm
```

### Portable alternatives

- **AppImage** · Run `bash elemental-moba-linux.sh appimage` or make the downloaded file executable with `chmod +x ./*.AppImage` and launch it. If FUSE is unavailable, try `APPIMAGE_EXTRACT_AND_RUN=1 ./*.AppImage`.
- **Archive** · Run `bash elemental-moba-linux.sh portable` or extract the file ending in `-linux-x86_64.tar.gz` and run `bash install.sh` inside the extracted folder. The user install defaults to `~/.local/share/elemental-moba`.

The native packages and AppImage copy writable data to `${XDG_DATA_HOME:-$HOME/.local/share}/elemental-moba-data` on first launch. Put personal files in `custom_champions/` or `custom_makers/champions/` there. Back up your settings, replays and custom content before changing installation methods. The download helper caches release files under `${XDG_CACHE_HOME:-$HOME/.cache}/elemental-moba/`.

## Linux containers

Use the ready Linux x86-64 image on any of the four families. There is no source build or registry login. For the graphical client, use a local Wayland or X11 desktop with Mesa Vulkan graphics and access to a render node in `/dev/dri`. For proprietary NVIDIA graphics, prefer a native package. The headless server works without GPU access.

If needed, install Podman and crun with the command for your distribution. An existing regular local Docker Engine also works. Set `ENGINE=docker` before the command to select it explicitly. Use rootless Podman with a configured subordinate UID/GID range or Docker without user namespace remapping.

| System | Set up Podman once | Play | Host |
| --- | --- | --- | --- |
| Arch | `sudo pacman -S --needed podman crun` | `bash elemental-moba-linux.sh container` | `bash elemental-moba-linux.sh server` |
| Ubuntu | `sudo apt install podman crun` | `bash elemental-moba-linux.sh container` | `bash elemental-moba-linux.sh server` |
| Fedora | `sudo dnf install podman crun` | `bash elemental-moba-linux.sh container` | `bash elemental-moba-linux.sh server` |
| Debian | `sudo apt install podman crun` | `bash elemental-moba-linux.sh container` | `bash elemental-moba-linux.sh server` |

Use the same helper from [Quick install](#quick-install). The first run downloads the image and launcher. For a machine without internet, transfer the container archive ending in `-container-linux-x86_64.tar.gz`, the `elemental-moba-container.sh` launcher and `SHA256SUMS`. Verify them as above. Keep the original archive name and run one of these commands from that folder.

```bash
# Desktop client
bash elemental-moba-container.sh ./elemental-moba-*-container-linux-x86_64.tar.gz client

# Headless server
bash elemental-moba-container.sh ./elemental-moba-*-container-linux-x86_64.tar.gz server
```

For later launches, use the numeric version in place of the archive to reuse the loaded image. Run `bash elemental-moba-container.sh --help` for more options.

- The client shares a display socket and accessible render devices. X11 also requires the local Xauthority file. On SELinux systems the graphical launcher disables container label isolation for this invocation so it can access the desktop sockets. Use only a trusted image.
- Add `--audio` after `container` or `client` to share a PulseAudio or PipeWire Pulse socket. This also permits access to microphone input. Add `-- --windowed` to pass a game option.
- The server runs in the foreground and publishes **UDP 7777** on the host's network interfaces. Add `--voice` after `server` to publish **UDP 7778**. Stop it with Ctrl+C. The launcher uses separate persistent `client` and `server` folders under `${XDG_DATA_HOME:-$HOME/.local/share}/elemental-moba-container/`. The server reads `server/elemental-moba-data/server.cfg` there.

## Publishing a build

Maintainers push a numeric tag like `v0.44.1355` on the intended commit. The [build workflow](../.github/workflows/build.yml) uses the same revision for every platform. It checks the native package installations and container startup, verifies the expected asset list, and uploads a draft. The release becomes public only after the uploaded names and sizes match. If an upload fails, rerun the failed job for that tag to resume the draft.
