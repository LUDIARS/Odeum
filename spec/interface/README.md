---
title: Odeum の API 一覧
type: interface
service: odeum
domain: remote-runner
status: draft
---

# Odeum の API 一覧

Odeum の外から呼ばれる口の全部を載せる。書式は AIFormat の `FORMAT_API.md`、チェーンの意味は AIFormat の
`protocol/stateful-process-chain.md` に従う。2026-12-25 に main (fe1b9e1) の C++ のコードを読んで書いた。

- 実行ファイルごとに口が分かれる。runner (7676 と 4649)、relay (4400)、授業の生徒側 (4410) と操作卓 (127.0.0.1 の 4411)。
- `waitMs` と `timeoutMs` は宣言で、計った値ではない。今の動きとの差は「現物との差」に書く。
- `チェーン (運び方は未確定)` は、HTTP と WebSocket で運ぶ形が AIFormat で決まるのを待っている。それまで今の口のまま動かす。
- 相手の略号: `browser` は各ページ、`cli` は人と手元の AI、`glab` は GLab、`ergo` は Ergo Studio、`excubitor` は死活確認。

## runner: アプリの操作

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`runner.health.read`](runner-apps.md#runnerhealthread) | `GET /api/health` | 単発 | 1000 / - | なし | `excubitor` |
| [`runner.encoder.read`](runner-apps.md#runnerencoderread) | `GET /api/video/encoder` | 単発 | 1000 / - | なし | `browser` |
| [`app.list`](runner-apps.md#appread) | `GET /api/apps` | 単発 | 1000 / - | なし | `browser` |
| [`app.read`](runner-apps.md#appread) | `GET /api/apps/:id` | 単発 | 1000 / - | なし | `browser` |
| [`app.status.read`](runner-apps.md#appread) | `GET /api/apps/:id/status` | 単発 | 1000 / - | なし | `browser` |
| [`app.session.run`](runner-apps.md#appsessionrun) | `POST /api/apps/:id/{build,run,test}` | チェーン (運び方は未確定) | 1000 / 3720000 | あり | `browser` |
| [`app.process.stop`](runner-apps.md#appprocessstop) | `POST /api/apps/:id/kill` | 単発 | 3000 / - | あり | `browser` |
| [`app.operation.cancel`](runner-apps.md#appoperationcancel) | `POST /api/apps/:id/build/cancel`、`/test/cancel` | 単発 | 1000 / - | あり | `browser` |
| [`app.screenshot.read`](runner-apps.md#appscreenshotread) | `POST /api/apps/:id/screenshot` | 単発 | 8000 / - | なし | `browser` |
| [`settings.stream.read`](runner-apps.md#settingsstreamwrite) | `GET /api/settings/stream` | 単発 | 1000 / - | なし | `browser` |
| [`settings.stream.write`](runner-apps.md#settingsstreamwrite) | `PUT /api/settings/stream` | 単発 | 1000 / - | あり | `browser` |
| [`playlog.list`](runner-apps.md#playlogread) | `GET /api/playlogs` | 単発 | 1000 / - | なし | `browser`、`cli` |
| [`playlog.read`](runner-apps.md#playlogread) | `GET /api/playlogs/:appId/:run` | 単発 | 3000 / - | なし | `browser`、`cli` |

## runner: 映像と操作

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`live.connection.open`](runner-live.md#liveconnectionopen) | WebSocket `/ws` | 単発 | 1000 / - | なし | `browser` |
| [`live.app.subscribe`](runner-live.md#liveappsubscribe) | WebSocket `subscribe`、`unsubscribe`、`audience-subscribe` | 単発 | 1000 / - | なし | `browser` |
| [`live.input.send`](runner-live.md#liveinputsend) | WebSocket `key`、`click`、`pointer`、`button`、`control` | 単発 | 1000 / - | あり | `browser` |
| [`live.comment.send`](runner-live.md#livecommentsend) | WebSocket `comment`、`audience-send` | 単発 | 1000 / - | あり | `browser` |
| [`rtc.session.create`](runner-live.md#rtcsessioncreate) | `POST /api/apps/:id/rtc/offer` | 単発 | 6000 / - | あり | `browser` |
| [`rtc.session.close`](runner-live.md#rtcsessionclose) | `POST /api/apps/:id/rtc/close` | 単発 | 1000 / - | あり | `browser` |
| [`rtc.ice-servers.read`](runner-live.md#rtcice-serversread) | `GET /api/apps/_/rtc/ice-servers` | 単発 | 10000 / - | なし | `browser` |
| [`rtc.diagnostic.read`](runner-live.md#rtcdiagnosticread) | `GET /api/apps/_/rtc/diagnostic` | 単発 | 1000 / - | なし | `cli` |

## runner: Unity

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`unity.editor.read`](runner-unity.md#unityeditorread) | `GET /api/unity/:appId/{health,status,compile-status,scene,hierarchy,log}` | 単発 | 10000 / - | なし | `browser`、`cli` |
| [`unity.compile.run`](runner-unity.md#unitycompilerun) | `POST /api/unity/:appId/{compile,refresh}` | チェーン (運び方は未確定) | 1000 / 630000 | あり | `browser`、`cli` |
| [`unity.editor.operate`](runner-unity.md#unityeditoroperate) | `POST /api/unity/:appId/{play,stop,publish-capture}` | 単発 | 10000 / - | あり | `browser`、`cli` |

## runner: 端末の貸し出し

設定したときだけ開く。

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`farm.device.list`](runner-farm.md#farmdevicelist) | `GET /api/farm/devices` | 単発 | 1000 / - | なし | `browser`、`cli` |
| [`farm.lease.create`](runner-farm.md#farmleasecreate) | `POST /api/farm/devices/:id/lease` | 単発 | 1000 / - | あり | `browser`、`cli` |
| [`farm.lease.renew`](runner-farm.md#farmleaserenew) | `POST /api/farm/devices/:id/lease/renew` | 単発 | 1000 / - | あり | `browser`、`cli` |
| [`farm.lease.release`](runner-farm.md#farmleaserelease) | `POST /api/farm/devices/:id/lease/release` | 単発 | 1000 / - | あり | `browser`、`cli` |
| [`farm.host.report`](runner-farm.md#farmhostreport) | `POST /api/farm/hosts/:hostId/report` | 単発 | 1000 / - | あり | 端末をつないだ PC |

## relay: 生配信の中継

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`relay.health.read`](relay.md#relayhealthread) | `GET /api/health`、`GET /health` (古い口) | 単発 | 1000 / - | なし | `excubitor` |
| [`relay.session.list`](relay.md#relaysessionlist) | `GET /v1/sessions` | 単発 | 1000 / - | なし | `glab` |
| [`relay.session.join`](relay.md#relaysessionjoin) | WebSocket `/v1/ws?ticket=` | 単発 | 1000 / - | あり | `odeum-presenter`、`odeum-program`、`browser` |
| [`relay.guest.join`](relay.md#relayguestjoin) | WebSocket `/v1/guest?code=&name=` | 単発 | 1000 / - | あり | `browser` |
| [`relay.overlay.join`](relay.md#relayguestjoin) | WebSocket `/v1/overlay?key=` | 単発 | 1000 / - | あり | `browser` (OBS など) |

## lesson: AI の授業

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`lesson.health.read`](lesson.md#lessonhealthread) | `GET /api/health`、`GET /health` (古い口) | 単発 | 1000 / - | なし | `excubitor` |
| [`lesson.prep-sheet.read`](lesson.md#lessonprep-sheetread) | `GET /v1/prep.pptx?plot=` | 単発 | 1000 / - | なし | `browser` |
| [`lesson.tool.pair`](lesson.md#lessontoolpair) | `POST /v1/tool/pair` | 単発 | 1000 / - | あり | `ergo` |
| [`lesson.tool-state.read`](lesson.md#lessontool-stateread) | `GET /v1/tool/state` | 単発 | 1000 / - | なし | `ergo` |
| [`lesson.tool-progress.write`](lesson.md#lessontool-progresswrite) | `POST /v1/tool/progress` | 単発 | 1000 / - | あり | `ergo` |
| [`lesson.class.join`](lesson.md#lessonclassjoin) | WebSocket `/v1/join?code=&name=[&resume=]` | 単発 | 1000 / - | あり | `browser` |
| [`lesson.console.operate`](lesson.md#lessonconsoleoperate) | WebSocket `/v1/console?token=` (操作卓だけ) | 単発 | 1000 / - | あり | `browser` |

## CLI と起動リンク

| 名前 | 口 | 答え方 | 中身 | 使う相手 |
|---|---|---|---|---|
| `odeum-unityctl` | `health`、`status`、`compile [--wait]`、`errors`、`log`、`play`、`stop`、`scene`、`hierarchy`、`capture` | 上の Unity の口に従う | runner を通さず、Unity の橋を直接呼ぶ | `cli` |
| `odeum-lesson` | `timeline`、`prep-sheet`、`courses` | 単発 | 手元のファイルだけを読み書きする ([授業](../feature/ai-lesson.md)) | `cli` |
| 発表の起動リンク | `odeum://present…` | 単発 | [発表](../feature/live-presenter.md)に定める | `glab` |
| 番組の起動リンク | `odeum://produce?relay=&ticket=` | 単発 | [番組](../feature/program-production.md)に定める | `glab` |

Unity の橋 (Unity の中で動く HTTP、17778) の契約は `custos/spec/feature/unity-bridge.md` が正本で、ここには写さない。
静的なページ (`/`、`/join`、`/overlay`、`/lesson`、`/console`、`/web/*`) は API として扱わない。
