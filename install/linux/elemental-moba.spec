%global debug_package %{nil}
%global __os_install_post %{nil}
%global _build_id_links none
%global _binary_payload w3.zstdio

Name: elemental-moba
Version: %{game_version}
Release: 1
Summary: Elemental MOBA game, server and editors
License: PolyForm-Noncommercial-1.0.0 AND CC-BY-NC-SA-4.0
URL: https://github.com/Gyerchak/elemental-moba
ExclusiveArch: x86_64
AutoReqProv: no
Requires: glibc >= 2.39
Requires: libstdc++, libgcc, coreutils, diffutils, /bin/sh
Requires: vulkan-loader, libX11, libxkbcommon, libwayland-client, liburing

%description
Includes the desktop client, dedicated server and content creation tools.

%install
mkdir -p "%{buildroot}"
cp -al "%{_topdir}/payload/usr" "%{buildroot}/"

%files
%defattr(-,root,root,-)
/usr/bin/elemental-moba
/usr/lib/elemental-moba
/usr/share/applications/elemental-moba.desktop
/usr/share/icons/hicolor/*/apps/elemental-moba.png
