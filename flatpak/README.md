# XTPlayer Flatpak

Flatpak packaging for XTPlayer on top of the standard
**org.freedesktop.Platform 26.08** base (from Flathub). Qt6 is built INTO
the app (only the modules the app uses — it is a pure QtWidgets app), so the
deliverable is a small ~60-120MB `.flatpak` bundle per arch, NOT a combined
runtime repo. The base is pulled from Flathub on first install.

## What's in the app

- **XTPlayer + XTEngine** — built from source (qmake), sibling layout
- **Qt6** — built by the manifest and trimmed to the modules the app uses
  (`sql` + `printsupport` disabled); static libs, headers, mkspecs, cmake,
  pkgconfig, man and docs are stripped from the bundle
- **Custom FFmpeg n9.0.1** — dav1d + aom (AV1); `--enable-v4l2-m2m` on
  aarch64 (RK3588 hw decode path, needs the rkmpp libv4l plugin at runtime
  to actually offload — without it, dav1d software decode),
  `--enable-vaapi --enable-vdpau --enable-vulkan` on x86_64. Installed to
  `/app/lib`, which shadows the base for the Qt FFmpeg plugin's
  `libavcodec.so.63` dependency
- **qtgamepadlegacy** — evdev gamepad support (LGPLv3/GPL); needs
  `--device=all` + `--filesystem=/run/udev:ro` (RetroArch's pattern)
- **Angular web bundle** — CI-built, injected at `XTEngine/src/www`
- **Media backend** — FFmpeg (GStreamer is not included in the flatpak build)

## Building locally

```bash
# 1. Install the base + SDK from Flathub (once per arch)
flatpak --user remote-add --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
flatpak --user install flathub org.freedesktop.Platform/x86_64/26.08 org.freedesktop.Sdk/x86_64/26.08

# 2. Build the app (uses the git sources in the manifest; for a dev build
#    against local checkouts, patch the manifest first):
bash flatpak/patch-manifest.sh flatpak/manifest.json xtp-web.tar.xz manifest-patched.json x86_64
flatpak-builder --user --ccache --repo=repo build manifest-patched.json

# 3. Package + install
flatpak build-update-repo repo
flatpak build-bundle repo XTPlayer-<version>-Linux-x86_64.flatpak io.github.jcfain.XTPlayer
flatpak install XTPlayer-<version>-Linux-x86_64.flatpak
```

`xtp-web.tar.xz` is the Angular bundle (`src/wwwsrc/dist/xtp-web/browser`
tarred) — CI builds it in the `web` job.

## Installing (from a release asset)

CI publishes one self-contained bundle per arch:

```bash
flatpak install XTPlayer-<version>-Linux-<arch>.flatpak
```

(most desktop file managers will also let you double-click the `.flatpak`
file). The `org.freedesktop.Platform` base is pulled from Flathub on first
install.

## Headless service (SteamOS / any systemd host)

```bash
mkdir -p ~/.config/systemd/user
cp flatpak/xtplayer.service ~/.config/systemd/user/
systemctl --user daemon-reload
systemctl --user enable --now xtplayer
```

Runs `flatpak run io.github.jcfain.XTPlayer -s` (QCoreApplication, no
display needed). The `XTP_SYSTEMD=1` env var makes the app's in-app
"restart" exit and let `Restart=always` respawn it, keeping systemd's
process tracking consistent.

## CI (`.github/workflows/flatpak.yml`)

Reusable workflow — called by `nightly.yml` (Development, `version: nightly`)
and `release.yml` (main, `version: <tag>`), the same pattern as `build.yml`.
Also runnable standalone via "Run workflow".

- `web` — Angular bundle (artifact `xtp-web`). When called by the
  orchestrator it reuses the shared `xtp-web` artifact built once by
  nightly/release; standalone runs build locally.
- `version-check` — the `version` input (the git tag for releases) must
  match `XTEngine_global.h`, and `flatpak/XTPlayer.desktop`'s `Version=` must
  match the header too (that's what Flatpak/Flathub uses for the app version
  and upgrade ordering).
- `flatpak-{x86_64,aarch64}` — x86_64 on `ubuntu-24.04`, **aarch64 native
  on `ubuntu-24.04-arm`** (no qemu/binfmt); builds the app on the freedesktop
  base and packages `XTPlayer-<version>-Linux-<arch>.flatpak`

Both `.flatpak-builder/cache` (ostree downloads) and
`.flatpak-builder/ccache` (the ~1.2G Qt6/FFmpeg compile cache) are persisted
via `actions/cache`, keyed per-arch — the ccache is what keeps the warm
Qt6/FFmpeg recompile fast.

The nightly/release publish jobs flatten all artifacts into the release, so
the bundles are published alongside the AppImages/zips/DMGs (the internal
`xtp-web` bundle is excluded). A flatpak failure blocks the release —
publish requires both the `build` and `flatpak` jobs to succeed.

## Release flow

The committed `xtp-web` source points at the release asset
`xtp-web-<tag>.tar.xz`. CI publishes it automatically: the publish job
renames the shared web-bundle artifact to `xtp-web-<tag>.tar.xz` and
includes it in the release assets, so the Flathub build can fetch it
without a manual upload. To release:

1. `bash flatpak/bump-version.sh --commit` — syncs the `.desktop` Version,
   the manifest's git tags and the web-bundle URL to `XTEngine_global.h`
2. Tag — CI builds from the committed manifest (no patching) and publishes
   `xtp-web-<tag>.tar.xz` alongside the other assets

## Settings / data location

Per-user data lives in `~/.var/app/io.github.jcfain.XTPlayer/` (standard
flatpak redirect of the XDG paths the app already uses via
`QStandardPaths`). The portable `settings.json` next to the executable is
an AppImage/exe feature — `/app/bin` is read-only in the sandbox, so the
native QSettings location is used inside the Flatpak.
