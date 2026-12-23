# Custos source copy

Since 2026-12-23 `custos/` holds only the Unity bridge and the documents (see
[below](#removal-of-the-node-runner)). The rest of this page records the import.

`custos/` was imported as the complete tracked source tree of Custos commit
`9993aa9cd73de610c2b49808d14388b012c0a40f`, imported by `git archive` on 2026-10-17.
All 249 tracked files were originally imported byte-for-byte. The original Custos repository is unchanged.
Git metadata, untracked logs, installed dependencies, generated builds and local secrets are not copied.

This snapshot retained its original product names and configuration for provenance. It is not
registered as a second Custos service and must not be started with the original machine-specific
application configuration. Odeum's active capture, transport, composition and recording entry points
are `native/presenter`, `native/relay`, and `native/program`; the existing native pipeline is retained
instead of replacing it with the older runner's FFmpeg/OBS paths. Odeum has no runtime dependency
on the original Custos checkout. Future source adaptations belong to this repository only.

## Odeum adaptations

2026-10-26: the remote-play frontend in this copy adds on-device eye/face
tracking for the active player, including phone front-camera selection,
calibration and local gaze overlay. See `spec/feature/mobile-play-eye-tracking.md`.
This adapts the preserved player source; it does not register or launch a second
Custos service, replace the native relay, or claim this page is deployed.

2026-12-13: the Unity bridge package `custos/unity/com.ludiars.custos-bridge` was
replaced with Custos main `df937cd` (Asset Import Worker guard, port retry after domain
reload, `/audio` and `CustosAudioFeed`; spec §0.0.1 in `custos/spec/feature/unity-bridge.md`)
and bumped to 0.2.0. Its Unity `.meta` files are now tracked so the package also loads
from a git URL. From this change on, Odeum is the source of truth for the bridge; the
copy in the Custos repository is no longer updated. Package name, namespace, menu,
`custos-bridge.json` and port 17778 are unchanged.

## Removal of the Node runner

2026-12-23: TypeScript is being removed from all LUDIARS repositories. The Node / TypeScript
runner of this copy had been ported to C++ (`native/runner`, see
[the port record](spec/plan/2026-10-30-runner-cpp-port.md)), so it was removed: `src/`, the server
tests, the Electron shell, `package.json`, the lockfile and the npm-related settings. This replaces
the earlier decision to keep the copy unedited. What is still used moved or stayed:

| Was | Now |
|---|---|
| `custos/public/` (browser UI) | `native/runner/web/` |
| `custos/src/capture/process-loopback/ProcessLoopback.cs` | `native/runner/process_loopback/ProcessLoopback.cs` |
| `custos/scripts/setup-gaze.mjs` (needed `npm ci`) | `native/runner/setup_gaze.cmake` (no Node) |
| browser UI tests, `custos/tests/*-logic.test.ts` and `play-eye-tracking.test.ts` | `native/runner/tests/web/*.test.mjs` (`node --test`, no packages) |
| `custos/unity/com.ludiars.custos-bridge` | unchanged: Unity projects read this path (`file:` and git URL) |
| `custos/native/custos-h264` | unchanged: builds the bridge's DLL into the package by relative path |
| `custos/config/*.json`, `custos/spec/`, `custos/review/` | unchanged |

Comments in `native/` and the documents under `custos/spec` that name `custos/src/...`, `src/...ts` or
`custos/tests/...` refer to the removed files. Read them with
`git show 916c193:custos/src/<path>`; the port record lists the C++ file for each one.
