---
name: air360-firmware-release-bundle
description: Tag, build and package a requested Air360 firmware release, or package artifacts from an existing versioned build. Use when asked for release assets, including serial and OTA binaries. Use the firmware developer skill for ordinary builds.
---

# Air360 firmware release bundle

A tagged release and packaging an existing build are separate workflows. Read [release options and artifacts](references/release-options.md) for flags, version rules and the bundle contents.

## Cut a release

1. Use the requested version and intended commit. If the task references a merged PR, verify it is merged and local `main` matches the intended published commit. The script checks tracked cleanliness and whether the branch is behind upstream. It allows a branch ahead of upstream.
2. Run from the repository root, substituting the requested tag:

   ```bash
   python3 .agents/skills/air360-firmware-release-bundle/scripts/release_firmware.py v1.4
   ```

3. Verify the app descriptor has the exact tag and the output under `firmware/release/air360-<version>/` contains distinct serial and OTA images, split archive, checksums and release notes. Check the notes against the tagged commits. Record hardware testing or sign-off only if it happened.

The script tags before a clean ESP-IDF build so CMake embeds the requested version. On a build or packaging failure it removes a tag created by that run and keeps pre-existing tags. Push or publish only when the user has asked for that operation.

## Package an existing build

Use [create_release_bundle.py](scripts/create_release_bundle.py) for an already built version when the request is packaging only. Check the embedded version against the intended release and use the [artifact reference](references/release-options.md#bundle-contents) to distinguish the OTA and serial files. Publishing a bundle is a separate action.
