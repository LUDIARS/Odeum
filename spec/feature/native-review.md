# Native review environment {#SPEC-ODEUM-NATIVE-REVIEW}

## Scope

Odeum's `praesidium.json` registers every tracked C/C++ translation unit,
including native tests and the archived Custos encoder, except the three remaining runner units described in
[Runner, fuzz and limits units](#SPEC-ODEUM-NATIVE-REVIEW-RUNNER) (at that time 242 of 250). The registry does not
exclude optional targets or mark unavailable dependencies as successful.
Praesidium performs compiler analysis; it does not execute these programs.
Windows is the configured analysis platform. Objective-C++ macOS sources are
outside Praesidium's currently supported source extensions, not verified here.

The language standards follow `native/CMakeLists.txt` (C++23) and
`custos/native/custos-h264/CMakeLists.txt` (C++23). Repository-relative include
roots cover protocol, relay, presenter, program, odeum-lesson and the Custos encoder.
The Windows, static datachannel and header-only Boost definitions follow the
native CMake build. No warning suppression, replacement headers or analyzer
disabling defines are used.

## Host-owned dependencies

Header package locations are registered in the review host's
`praesidium.host.json`, outside the submitted checkout. Existing compiler and
other-project package mappings are preserved. Package directories are resolved
before any compiler process starts. Missing packages remain errors.

| Package key | Source |
| --- | --- |
| `odeum-json-3-11-3` | nlohmann/json v3.11.3 release, SHA-256 `d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d` |
| `odeum-boost-1-87-0` | Boost 1.87.0 b2-nodocs zip, SHA-256 `40efbb1f38b8cf186fd7bb12809f561ae1c233bae0f75146862e9bfce77d0d42` |
| `odeum-datachannel-d9391849` | libdatachannel commit prefix `d9391849`, as pinned by CMake |
| `odeum-opus-1-5-2` | Opus commit `ddbe48383984d56acd9e1ab6a090c54ca6b735a6`, as pinned by CMake |
| `odeum-openssl-3` | Installed OpenSSL 3 development headers |
| `odeum-lorica-5e8281b` | Lorica `include/` at commit `5e8281b0e60fa16f814e16eaa620715937e8618d`, as pinned by `native/CMakeLists.txt` |
| `tela` | Existing host registration for Tela public headers |
| `odeum-pictor` | Pictor public headers from the local checkout |

The libdatachannel codeload archive downloaded for the pinned commit has
SHA-256 `def5cc33133b84a4936b80cc7540250f1f72b28fe9e327500c98449a3efbf759`.
The Opus codeload archive has SHA-256
`18e9d9e26565e279753aafb6823a482ef85ea9fddbfdcdbff8fd095b12dd96b6`.
Release archive hashes for JSON and Boost are checked against the existing
CMake pins before extraction. Boost header entries are extracted and CRC-checked
with Python's zip reader because Windows tar reports unreadable archive entries.

## Browser test preparation

Since 2026-12-23 the browser tests run on Node's own test runner
(`node --test native/runner/tests/web/...`, Node 22.7 or later) and need no packages. The
`install-play-dependencies` case (`npm ci --ignore-scripts`, `cwd: custos`) in Revisor's Odeum
registration must be removed on the host: `custos/package-lock.json` no longer exists, so that
preparation would fail and stop the review before any test runs. The tests do not launch the
player or acquire a camera.

## Known boundary

`native/program/render/pictor_offscreen_renderer.cpp` references
`pictor/surface/offscreen_target.h`, an API explicitly described by the existing
source as proposed and unavailable. Normal CMake builds omit that target unless
`ODEUM_PROGRAM_PICTOR_OFFSCREEN` is enabled. Praesidium requires every source
unit, so this is still an analysis prerequisite. Do not hide the source from the
scan or manufacture an API header to obtain a passing result.

## Configuration validation

The registry has 115 unique entries and no omitted tracked translation units.
The first complete Praesidium invocation reached 50 passed compiler analyses,
one compilation failure and 64 `native.analysis-budget` errors: Revisor's two
workers share a fixed 120-second budget. The one compilation failure was a
missing `RTC_ENABLE_WEBSOCKET=1` definition; adding the library's public CMake
definitions (`RTC_ENABLE_WEBSOCKET=1`, `RTC_ENABLE_MEDIA=1`) made the affected
file pass targeted compiler analysis. No gate timeout was changed.

The inspection budget issue is tracked as Actio
`296f96de-3bf4-48e1-94f8-f93366aaaf8f` (Revisor). Targeted follow-up compilation is
configuration diagnostics, not a substitute for the formal complete scan.
The Pictor offscreen source reports its real missing-header error. The relay
entry point, program app and program archive test source compile in targeted
analysis. Test executables and the Odeum service were not run.

Follow-up diagnostics attempted the remaining 65 units with the same compiler
flags and per-process timeout, outside the formal whole-repository gate. 61
passed and four remain unresolved:

- `program/render/pictor_offscreen_renderer.cpp`: missing proposed Pictor header.
- `relay/connection.cpp`: analysis did not complete successfully and produced
  no warning/error diagnostic. Syntax-only compilation subsequently passed;
  this does not establish analyzer completion.
- `relay/media.cpp`: analyzer reports a potential `_Rep` allocation leak at the
  end of `MediaRoom::link`. This is an unresolved finding, not a confirmed leak.
- `relay/server.cpp`: two `deadcode.DeadStores` warnings originate in Boost's
  `inflate_stream.ipp`. Product CMake marks Boost as SYSTEM; Praesidium currently
  supplies every host package with `-I`, so that include distinction is absent.

Thus the combined diagnostic attempts have 111 passing units, but there is no
passing complete gate. The optional-Pictor issue could not be filed through
bug-report because Actio reports zero teams for project `Od`; it remains recorded
here and in the existing mobile-play task's session notes.

The SYSTEM-include limitation is tracked as Actio
`393aed37-522c-470c-aa15-c0ddbc48b1eb` (Revisor). Both Revisor issues are separate
from this repository's configuration change; this patch does not modify the
reviewer's checks or acceptance policy.

## odeum-lesson units {#SPEC-ODEUM-NATIVE-REVIEW-LESSON}

The 42 odeum-lesson translation units (`native/lesson/**`, `native/tests/lesson_*_tests.cpp`)
follow the CMake targets in `native/lesson/CMakeLists.txt` rather than the relay's
all-package entry, so each unit only asks the host for headers its target links:

| Target | Units | Include roots | Packages | Extra definitions |
| --- | --- | --- | --- | --- |
| `odeum_lesson_core` | `core/*.cpp` (17) | `native/protocol/include`, `native/lesson/core` | `odeum-json-3-11-3` | none |
| `odeum_lesson_service` | `catalog`, `school`, `tool_desk`, `console_guard` | + `native/relay`, `native/lesson` | + `odeum-openssl-3` | none |
| `odeum_lesson_transport` + `odeum-lesson` | `config`, `server`, `server_tools`, `connection`, `main` | as service | + `odeum-boost-1-87-0` | `BOOST_ERROR_CODE_HEADER_ONLY` |
| lesson tests | `native/tests/lesson_*_tests.cpp` (16) | as service + `native/tests` | as service | none |

All of them carry the Windows definitions the other Odeum units use
(`WIN32_LEAN_AND_MEAN`, `NOMINMAX`, `_WIN32_WINNT=0x0A00`, `UNICODE`, `_UNICODE`). The
libdatachannel definitions are omitted because no lesson target links libdatachannel.

The first scoped analysis of the lesson change (Windows target, clang 18) found:

- `core/timeline.cpp`: `core.DivideZero` in `build_timeline` when the sections' minutes add up
  to zero. `parse_plot` never produces such a plot, but `build_timeline` is public; it now
  rejects it with `invalid_plot`, and `lesson_timeline_tests.cpp` checks that.
- `server.cpp`, `connection.cpp`: the two `deadcode.DeadStores` warnings in Boost's
  `inflate_stream.ipp`, the same SYSTEM-include limitation described above for
  `relay/server.cpp` (Actio `393aed37-522c-470c-aa15-c0ddbc48b1eb`). They are not lesson defects
  and remain errors until Praesidium can pass host packages as system includes.

## Lorica check unit {#SPEC-ODEUM-NATIVE-REVIEW-LORICA}

`native/tests/lorica_applied_tests.cpp` is registered like its baseline target
(`odeum_lorica_applied_baseline_tests`): no repository include roots, the package
`odeum-lorica-5e8281b`, the Windows definitions above, and `ODEUM_LORICA_TEST_EXTENDED=0`,
`ODEUM_LORICA_TEST_OPTIMIZED=1`, which the unit requires (it stops with `#error` without them).
Lorica's force-included `lorica/unsafe_api.hpp` is not part of the entry (Praesidium units have no
force-include); the unsafe-API rejection is checked by the build probes, not by this unit. The
other registered units that include Lorica headers since #6 (`native/relay/http_query.cpp`,
`native/program/core/amf0.cpp`, `native/program/core/rtmp_chunk.cpp`) list the package too; without
it they stopped with `fatal error: 'lorica/…' file not found`. The compile commands' dependency lists
show no other previously registered unit reading a Lorica header.

## Runner, fuzz and limits units {#SPEC-ODEUM-NATIVE-REVIEW-RUNNER}

The translation units #6 added (`native/runner/**`, `native/fuzz/**`, `native/protocol/{bounded_file,json_limits,rtcp}.cpp`,
`native/tests/{runner_*,*_limits}_tests.cpp`) are registered from their compile commands in a build configured with
`ODEUM_BUILD_PRESENTER_CORE=ON` and `ODEUM_BUILD_PROGRAM_CORE=ON` (so that the presenter and program fuzz entries and
limits tests have a command too): the repository include roots of the command, one host package per third-party
include root (`odeum-json-3-11-3`, `odeum-boost-1-87-0`, `odeum-datachannel-d9391849`, `odeum-lorica-5e8281b`; every
Odeum target links `Lorica::boundary`), `odeum-openssl-3` when the unit reads OpenSSL headers (from the system include
path, so the command has no `-I` for it), the command's own definitions (`BOOST_ERROR_CODE_HEADER_ONLY`, `RTC_*`,
`ODEUM_RUNNER_HAS_WEBRTC`) and the Windows definitions above. Lorica's hardening definitions (`_GLIBCXX_ASSERTIONS`,
`_FORTIFY_SOURCE`, `_LIBCPP_HARDENING_MODE`) and the force-included `lorica/unsafe_api.hpp` are not part of an entry,
as for the Lorica check unit. `native/fuzz/regress_main.cpp` is compiled into every regress executable with that
entry's include roots; it reads only standard headers and is registered with the `ws_message` entry's command.

`native/runner/adapters/process_posix.cpp` and `process_windows.cpp` are both built on every platform and select their
backend with `#ifdef _WIN32` inside the unit, so both are analysed on the Windows host (the POSIX one is empty there).
`native/tests/relay_limits_tests.cpp` used `setenv` / `unsetenv` / `getpid` and passed a `std::filesystem::path`'s
`c_str()` as `char*`; it now keeps both backends in the unit (`_putenv_s` / `_getpid` on Windows), so it compiles
on the analysis host.

Historical baseline: 72 of the 85 units were registered. In one Revisor-equivalent run of the 75 changed entries (these 72 and the three
Lorica fixes; two workers, 60 s per compiler) all 75 passed in 240 s, against a scheduling budget of 2,340 s.
The other 13 units analyse with the same configuration but report findings inside Boost, not in Odeum code, so they
were left unregistered until Praesidium could pass host packages as system includes (Actio
`393aed37-522c-470c-aa15-c0ddbc48b1eb`, the limitation described above for `relay/server.cpp`):

| Units | Finding (Boost 1.87.0) |
| --- | --- |
| `runner/adapters/process_common.cpp`, `process_windows.cpp`, `http_client.cpp`, `runner/app/apps_runner.cpp` | `boost/asio/detail/impl/win_thread.ipp:79:20` and `:90:38`, `cplusplus.NewDelete`, on the path that creates the IOCP thread for the first `basic_waitable_timer` (Windows only) |
| `runner/app/http_server.cpp`, `tests/runner_{auth,boundary,http,media,playlog,process,unity,webrtc}_tests.cpp` | `boost/beast/zlib/detail/inflate_stream.ipp:319:21` and `:1072:21`, `deadcode.DeadStores` |

`runner/adapters/http_client.cpp` (about 75 s) and `tests/runner_http_tests.cpp` (about 64 s) also exceed the
60-second compiler limit on this host; `tests/runner_config_tests.cpp` takes 59 to 61 s and passed in the run above,
so a change to it can fail with a timeout on a slower host. A PR that changes one of the 13 unregistered units
still stops with `native.configuration-required`; registering them would turn that into the Boost finding.

## Fuzz entries {#SPEC-ODEUM-NATIVE-REVIEW-FUZZ}

`native/fuzz/<module>/fuzz_<target>.cpp` holds one `LLVMFuzzerTestOneInput` per reader of outside input (AIFormat
RULE_CODE_CPP §C3.8), 28 in all. Every compiler builds the regress executable that replays `native/fuzz/seeds/<entry>`
under CTest (`odeum.fuzz.<entry>`, label `sanitize`); Clang with `-DODEUM_FUZZ=ON` also builds the libFuzzer executable
with ASan, UBSan and `float-cast-overflow` on every target. An uncaught exception, a sanitizer report and a failed
`odeum_fuzz::require` are all failures. An input that failed is fixed first and then kept as `seeds/<entry>/regress_*`.

| Module | What the entries read |
| --- | --- |
| `protocol` | WebSocket messages, tickets, RTCP, bounded JSON |
| `relay` | HTTP targets, Host / Origin, join codes, the TURN reply, ICE server lists, SDP and candidates, reactions and polls |
| `presenter` | launch links, the settings file, relay messages shown on the overlay |
| `program` | RTMP and AMF0, recordings, Annex-B to FLV, the settings file and ingest URL |
| `runner` | browser messages, HTTP text, HTTP bodies, `apps.json` and farm files, the bridge's H.264 stream, RTP / RTCP |
| `remote_play` | the browser's offer, the TURN reply, the STUN list |
| `lesson` | WebSocket messages, plot files, a linked tool's bodies |

Not covered by an entry: HTTP and WebSocket framing (Boost.Beast), ICE / DTLS / SRTP (libdatachannel), Opus and the
operating systems' video decoders. These are third-party readers; Odeum's own limits sit in front of them.

## Test base {#SPEC-ODEUM-NATIVE-REVIEW-TEST-BASE}

The native tests stay on Odeum's own helpers: `native/tests/check.hpp` (`run`, `check`, `rejects`) and, for the named
cases of the runner, `native/tests/runner_check.hpp` (`run_all`). They are not moved to Ergo's mini-gtest, the framework
AIFormat RULE_CODE_CPP §C3.1 names for Ergo and the repositories that take Ergo in. Odeum is on the other side: Ergo adds
`native/` with `add_subdirectory` (`ERGO_ODEUM_SOURCE_DIR`, for Ergo Studio's remote play), so linking `ergo_gtest_main`
here would make the two repositories depend on each other. That is the case §C3.1 exempts Pictor for, and Odeum follows
the same terms: one base of its own, no second framework (GoogleTest, Catch2 and doctest stay out).

`cpp-rules.json` records this for the rule table: §C3.1, and §C3.2 because each test calls the base from its own `main`.
Turning §C3.1 off also stops the table from reporting a new framework, so a review has to refuse one. New tests are still
registered through the lists in `native/tests/CMakeLists.txt` and `runner_tests.cmake`. Revisit this when Ergo's test
target becomes available without Ergo.

## Registered native tests {#SPEC-ODEUM-NATIVE-REVIEW-TESTS}

Because `.augur/tests.jsonl` exists, Revisor runs only the registered preparation cases
(names such as `configure`, `setup-*`, `install-*`) and then the Augur bundle of each target
domain; plain `build` / `ctest` cases are not run for code changes. The native CTest tests are
therefore ledger records (`runner: command`), one per CTest name, for example
`ctest --test-dir native/build -R ^odeum\.lesson\.plot$ --output-on-failure --no-tests=error`.
`--no-tests=error` makes a record fail when its executable was not built instead of passing empty.

- `odeum.lesson.*` (16): business domain `ai-lesson`.
- `odeum.protocol`, `odeum.ticket`: `live-protocol`. The other default-build relay tests: `live-relay`.
- `odeum.overlay` (`live-relay`) was registered as `candidate` while it crashed at process exit
  (libdatachannel threads touching OpenSSL during `atexit`, see
  `spec/tasks/2026-11-11-ai-lesson-handoff.md`). #6 fixed that; #8 checked 30 of 30 runs and promoted it to `active`.
- `odeum.lorica_applied.unsafe_api.{baseline,extended}.{accepted_bounded,rejected_copy,rejected_format}`
  (`test-support`, the domain whose membership holds `native/tests/lorica_*`, so the bundle runs
  whenever those files change): each builds one probe target of
  `native/tests/lorica_unsafe_api_probes.cmake` in `native/build` (nothing is run), so they need the
  configured tree, not only the default build. Where Odeum does not apply
  `lorica_deprecate_unsafe_apis` (or EXTENDED) CTest reports them skipped with the reason.
- `odeum.lorica_applied.{baseline,extended,compile_commands}`: `test-support`, as the probes.
  `odeum.lorica_applied.binary.<exe>` (Lorica's `verify_binary.py`, registered by CMake only when python3 is found):
  `test-support` and the domain of the executable (`live-relay`, `ai-lesson`, `remote-runner` for the runner and unityctl).
- `odeum.runner.*` (11): `remote-runner`, the domain whose membership holds `native/runner/**` and `native/tests/runner_*`.
- `odeum.fuzz.<entry>` (20, the regress executables that replay `native/fuzz/seeds/<entry>`): the domain of the library the
  entry exercises (`live-protocol`, `live-relay`, `remote-runner`, `ai-lesson`), whose membership also holds that entry and its seeds.
- `odeum.remote_play`: `remote-runner`.
- `odeum.files`: `local-files`.
- `odeum.relay.limits` (`live-relay`), `odeum.protocol.limits` (`live-protocol`), `odeum.lesson.limits` (`ai-lesson`).
  Each test file belongs to the domain of what it tests, so a change to the test itself runs it too.
- `odeum.relay_contract` (`live-relay`): the predicates in `contracts/` for the relay and the protocol,
  held against the real functions and against broken results (`contracts/README.md`).
- Presenter and program tests (including `odeum.presenter.{limits,contract}`, `odeum.program.{limits,contract}` and the fuzz entries
  under `native/fuzz/{presenter,program}`) are only built with their CMake options and are not registered here: the review
  build does not contain them, so `--no-tests=error` would fail their records.

Every CTest test of the default build (78) has exactly one record whose `-R` expression selects only that test.

The records expect `native/build` to be configured and built by the Revisor registration's
preparation cases, in this order: `configure` (`cmake -S native -B native/build -G Ninja
-DCMAKE_BUILD_TYPE=Release`) and `setup-build` (`cmake --build native/build`). Lorica is a
private repository that `configure` fetches at the pinned commit; a review host without access to it
passes a local checkout of that commit with `-DLORICA_SOURCE_DIR=<checkout>` in its registration.

### Windows preparation contract

The Windows review registration must use setup-recognized names (`setup-native-configure`
and `setup-native-build`) and the same `native/build` directory as the ledger. Names such
as `native-configure` and `native-build` are not preparation cases in the Augur route.
The November 16 classroom review failed before executing tests because neither preparation
case ran and the older registration also pointed at `native/build-review`.

CTest ledger commands explicitly select `-C Release`, matching `cmake --build native/build
--config Release` for Visual Studio generators; single-config Release builds also accept it.
Keep `BUILD_TESTING`, relay, lesson and runner enabled so the existing ledger coverage is
preserved. Windows hosts may supply the already pinned JSON, Boost and libdatachannel
source directories, the pinned Lorica checkout, OpenSSL and a Python interpreter through
their registration. These are host paths, not repository dependencies. Preparation must
fail before domain bundles if configuration or compilation fails; do not remove records
or weaken `--no-tests=error` to hide missing build output.

The same Windows build exposed POSIX-only `getpid` calls in test temporary-path helpers.
`test_process_id.hpp` selects `_getpid` on Windows and `getpid` on POSIX without changing
test assertions. The pinned usrsctp dependency also triggered MSVC C4703 under `/sdl`
in `sctp_lower_sosend`'s early-error cleanup. A build-local copy initializes `inp` and
`asoc` to null; normal paths still assign them before use and cleanup remains guarded
by the existing lock/reference flags and `stcb`. The shared dependency cache is untouched,
all hardening stays enabled, and changed upstream context fails configuration for review.
No dependency or install script is added. The existing BSD-licensed SCTP implementation
is retained for protocol compatibility; replacing this complex transport with custom code
would increase risk. The patch copies its copyright/license header and does not add
network calls, subprocesses, buffer allocations, pointer ownership changes or concurrent access.
MSVC also uses `/bigobj` for Odeum's own translation units: the hardened Beast-based
runner HTTP client exceeds the default COFF section limit (C1128). This changes the
object format capacity, not warning policy or runtime bounds.
The full build additionally exposed deprecated `getenv` calls in relay configuration,
runner settings and the Unity CLI. These use the existing owned `environment_value`
helper; optional TURN strings stay alive until the parser copies them. Missing and
empty values retain their caller-specific semantics, and tokens are neither logged
nor sent to new destinations. The runner app and CLI explicitly link the existing
protocol library for that shared header; no package is added.

CTest then exposed Windows fixture assumptions: test input files now explicitly use
binary LF bytes, path comparisons use generic separators, temporary process working
directories use the platform temp directory, and the token reader closes before file
replacement/removal. The process suite uses its existing shell to find `cat`, rather
than assuming that Git's Unix tools are globally on the Windows PATH. Its commands
remain fixed local test programs with a dummy environment value; they send no data.

The play-log salt's owner-only assertion exposed a real Windows permission gap.
New or empty salt files now receive a protected owner-rights DACL before any secret
bytes are written. The test reads the actual Windows DACL instead of POSIX permission
bits. POSIX creation retains mode 0600 and now reapplies it when replacing an empty
file. Existing non-empty salt migration is outside this fix. Windows uses the OS
security API (`advapi32`), with descriptor and file handles released on every path;
the write size is checked before DWORD conversion and partial writes are rejected.
No authentication or cryptographic implementation is replaced.

References: Microsoft [file security](https://learn.microsoft.com/en-us/windows/win32/fileio/file-security-and-access-rights)
and [owner-rights SID](https://learn.microsoft.com/en-us/windows/win32/secauthz/sid-strings).

The remaining HTTP boundary failure was intermittent: after rejecting a body larger
than 256 KiB, Windows reset a socket closed with unread request bytes, discarding the
413 response. Rejected requests now half-close the response and discard residual
input with a fixed 4 KiB buffer, a 1 MiB total budget and a one-second deadline before
closing. Normal request parsing and body/header limits are unchanged. No new outbound
connection or dependency is introduced. The shared connection owns the buffer until
the completion callback finishes; all error, EOF, budget and timeout paths close it.
The test client now rejects incomplete responses explicitly instead of treating a
partially parsed reply as valid. Repeated HTTP regression runs cover this timing failure.

Verification (2026-11-16, Windows/MSVC Release): full default native build succeeded;
CTest discovered all 63 native ledger names and completed with 56 passed, zero failed,
and seven pre-existing platform skips (compile-command export and unsafe-API probes).
The HTTP suite then passed 20 consecutive runs. All 64 ledger records are preserved
(63 CTest commands changed only by adding `-C Release`, plus the existing web record).
This is local build/test evidence, not a completed Revisor review or runtime deployment.

### Classroom review configuration follow-up

PR 3827 at `74b8c4f` was subsequently blocked before tests by
`native.configuration-required`. The previously omitted runner HTTP server and four
modified runner test units (boundary, HTTP, playlog and process), plus the new private
Windows file adapter, are now registered. The settings and Unity CLI entries also
include the shared protocol headers they now use. The inspection host was missing
`odeum-lorica-5e8281b`; it now maps that package to the same pinned Lorica include tree
used by the successful build. Other host mappings are preserved.

Revisor now uses system includes for host packages and a bounded 120-second compiler
process limit, so these changed units are submitted to actual analysis, not exempted.
Eight unchanged units from the historical list remained unregistered: adapters
`http_client`, `process_common`, `process_windows`; app `apps_runner`; tests `runner_auth`,
`runner_media`, `runner_unity`, `runner_webrtc`. On 2026-12-23 the five of them changed with the removal of
the Node runner were registered (all but `process_common`, `runner_auth` and `runner_media`), with the new
`runner/adapters/environment.cpp`; their analysis has not been run. A future change to any of them still
requires registration; this PR does not claim their compiler analysis passed.

The combined lesson connection unit exceeded the 120-second analyzer limit even
when inspected alone. Its unchanged methods are now separated into lifecycle,
HTTP routing/responses, and WebSocket transport translation units. CMake and native
inspection registrations include all three. The limit is unchanged; no unit is
exempted. A source comparison confirms all 15 moved method definitions are verbatim.

This split adds no dependency, installation script, transitive dependency, or
network destination. It retains Boost.Beast/Asio for HTTP and WebSocket parsing
instead of implementing protocols locally; existing pinned versions and licenses
remain unchanged. Buffer ownership, connection lifetime, queue limits and admission
checks are preserved by keeping the method bodies and shared class unchanged.

Post-split verification (2026-11-16): Release build and all 63 registered CTest
cases completed (56 passed, zero failed, seven existing platform skips). Actual
Revisor compiler passes succeeded for all three connection units with no diagnostics;
the analyzer passes took 40.4, 43.4 and 92.5 seconds, below the unchanged 120-second
limit. The other 20 changed units had already passed the same preflight. All 244
native configurations resolve their host include packages. clangd definition and
reference requests also resolved the lifecycle call to the class declaration.
These are local verification results; Revisor merge and runtime reflection remain
separate checks.

Post-split verification (2026-11-16): Release build and all 63 registered CTest
cases completed (56 passed, zero failed, seven existing platform skips). Actual
Revisor compiler passes succeeded for all three connection units with no diagnostics;
the analyzer passes took 40.4, 43.4 and 92.5 seconds, below the unchanged 120-second
limit. The other 20 changed units had already passed the same preflight. All 244
native configurations resolve their host include packages. clangd definition and
reference requests also resolved the lifecycle call to the class declaration.
These are local verification results; Revisor merge and runtime reflection remain
separate checks.
