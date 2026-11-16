# Reusable classroom presentation {#SPEC-ODEUM-LESSON-CLASSROOM}

## Purpose and boundaries

Show the existing Banko lecturer and classroom beside the current lesson content. The native
lesson server remains responsible for progression and student interaction; Ergo owns the game.
This presentation is not an LLM replacement or a real-time 3D avatar renderer.

## Design

- Ship the rendered classroom as an embedded PNG using the existing asset pipeline. No new
  runtime dependencies, package installations, third-party network calls or machine-local paths.
- A small presentation module projects slide title/first point into the classroom board. Full
  slide text remains the authoritative, accessible content below the scene, including on phones.
- Clear the board at section transitions. Reconnection uses the existing snapshot replay.
- The lecturer name is explicit. Speech remains the existing opt-in browser speech synthesis;
  do not claim facial animation or speech recognition from a still image.
- Reuse the same scene for every plot. A new course does not require rendering a new background.

## Asset provenance

The classroom PNG is a 1280×720 native Blender render made on 2026-11-15 from the user's saved
`banko-v18-d3-hair-integrated.blend` and existing Schola `web/assets/classroom.png`.
The independently editable scene is stored as a local production artifact outside the repository.
Only the rendered image ships with the application; the 3D source and its inactive variants do not.
Original assets are not modified. Local reuse is within the user's requested teaching project;
this document does not assert a new public redistribution license.

Source SHA-256: model `0759cef0b77026d28031e28ddcb610d4ed148e34bc8adf945f28a7316063372b`,
background `7986c286d61d9d7e2e99218d5588d6cb0f248f886d51b04e286d3425395df577`.

## Dependency and boundary review

The browser loads only the existing same-origin lesson assets and socket. No install script,
new package, transitive dependency or startup external request is introduced. `textContent`
is used for lesson text; no HTML interpolation, dynamic evaluation or authentication changes.
The C++ media-type helper owns its returned string; the embedded image uses the existing
bounded-lifetime `Asset` storage and response-owned body. No new pointer arithmetic or shared
mutable state is introduced. Binary assets do not receive a text charset parameter.

## Verification requirements

Check actual asset responses and media types, lecture/section reset and reconnect, complete slide
readability, mobile layout, absent-JavaScript illustration behavior, and unchanged course pairing.
Record execution separately; merely inspecting markup is not an end-to-end pass.

2026-11-15: MSVC 19.52 Release build of `odeum-lesson` passed, using the existing pinned local
dependencies with FetchContent network updates disabled. `tools/e2e.cjs` now checks the PNG
signature/media type, loaded image, current slide projection and explicit rejoin. It has not
been executed in this worktree; no service was started from a worktree. Windows configuration
reads use an owned `_dupenv_s` result with RAII release, without disabling compiler warnings.

Revisor #3827's first preflight rejected `connection.cpp`. Reproducing its Clang invocation
reported two `deadcode.DeadStores` warnings in external Boost 1.87's `inflate_stream.ipp`
(lines 319 and 1072), despite exit code 0. Disabling the unused stream compression template
parameter did not remove those header diagnostics; that attempted change was reverted.
The review remains blocked. No analyzer rule, dependency or warning level was changed,
and the same unchanged implementation has not been resubmitted.

Course reuse: `action-lab` adds the graphical game and code-change exercises; `fair-combat`
is a 30-minute follow-up. See [production workflow and timing limits](ai-lesson-production.md).
The legacy course is retained. New courses use manual completion instead of implying that an
offline game has automatically reported successful learner actions.
