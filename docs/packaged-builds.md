# Packaged builds

Only public information belongs here. This repo is public, so console documentation, GDKX files and
Epic's Xbox platform extensions must never be committed (`Platforms/` is already ignored).

## What ends up in a build

Settings are in `Config/DefaultGame.ini` under `ProjectPackagingSettings`. The cooker only packs assets it
can trace from a map or another asset. C++ loads art by path string, which it can't trace, so
`/Game/Art`, `/Game/Audio` and `/Game/Maps` are always cooked. Put anything loaded by path under one of them.

Windows builds use DirectX 12 with Shader Model 6 only, because virtual shadow maps need it.

## Check a package without Windows

```
scripts/cloud/package.sh             # Development package, then a full match in the packaged game
scripts/cloud/package.sh Shipping    # Shipping package only (the playtest bot is left out of shipping)
```

This makes a Linux package with the same cook and staging settings. It catches missing assets and code that
only breaks outside the editor. It can't check Windows compile errors, DirectX shaders or real graphics.

## Windows build

On a Windows 11 machine with Unreal Engine 5.8 and Git LFS:

- Visual Studio 2022 (17.14) or 2026, with "Game development with C++" and "Desktop development with C++".
- MSVC 14.44.35211 or newer, or 14.50.35723 or newer. UE 5.8 refuses several older ones; the exact list is in
  the engine's `Engine/Config/Windows/Windows_SDK.json`.
- Windows SDK 10.0.22621.

```
git lfs install; git lfs pull
scripts\windows\package.ps1                      # Shipping
scripts\windows\package.ps1 -Config Development  # with logs and the console
```

The game lands in `Saved\Packages\<config>\Windows`.

## Signing

Signing is optional for private play tests. An unsigned game runs, but SmartScreen warns on a copy that was
downloaded. It matters once other people download the game.

`scripts\windows\sign.ps1 -PackageDir Saved\Packages\Shipping\Windows` signs with Azure Artifact Signing. It
reads the account from `ARTIFACT_SIGNING_ENDPOINT`, `ARTIFACT_SIGNING_ACCOUNT` and `ARTIFACT_SIGNING_PROFILE`.
A new signature can still trigger SmartScreen until the file has enough downloads.

## Xbox

The Windows build does not run on an Xbox, signed or not. The console needs its own build, made on Windows
with GDKX and Epic's Xbox extensions for Unreal, both of which are only given to approved developers.
Console packages don't use the Windows signing certificate.
