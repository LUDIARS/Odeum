---
title: runner のアプリ操作の API
type: interface
service: odeum
domain: remote-runner
status: draft
---

# runner のアプリ操作の API

離れた所のブラウザから、登録したアプリをビルドし、動かし、試し、画面と記録を見るための口である。

## runner の共通の決まり

runner の全部の口 ([映像と操作](runner-live.md)、[Unity](runner-unity.md)、[端末の貸し出し](runner-farm.md)) に当てはまる。

| 項目 | 値 |
|---|---|
| 待ち受け | 7676 と 4649。既定は loopback だけ。どちらも同じ口を持ち、操作権も共有する |
| 認証 | 設定による。Cernere の利用者の証明 (`Authorization: Bearer`)、または手元だけで使う無認証。`health` と静的なページは認証なし。端末の貸し出しは必ず本物の Cernere |
| `Host`、`Origin` | 許した名前だけ。違えば 403 `forbidden_host`、`cross_origin_forbidden` |
| 大きさ | ヘッダー 16 KiB (431)、本文 256 KiB (413)、WebSocket の 1 通 64 KiB (1009) |
| 時間 | 要求を受け切るまで 30 秒、使っていない接続は 60 秒 |
| 同時の数 | 接続 512、WebSocket 128 (503 `too_many_sessions`) |
| 版 | 項目の追加は互換。削除と意味の変更は互換でない |

エラーは次の形にそろえる。`error` は英小文字と `_` の決まった語で、人が読む説明は `detail` に入れる。

```json
{ "ok": false, "error": "app_busy", "detail": "a build is already running" }
```

| 状態 | `error` | 再試行 |
|---|---|---|
| 400 | `invalid_json`、`invalid_request` | 不可 |
| 401 | `unauthorized` | 証明を取り直してから |
| 404 | `unknown_app`、`not_found` | 不可 |
| 409 | `app_busy`、`spectating`、`not_configured`、`lease_required` | 状態が変わってから |
| 500 | `start_failed` (登録したコマンドを始められない) | 設定を直してから |
| 502 | `capture_failed`、`media_failed` | 可 |
| 503 | `limit_exceeded`、`too_many_sessions` | 可 |

`detail` は人が読む文で、変わることがある。呼び出し元は `error` で分ける。どの口にも当てはまらない道は、今も 404 の平文を返す。

## runner.health.read

`GET /api/health` → 200 `{ ok:true, status:"ok", service:"odeum-runner", version:文字列, apps:整数 }`。認証なし。`waitMs` は 1000。
外の部品 (ffmpeg、Cernere、Unity) は見ない。副作用は無い。

| 入力・状況 | 期待結果 |
|---|---|
| 起動した後 | 200。`apps` は登録した数 |
| ffmpeg が無い | 200。死活には響かない |

## runner.encoder.read

`GET /api/video/encoder` → 200 `{ encoder:文字列, forced:真偽 }`。使う映像の符号化の方式と、設定で固定しているかを返す。副作用は無い。

起動のときに調べた結果を返すので、`waitMs` は 1000。認証は、ほかの口と同じ。起動の直後で調べている途中なら、終わるまで待つ
(方式ごとに最長 8 秒)。

| 入力・状況 | 期待結果 |
|---|---|
| 調べ終わった後 | 200。1 秒以内 |
| 環境変数で固定 | `forced` は `true` |

## app.read

| 項目 | 内容 |
|---|---|
| 目的 | 登録したアプリと、その今の状態を読む |
| 口 | `GET /api/apps` (`app.list`)、`GET /api/apps/:id` (`app.read`)、`GET /api/apps/:id/status` (`app.status.read`) |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |

- `app.list` は `{ apps:{ config, status }[] }`、`app.read` は `{ config, status }`、`app.status.read` は `status` だけを返す。
- `config` は画面に要る物だけ (`id`、`name`、`description`、`target`、`hasBuild`、`hasTest`、`hasUnityBridge`、`hasVideo`、`hasAudio`、
  `capture`、`input`、`playLog`)。コマンドの文、フォルダ、環境変数は返さない。
- `status.lifecycle` は `idle`、`building`、`built`、`running`、`stopped`、`crashed`、`killed`、`testing`。知らない語は「不明」として扱う。
  ビルド、実行、テストは同時に動けるので、動いている物のうち、実行、テスト、ビルドの順で先の一つを示す。`pid` も同じ物の番号。
- `status.ops` は `{ build, run, test }`。それぞれ最後の 1 回の結果で、まだ一度も始めていなければ `null`。runner を起動し直すと消える。

| `ops` の項目 | 型 | 中身 |
|---|---|---|
| `id` | Id | 始めたときに返した `buildId`、`runId`、`testId` |
| `state` | 文字列 | `running`、`succeeded` (終了コード 0)、`failed`、`cancelled` (止めた)、`timed_out` (上限の時間を過ぎた) |
| `exitCode` | 整数、`null` | 終わるまでと、信号で終わったときは `null` |
| `signal` | 文字列、`null` | 信号で終わったときの名前 (POSIX) |
| `startedAt`、`finishedAt` | 時刻 (ミリ秒) | `finishedAt` は終わるまで `null` |

`lastExitCode`、`lastBuildId`、`lastRunId`、`lastTestId` は、今のページのために残す。合否は `ops` で見る。

| 入力・状況 | 期待結果 |
|---|---|
| 登録したアプリ | 200。`config` にコマンドの文が無い |
| 合格したテストと不合格のテスト | `ops.test.state` が `succeeded` と `failed` に分かれる |
| 実行中にビルドやテストが終わる | `lifecycle` は `running` のまま。結果は `ops` に入る |
| ビルドが時間切れで止められる | `lifecycle` は `idle`。`ops.build.state` は `timed_out` |
| 知らない `id` | 404 |

## app.session.run

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 一つの頼みで、アプリをビルドし、動かし、画面と状態を確かめ、試して片付ける |
| 口 | チェーン (運び方は未確定)。今は `POST /api/apps/:id/build`、`/run`、`/test` の三つ |
| 版 | 1。単位の `name` と `result` の意味の変更は互換でない |
| 認証と認可 | runner の共通の決まり。操作権をほかの人が持っている間は断る |
| 副作用 | プロセス、作業フォルダのビルドの成果物、操作の記録 |
| 使う相手 | `browser`、これから使うサービス |
| `waitMs` | 1000 |
| `timeoutMs` | 3720000 (62 分)。ビルドとテストの上限 30 分ずつに、準備と片付けの 2 分を足した |
| `retainMs` | 3600000 |
| `durable` | `true`。runner が落ちたら、終わっていない段を `interrupted` で終える |
| `cancel` | `cooperative`。動いている段のプロセスの木を止める |
| 同時に進める数 | アプリに 1。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `appId` | 文字列 | 必須 | 登録したアプリ |
| `steps` | 文字列の配列 | 必須 | `build`、`run`、`test` から 1 つ以上 |
| `keepRunning` | 真偽 | 任意 (`run` が最後なら `true`、ほかは `false`) | 終わった後もアプリを動かしたままにするか |
| `deviceId` | 文字列 | 任意 | 端末で動かすとき |
| `leaseId` | Id | 任意 | もう借りている端末。省くと借りる |

今の三つの口は、`steps` が一つだけの頼みに当たる。

### チェーンの形

```text
app-session
├─ lease                          操作権を取る。端末なら借りる
├─ session        after lease     借りている間の全体
│  ├─ build                       ビルドのコマンド
│  ├─ run         after build     アプリを起動する
│  ├─ ready       after run       画面か、アプリの中の橋が答えるまで待つ
│  ├─ observe     after ready     今の様子を集める
│  │  ├─ screenshot               画面を 1 枚
│  │  ├─ state                    アプリの状態
│  │  └─ playlog                  操作の記録の場所
│  └─ test        after ready     テストのコマンド
└─ release        after session   止めて、操作権と端末を返す (必ず行う)
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `lease` | - | 必須 | `leaseId:Id, until:時刻` | `in-use` (再試行可)、`device-unavailable` (再試行可) | 自分 | 0.1 秒、上限 5 秒 |
| `session` | `lease` | 任意 | `outcome:文字列` | `child-failed` | 自分 | 子の合計 |
| `session` の `build` | - | 必須 | `buildId:Id, exitCode:整数` | `build-failed` (再試行不可。`detail` に終了コード)、`not-configured` (再試行不可) | 登録したコマンド (子プロセス) | 数分、上限 30 分 |
| `session` の `run` | `build` | 必須 | `runId:Id, pid:整数` | `spawn-failed` (再試行不可) | 登録したコマンド (子プロセス) | 1 秒、上限 10 秒 |
| `session` の `ready` | `run` | 必須 | `by:文字列` (`window` か `bridge`) | `exited` (再試行不可。終了コード)、`ready-timeout` (再試行不可) | 自分 | 5 秒、上限 60 秒 |
| `session` の `observe` | `ready` | 任意 | なし (子の結果を見る) | `child-failed` | 自分 | 2 秒、上限 15 秒 |
| `observe` の `screenshot` | - | 任意 | `imageRef:文字列, bytes:整数` | `capture-failed` (再試行可) | 自分 | 1 秒、上限 8 秒 |
| `observe` の `state` | - | 任意 | `state:オブジェクト` (64 KiB まで) | `bridge-down` (再試行可) | アプリの中の橋 | 0.2 秒、上限 2 秒 |
| `observe` の `playlog` | - | 任意 | `run:文字列` | `not-configured` (再試行不可) | 自分 | 0.1 秒、上限 1 秒 |
| `session` の `test` | `ready` | 必須 | `testId:Id, exitCode:整数, passed:真偽` | `test-failed` (再試行不可。終了コード)、`not-configured` (再試行不可) | 登録したコマンド (子プロセス) | 数分、上限 30 分 |
| `release` | `session` | 任意 | `stopped:真偽` | `stop-failed` (再試行可) | 自分 | 1 秒、上限 30 秒 |

- 深さは 4。単位の数は 12 以下。`steps` に無い段は木に入れず、`after` はその前にある段へつなぐ。`run` が無いテストは
  `ready` を待たない。
- `observe` と `test` は並列に進む。`observe` の一部が失敗しても、テストは止めない。
- `session` は失敗しても `release` へ進むよう任意とする。根の結果は `session` の `outcome` で決め、失敗していれば根も `failed` にする。
- 標準出力の行は単位の結果に入れない。量が決まらないためで、WebSocket の `log` で流し、`opId` で見分ける。
- `imageRef` は、[`app.screenshot.read`](#appscreenshotread) と同じ画像を取り出す参照である。画像そのものは入れない。

### 応答とエラー

成功の `data` は `outcome`、`buildId`、`runId`、`testId`、`passed` のうち、頼んだ段の分。`pending` の間は `data` を入れない。

| `code` | `retryable` | 条件 | 復旧 |
|---|---|---|---|
| `CHAIN_INVALID_ARGUMENT` | 0 | 知らない `appId`、空の `steps` | 要求を直す |
| `ODEUM_STEP_NOT_CONFIGURED` | 0 | 登録に無いコマンドの段を頼んだ | 登録を直す |
| `CHAIN_BUSY` | 1 | 同じアプリを、ほかの頼みが使っている | 終わりを待つ |

根の失敗の `error.kind` は `child-failed`。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| `steps:["run"]` で 1 秒以内に使える | `succeeded`。アプリは動いたまま |
| ビルドに 5 分かかる | 1 秒で `pending`。段ごとに push が届き、最後に `succeeded` |
| ビルドが失敗する | `build` は `failed` と終了コード。後の段は `skipped`。`release` は動き、操作権が戻る |
| テストが不合格 | `test` は `failed` (`test-failed`)。根も `failed` |
| 画面を撮れないが、テストは合格 | 根は `succeeded`。`observe` の失敗が見える |
| 途中で取り消す | プロセスが止まってから `cancelled`。`release` は終わっている |
| 期限を過ぎる | 動いていた段は `timed_out`。プロセスは残らない |
| runner が落ちる | 起動し直した後、終わっていない段は `interrupted` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 三つの `POST`。始めた時点で 200 `{ ok, buildId }`、`{ ok, runId, pid }`、`{ ok, testId }` を返し、終わりは WebSocket の `exit` と `status` で知らせる。始められなければ 409 `{ ok:false, error }` |
| 今の相手 | `browser` (runner のページ) |
| 変わること | 合格と不合格、どの頼みの終わりかが分かる。ビルドとテストも取り消せる |
| 並べて動かす間 | ページが新しい口へ移るまで、今の三つと WebSocket の知らせを残す |

**現物との差 (2026-12-25)**

- ビルドとテストは、[`app.operation.cancel`](#appoperationcancel) で取り消せる。上限の時間は、登録に `timeoutSec` が無ければ 30 分。
  `0` と書くと上限なし。アプリの実行には既定の上限が無い。

### 操作権と端末の確かめ

`build`、`run`、`test`、取り消し、[`kill`](#appprocessstop) は、アプリを変える前に次を確かめる。

- ほかの接続が操作権を持っていれば、409 `spectating`。自分の接続の番号 (`welcome` の `clientId`) を `x-custos-client` に付ける。
  誰も操作していなければ、付けなくても通る。
- 貸し出しを開いた runner で、`capture.androidSerial` が登録した端末のアプリは、`run` と `test` に `{ leaseId }` が要る。無ければ 409
  `lease_required`、ほかの人の貸し出しなら 403 `lease_owner_mismatch`、期限切れなら 409 `stale_lease`。
- その端末で動く物を止める口は `leaseId` が要らない。ほかの人が借りている間だけ、409 `device_unavailable` で断る。

## app.process.stop

`POST /api/apps/:id/kill` → 200 `{ ok:真偽 }`。動いているアプリのプロセスの木を止める。動いていなければ `ok:false`。`waitMs` は 3000 で、
止まったのを確かめるまで待つ。副作用はアプリの停止。使う相手は `browser`。

現物との差: 止める合図を出した時点で `true` を返す。

| 入力・状況 | 期待結果 |
|---|---|
| 動いている | 200 `ok:true`。状態は `killed` |
| 動いていない | 200 `ok:false` |
| 知らない `id` | 404 |

## app.operation.cancel

`POST /api/apps/:id/build/cancel` と `/test/cancel` `{ opId? }` → 200 `{ ok:真偽 }`。動いているビルドかテストの、プロセスの木を止める。
`opId` は始めたときの `buildId` か `testId`。付けると、その頼みがもう終わっていれば何も止めない。副作用はビルドかテストの停止だけで、
動いているアプリは止めない。止める合図を出した時点で返し、終わりは `status` の `ops` と WebSocket の `exit` で分かる。`waitMs` は 1000。
使う相手は `browser`。ページの Kill は、アプリ、テスト、ビルドの順で、動いている物を一つ止める。

| 入力・状況 | 期待結果 |
|---|---|
| 動いているビルド | 200 `ok:true`。終わると `ops.build.state` は `cancelled`、`lifecycle` は `built` にならない |
| 動いていない、`opId` が前の頼みの物 | 200 `ok:false` |
| `opId` が文字列でない | 400 `invalid_request` |
| 知らない `id` | 404 `unknown_app` |

## app.screenshot.read

| 項目 | 内容 |
|---|---|
| 目的 | アプリの今の画面を 1 枚取り出す |
| 口 | `POST /api/apps/:id/screenshot` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 8000。画面を撮る子プロセスを 1 回待つ上限で、画像を 1 枚返すだけなので単発とする |

成功は 200 で PNG (`image/png`) の本体。撮る設定が無ければ 409 `not_configured`、撮れなければ 502 `capture_failed`。

| 入力・状況 | 期待結果 |
|---|---|
| 動いているアプリ | 200。PNG |
| 撮る設定が無い | 409 `not_configured` |
| 画面が出ていない | 8 秒以内に 502 |

## settings.stream.write

`GET /api/settings/stream` (`settings.stream.read`) と `PUT /api/settings/stream` は、どちらも 200
`{ ok:true, prefs:{ intervalSec, maxWidth } }` を返す。画面の送り方の設定で、全部の利用者に効く。`waitMs` は 1000。
使う相手は `browser`。

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `intervalSec` | 数値、`null` | 任意 | 0〜60。`null` はアプリの設定に従う |
| `maxWidth` | 整数、`null` | 任意 | 0〜7680。`null` は縮めない |

省いた項目は変えない。範囲の外と壊れた JSON は 400。

| 入力・状況 | 期待結果 |
|---|---|
| `{"intervalSec":2}` | 200。`maxWidth` はそのまま |
| `{"intervalSec":61}` | 400。何も変わらない |

## playlog.read

| 項目 | 内容 |
|---|---|
| 目的 | 人の操作の記録を、一覧 (`playlog.list`) と 1 回分で取り出す |
| 口 | `GET /api/playlogs?appId=`、`GET /api/playlogs/:appId/:run` |
| 副作用 | なし |
| 使う相手 | `browser`、`cli` (Commentarii へ取り込む人) |
| `waitMs` | 一覧は 1000、本体は 3000 (大きなファイルを読むため) |

一覧は `{ logs:{ appId, run, bytes, updatedAt }[] }` で新しい順。本体は 1 行 1 イベントの JSON (`application/x-ndjson`) で、列は
[操作の記録](../../custos/spec/feature/remote-play-and-play-log.md) が正本である。64 MiB を超える本体は 404 になる。利用者の識別子は、戻せない形にしてある。

| 入力・状況 | 期待結果 |
|---|---|
| 記録のあるアプリ | 新しい順の一覧 |
| `run` に `..` を入れる | 404。フォルダの外を読まない |
| 記録の途中 | 書き終えた行まで |
