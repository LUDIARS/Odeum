---
title: relay の API
type: interface
service: odeum
domain: live-relay
status: draft
---

# relay の API

生配信の映像と反応を、発表者、番組、視聴者の間で中継する。チケットの中身、集計、映像の受け渡しの決まりは
[中継](../feature/live-relay.md)、参加コードと overlay は [番組の overlay と参加](../feature/program-overlay-guest-join.md) が正本で、
ここには写さない。

## relay の共通の決まり

| 項目 | 値 |
|---|---|
| 待ち受け | 4400。既定は loopback |
| `Host`、`Origin` | 許した名前だけ。違えば 403 `web_access_denied` |
| 大きさ | ヘッダー 16 KiB、WebSocket の 1 通 16 KiB。HTTP の本文は受けない |
| 時間 | 要求 10 秒、使っていない接続 60 秒 |
| 量 | 1 接続 1 秒に 120 通。超えたら閉じる。送信待ちは 256 KiB か 256 通まで |
| 同時の数 | 配信 32、配信ごとの視聴者 300 (設定で変わる) |
| 版 | 項目と `type` の追加は互換。知らない `type` を送ると `unknown_type` |

| 状態 | `error` | 再試行 |
|---|---|---|
| 400 | `invalid_request`、`upgrade_required` | 不可 |
| 401 | `invalid_ticket`、`replayed_ticket` | 新しいチケットで |
| 403 | `web_access_denied`、`forbidden` | 不可 |
| 404 | `not_found`、`session_not_live` | 配信が始まってから |
| 405 | `method_not_allowed` | 不可 |
| 429 | `rate_limited` | 時間を空けて |
| 503 | `capacity` | 時間を空けて |

現物との差 (2026-12-25、fe1b9e1): 使用済みチケットの控えがいっぱいのときの `capacity` を 401 で返す。呼び出し側は資格の誤りと取り違える。

配信はどの口も、つないだ後に流れ続ける知らせで、終わりを待つ仕事ではない。そのためチェーンにはしない。

## relay.health.read

`GET /api/health` → 200 `{ ok:true, service:"odeum-relay", version }`。認証なし。副作用は無い。`waitMs` は 1000。
`GET /health` は同じ答えを返す古い口で、Excubitor の起動定義が見ている間は残す。

| 入力・状況 | 期待結果 |
|---|---|
| 動いている | 200 |
| 古い口 | 同じ答え |

## relay.session.list

| 項目 | 内容 |
|---|---|
| 目的 | GLab が、今の配信と人数を読む |
| 口 | `GET /v1/sessions` |
| 認証と認可 | `Authorization: Bearer <チケット>`。役割が `service` のもの |
| 副作用 | チケットを使用済みにする |
| 使う相手 | `glab` |
| `waitMs` | 1000 |

応答は `{ sid, presenter_connected, viewer_count, started_at, program_connected, slots }[]`。`started_at` は epoch ミリ秒。

| 入力・状況 | 期待結果 |
|---|---|
| `service` のチケット | 200。配信が無ければ空の配列 |
| `viewer` のチケット | 403 |
| 同じチケットをもう一度 | 401 `replayed_ticket` |

## relay.session.join

| 項目 | 内容 |
|---|---|
| 目的 | 発表者、番組、視聴者として配信に入る |
| 口 | WebSocket `/v1/ws?ticket=<チケット>` |
| 認証と認可 | チケット (EdDSA の署名、期限 300 秒まで、一度だけ)。役割ごとに送れる `type` が決まる |
| 副作用 | 配信の部屋、反応の集計 |
| 使う相手 | `odeum-presenter`、`odeum-program`、GLab の視聴ページ (`browser`) |
| `waitMs` | 1000。`welcome` か、参加を断る `error` が届くまで |

| 向き | `type` |
|---|---|
| 両方 | `sdp`、`candidate` |
| 参加者から | `good`、`stamp`、`comment`、`poll.open`、`poll.close`、`poll.answer`、`telop`、`submission`、`reaction.ready` |
| relay から | `welcome`、`presence`、`tally`、`reaction.burst`、`poll.open`、`poll.closed`、`track.closed`、`error` と、配り直す `stamp`、`comment`、`telop`、`submission` |

参加のときの `error` は接続を閉じ、参加した後の `error` は接続を続ける。

| WebSocket の `error` | いつ | 再試行 |
|---|---|---|
| `producer_exists`、`presenter_exists`、`slot_unavailable`、`invite_conflict`、`capacity`、`session_not_live` | 参加のとき | 空いてから、新しいチケットで |
| `rate_limited`、`poll_active`、`poll_not_open`、`invalid_answer`、`reaction_unavailable`、`capacity` | 参加した後 | 状態が変わってから |
| `forbidden`、`unknown_type`、`invalid_message`、`invalid_sdp`、`session_closed` | 参加した後 | 不可 |

16 KiB を超える 1 通と、量の決まりを超えたときは、`error` を送らずに閉じる。

| 入力・状況 | 期待結果 |
|---|---|
| 発表者のチケット | `welcome` に `slot`、続けて `presence` |
| 期限の切れたチケット | 401。WebSocket は開かない |
| 視聴者が `poll.open` を送る | `forbidden`。接続は続く |
| 1 秒に 121 通 | 閉じる。ほかの参加者は続く |
| 送信者が全員いなくなる | 視聴者も切れる |

## relay.guest.join

| 項目 | 内容 |
|---|---|
| 目的 | チケットを持たない人がコードで参加する (`relay.guest.join`)。番組の overlay が鍵で受け取る (`relay.overlay.join`) |
| 口 | WebSocket `/v1/guest?code=&name=`、`/v1/overlay?key=` |
| 認証と認可 | コードか鍵。違いは、開いた後の `error` で返す。間違いは relay 全体で 1 分 30 回まで |
| 副作用 | 参加者の数と反応 (guest)。overlay は送れない |
| 使う相手 | `browser` |
| `waitMs` | 1000 |

`name` は 1〜32 文字。guest は映像を受けず、反応の量の決まりは視聴者と同じ。overlay は部屋に 4 接続まで。

| 入力・状況 | 期待結果 |
|---|---|
| 正しいコード | `welcome` |
| 配信が始まる前 | `session_not_live`。ページは 1 秒から 30 秒まで空けてつなぎ直す |
| 空の名前 | `invalid_name` |
| 31 回目の間違い | `rate_limited` |
| overlay が送る | `forbidden` |
