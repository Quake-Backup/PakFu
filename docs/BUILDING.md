# Building PakFu

This document keeps source-build instructions separate from the end-user README.
PakFu is a C++20, Qt6 Widgets application built with Meson and Ninja.

## Quick Build

```sh
meson setup builddir --backend ninja
meson compile -C builddir
```

Run the app:

```sh
./builddir/src/pakfu
./builddir/src/pakfu --cli --help
```

Windows:

```powershell
.\builddir\src\pakfu.exe
.\builddir\src\pakfu.exe --cli --help
```

## Prerequisites

- C++20 compiler.
- Meson.
- Ninja.
- Qt 6 modules: Core, Gui, Network, Widgets, OpenGL, OpenGLWidgets, Multimedia, and MultimediaWidgets.
- Windows: `DbgHelp`, provided by the system SDK, for crash reporting.

See [`docs/DEPENDENCIES.md`](DEPENDENCIES.md) for the full dependency inventory
and packaging-toolchain notes.

## Windows Helper Build

The repository includes a PowerShell helper for the common Windows path:

```powershell
pwsh -NoProfile -File scripts/meson_build.ps1
```

Use the manual Meson commands when you need a custom build directory, Meson
option, compiler, or prefix.

## Vulkan Preview Option

The Vulkan 3D preview renderer is optional at build time. If Qt private RHI
headers are unavailable, Meson disables the Vulkan preview and builds the
portable OpenGL preview path.

```sh
meson setup builddir --backend ninja -Dvulkan_preview=enabled
meson setup builddir --backend ninja -Dvulkan_preview=disabled
```

Use `enabled` when you want the configure step to fail if Vulkan preview support
cannot be built. Use `disabled` for an OpenGL-only build.

## Tests

Run the Meson test suite:

```sh
meson test -C builddir
```

Run the support-matrix fixture contract explicitly:

```sh
meson test -C builddir support-matrix-fixtures
```

The release validation scripts also exercise CLI help, platform reports,
extension reports, and packaged artifacts:

```sh
python scripts/validate_build.py --binary builddir/src/pakfu --expected-version "$(cat VERSION)"
python scripts/validate_release_assets.py --dist dist --version "$(cat VERSION)"
```

## Core Library Target

PakFu also builds a non-UI static library target named `pakfu_core`.

```sh
meson compile -C builddir pakfu_core
meson compile -C builddir core_api_smoke_test
meson test -C builddir core-api-smoke
```

Installed builds publish:

- `pakfu_core`
- public headers under `include/pakfu`
- `pakfu_core.pc` pkg-config metadata

See [`docs/CORE_LIBRARY.md`](CORE_LIBRARY.md) for the source-level API contract.

## Parser Hardening Build

For parser hardening smoke tests with libFuzzer and sanitizers:

```sh
CC=clang CXX=clang++ meson setup builddir-fuzz --backend ninja --buildtype=debugoptimized -Dvulkan_preview=disabled -Dfuzzing=enabled -Db_sanitize=address,undefined
meson test -C builddir-fuzz --print-errorlogs
```

## Packaging

Platform packaging scripts live in `scripts/`:

```sh
scripts/package_linux.sh
scripts/package_macos.sh
```

Windows:

```powershell
pwsh -NoProfile -File scripts/package_windows.ps1
```

Release assets must follow the naming and manifest rules in
[`docs/RELEASES.md`](RELEASES.md). When adding or changing libraries, update
[`docs/DEPENDENCIES.md`](DEPENDENCIES.md).

## Documentation Checks

When changing `VERSION`, run:

```sh
python scripts/sync_doc_versions.py
```

To preview the packaged HTML user guide:

```sh
python scripts/build_user_guide.py --output dist/Documentation
```
