# Release options and artifacts

## Options

| Flag | Use it when |
|------|-------------|
| `--push` | The user wants the branch and tag pushed as part of the release. Off by default: pushing a tag is outward-facing. |
| `--message`, `-m` | A custom annotated-tag message is wanted. |
| `--reuse-tag` | The tag already exists on HEAD (e.g. a previous run pushed the tag but the bundle was lost) and only the build + bundle should be redone. |
| `--no-clean` | A quick re-run after a successful clean build of the same commit; runs `idf.py reconfigure build` instead of a full clean rebuild. Never for the first build of a release. |
| `--skip-build` | `firmware/build` was already built on this exact tag and only packaging is needed. The version check still applies. |
| `--any-branch` | A hotfix or experiment must be tagged from a branch other than `main`. Say so explicitly in the report. |
| `--branch NAME` | The release branch is not `main`. |
| `--no-fetch` | Offline; compares against the locally cached upstream ref when available. |
| `--idf-export PATH` | ESP-IDF lives elsewhere (also `AIR360_IDF_EXPORT`). |

## Packaging only

`python3 .agents/skills/air360-firmware-release-bundle/scripts/create_release_bundle.py <version>` packages an existing `firmware/build` without touching git. `release_firmware.py` calls it internally; run it directly only to re-package a build that was already made on the tag. It refuses a build whose `project_version` differs from the requested version or ends in `-dirty`; `--allow-version-mismatch` and `--allow-dirty` override that for local test bundles, which are then named after the build's own version (for example `air360-v7379ef3-dirty-…`) and must not be published.

## Bundle contents

`firmware/release/air360-<version>/` contains:

- `air360-<version>-esp32s3-16mb-full.bin` — merged single image (bootloader + partition table + otadata + app), shipped uncompressed. **Serial flashing only**: write to `0x0` with esptool or espflash.app. Not OTA-flashable — it starts with the bootloader, so OTA fails with `ESP_ERR_OTA_VALIDATE_FAILED`.
- `air360-<version>-esp32s3-16mb-ota.bin` — the application image only. **This is the file for OTA updates.**
- `split/` — `bootloader.bin`, `partition-table.bin`, `ota_data_initial.bin`, `air360_firmware.bin`, and `flash-offsets.txt` (target, flash mode/freq/size, offset per file).
- `air360-<version>-esp32s3-16mb-split.zip` — the `split/` folder; entry timestamps are the release commit's date, so the archive is byte-reproducible for the same build.
- `release-notes.md` — `# Release Notes`, a one-paragraph factual summary, `## Highlights` (non-merge commit subjects between the previous tag and this one; an empty range reads as a stabilization release), and `## Flashing` (which asset is for serial vs OTA). Editorial notes (testing duration, sign-off) are added by hand.
- `sha256sums.txt` — checksums of both `.bin` images, every file in `split/`, and the zip.

The target and flash-size parts of the names come from `build/flasher_args.json`, so they follow the build rather than being hard-coded.

Upload to the GitHub release: the two `.bin` files, the split zip, `sha256sums.txt`, and the release notes text.

## Validation

`release_firmware.py` already fails on a missing build, a version mismatch, a dirty build, or a failed `merge-bin`. Before reporting, still confirm:

- the `==> Done` block printed the bundle path;
- `release-notes.md` names the requested version and the highlights look like this release's commits (if the range is wrong, the previous tag was not reachable from `main`);
- `git tag -l <version>` shows the tag, and `git describe --tags` on `main` returns exactly the version.
