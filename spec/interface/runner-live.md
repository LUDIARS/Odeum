---
title: runner の映像と操作の API
type: interface
service: odeum
domain: remote-runner
status: draft
---

# runner の映像と操作の API

共通の決まり (認証、大きさ、エラーの形) は [runner の共通の決まり](runner-apps.md#runner-の共通の決まり)に従う。
使う相手は、書いていない限り runner のページ (`browser`) である。

## live.connection.open

| 項目 | 内容 |
|---|---|
| 目的 | 状態、出力の行、画面、感想を受け、入力を送る接続を開く |
| 口 | WebSocket `/ws`。証明は `Authorization: Bearer` か `?token=` (ブラウザは WebSocket にヘッダーを付けられないため) |
| 副作用 | なし |
| `waitMs` | 1000 |

開くと `welcome` `{ clientId }` が届く。REST の要求に `x-custos-client: <clientId>` を付けると、操作権を持つ接続と結び付く。

runner から届く知らせ:

| `type` | 項目 | いつ |
|---|---|---|
| `welcome` | `clientId` | 開いた直後 |
| `hello` | `appId, status` | 購読した直後 |
| `status` | `appId, status` | 状態が変わった |
| `log` | `appId, kind, opId, stream, text, ts` | ビルド、実行、テストの出力が 1 行出た |
| `exit` | `appId, kind, opId, exitCode, signal, ts` | プロセスが終わった |
| `screenshot` | `appId, ts, png_b64, mime, bytes` | 画面を送る設定のとき |
| `control` | `appId, role` (`player`、`spectator`、`free`) | 操作権が変わった |
| `comment` | `appId, text, ts` | 感想が届いた |
| `audience-event`、`audience-history` | `appId`、反応 | 観客の反応 |
| `error` | `message` | 送った 1 通を断った。接続は続く |

| 閉じる番号 | 理由 |
|---|---|
| 4401 | 証明が無いか、確かめられない |
| 1008 | 1 秒に 240 通を超えた、または受け取りが遅く送信待ちが 64 MiB を超えた |
| 1009 | 1 通が 64 KiB を超えた |

画面だけは、送信待ちが 8 MiB を超えると捨てる。つなぎ直したら、購読からやり直す。切れている間の `log` は届かない。

`opId` は、始めたときに返した `buildId`、`runId`、`testId` のどれか (`kind` で決まる)。`exit` は、始めた要求の応答より先に届くことがある。

現物との差: `error` の `message` は決まった語ではない。

| 入力・状況 | 期待結果 |
|---|---|
| 正しい証明 | `welcome` |
| 証明なし (Cernere で確かめる設定) | 4401 |
| 読まない接続 | 1008 で閉じる。ほかの接続は遅れない |

## live.app.subscribe

`subscribe` `{ appId }` で `audience-history`、`hello`、`control` が届き、以後の知らせを受ける。`unsubscribe` `{ appId }` でやめ、操作権も
手放す。`audience-subscribe` `{ appId }` は、反応だけを受ける。副作用は無い。知らない `appId` は `error`。`waitMs` は 1000。

| 入力・状況 | 期待結果 |
|---|---|
| 登録したアプリ | `hello` に今の状態 |
| 操作している人が `unsubscribe` | ほかの接続に `control` (`free`) |

## live.input.send

| 項目 | 内容 |
|---|---|
| 目的 | キー、押す位置、画面のボタンをアプリへ送る |
| 口 | WebSocket `key`、`click`、`pointer`、`button`、`control` |
| 副作用 | アプリへの入力、操作の記録 |
| `waitMs` | 1000。返事は無い |

| `type` | 項目 |
|---|---|
| `key` | `appId, key:文字列, down:真偽` |
| `click` | `appId, x, y, button` |
| `pointer` | `appId, x, y (0〜1), button (left、right、middle), phase (down、up、move)` |
| `button` | `appId, id` (登録したボタンの名前から作る英数字と `-`)。停止のボタンはここでは受けず、[`app.process.stop`](runner-apps.md#appprocessstop) を使う |
| `control` | `appId, want:真偽` |

最初に入力を送った接続が操作権を持つ。ほかの接続の入力は、断りを返さずに捨てる。役割は `control` で分かる。設定で許していない種類の
入力は送らない。詳しくは [操作権と観戦](../../custos/spec/feature/remote-play-and-play-log.md)。

| 入力・状況 | 期待結果 |
|---|---|
| 誰も操作していない | 入力が届き、`role` は `player` |
| ほかの人が操作している | 何も起きない |
| 範囲の外の `pointer` | `error`。アプリに届かない |
| 知らない `button` | `error` |

## live.comment.send

`comment` `{ appId, text }` は、1〜200 文字、1 秒に 1 件。超えた分は黙って捨てる。`audience-send` `{ appId, kind, text|stamp }` は、文が
1〜280 文字、印が `good`、`bad`、`heart`、`clap`、`party`、`sad`、`laugh` のどれかで、0.75 秒に 1 件。超えると `error`。
どちらも購読しているアプリにだけ送れ、送った人の識別子は配らない。副作用は、表示と操作の記録。`waitMs` は 1000。

| 入力・状況 | 期待結果 |
|---|---|
| 200 文字の感想 | 購読している全員に `comment` |
| 続けて 2 件 | 2 件目は届かない |
| 購読していないアプリ | 届かない |

## rtc.session.create

| 項目 | 内容 |
|---|---|
| 目的 | アプリの映像と音を WebRTC で受ける |
| 口 | `POST /api/apps/:id/rtc/offer` |
| 副作用 | 映像の送り手 (子プロセス) を始める |
| `waitMs` | 6000。通信の経路の候補を集める上限 5 秒を含む。答えは一つなので単発とする |

要求は `{ sdp:文字列 }`。成功は 200 `{ ok:true, sessionId, sdp, type, audioError? }`。音だけ始められなかったときは、映像を続けて
`audioError` に理由を入れる。同時に 32 まで。

| 状態 | `error` | 条件 |
|---|---|---|
| 400 | `invalid_json`、`sdp_required` | 要求の誤り |
| 409 | `not_configured` | 映像の設定が無い |
| 502 | `media_failed` | 送り手を始められない |
| 503 | `limit_exceeded` | 33 本目 |

現物との差: 壊れた JSON は 500 の平文、映像の設定が無いときは 400、上限と送り手の失敗は 500 になる。

| 入力・状況 | 期待結果 |
|---|---|
| 正しい `sdp` | 6 秒以内に答え |
| 33 本目 | 503。今の映像は続く |

## rtc.session.close

`POST /api/apps/:id/rtc/close` `{ sessionId }` → 200 `{ ok:真偽 }`。もう無ければ `ok:false`。最後の受け手が閉じると、映像の送り手を止める。
`waitMs` は 1000。

| 入力・状況 | 期待結果 |
|---|---|
| 開いている `sessionId` | `ok:true` |
| 二度目 | `ok:false` |

## rtc.ice-servers.read

`GET /api/apps/_/rtc/ice-servers` → 200 `{ iceServers:{ urls, username?, credential? }[] }`。外のサービスに一時の資格を 1 回頼むので、
`waitMs` は 10000 とする。取れなければ、固定の一覧だけを返す。`credential` はログに出さない。副作用は無い。

| 入力・状況 | 期待結果 |
|---|---|
| 中継を設定していない | 固定の一覧。1 秒以内 |
| 外のサービスが答えない | 10 秒以内に固定の一覧 |

## rtc.diagnostic.read

`GET /api/apps/_/rtc/diagnostic` → 200 `{ sessions:オブジェクト[] }`。直近の映像の接続の、受けた量と送った量。調べるためのもので、項目は
互換を保証しない。副作用は無い。`waitMs` は 1000。使う相手は `cli`。

| 入力・状況 | 期待結果 |
|---|---|
| 映像を見たことが無い | 空の配列 |
