---
title: 授業の API
type: interface
service: odeum
domain: ai-lesson
status: draft
---

# 授業の API

AI の授業の、生徒の側 (4410) と操作卓 (127.0.0.1 の 4411) の口である。授業の進み方、道具との連携、操作卓の保護は
[AI の授業](../feature/ai-lesson.md) が正本で、ここには写さない。

## 授業の共通の決まり

| 項目 | 生徒の側 | 操作卓 |
|---|---|---|
| 認証 | 参加コード、道具のトークン | 起動ごとのトークン。転送された要求は断る |
| `Host`、`Origin` | 許した名前だけ | loopback の名前と同じ origin だけ |
| ヘッダー | 16 KiB | 16 KiB |
| HTTP の本文 | 4 KiB、値 64 個、入れ子 4 段 | 受けない |
| WebSocket の 1 通 | 16 KiB、値 1024 個、入れ子 8 段 | 同じ |
| 量 | 1 秒に 120 通。超えたら閉じる | 同じ |
| 送信待ち | 256 KiB か 256 通 | 512 KiB か 256 通 |

| 状態 | `error` | 再試行 |
|---|---|---|
| 400 | `invalid_request` など、下に無いもの | 不可 |
| 401 | `tool_unlinked` | つなぎ直してから |
| 403 | `forbidden_role`、`ejected`、`web_access_denied` | 不可 |
| 404 | `class_not_found`、`unknown_plot`、`link_not_found` | 不可 |
| 409 | `not_assigned` | 課題が出てから |
| 429 | `rate_limited` | 1 分空けて |

どの口も、授業の今の状態を読み書きするだけで 1 秒以内に終わる。授業そのものは、操作卓の指示で進む長い状態で、頼んだ人が終わりを
待つ仕事ではないので、チェーンにはしない。

## lesson.health.read

`GET /api/health` → 200 `{ ok:true, service:"odeum-lesson", version }`。両方の待ち受けにある。認証なし、副作用なし、`waitMs` は 1000。
`GET /health` は同じ答えを返す古い口で、起動の定義が見ている間は残す。

| 入力・状況 | 期待結果 |
|---|---|
| 動いている | 200 |

## lesson.prep-sheet.read

`GET /v1/prep.pptx?plot=<id>` → 200 で PowerPoint のファイル。副作用は無い。`waitMs` は 1000。使う相手は `browser`。知らない `plot` は
404 `unknown_plot`。

| 入力・状況 | 期待結果 |
|---|---|
| ある `plot` | 200。ファイル |
| 無い `plot` | 404 |

## lesson.tool.pair

| 項目 | 内容 |
|---|---|
| 目的 | 生徒や実演者の PC の道具を、接続コードで授業につなぐ |
| 口 | `POST /v1/tool/pair` |
| 認証と認可 | 10 文字の接続コード。120 秒、一度だけ |
| 副作用 | トークンを作る。1 人 2 台までで、3 台目は最も古いものと入れ替わる |
| 使う相手 | `ergo` |
| `waitMs` | 1000 |

要求は `{ link:文字列, tool?:文字列 }`。応答は `{ token, role:"student"|"presenter", class:{ title }, poll_ms:2000 }`。トークンは保存もログにも書かない。

| 入力・状況 | 期待結果 |
|---|---|
| 正しいコード | 200。生徒のページに、つながった知らせ |
| 使い終わったコード | 404 `link_not_found` |
| 1 分に 31 回目の間違い | 429 |

## lesson.tool-state.read

`GET /v1/tool/state` (`Authorization: Bearer <トークン>`) → 200 `{ role, class, features, assignment, demo }`。道具が `poll_ms` ごとに読む。
副作用は無い。`waitMs` は 1000。使う相手は `ergo`。項目は [道具との連携](../feature/ai-lesson.md)。

2 秒ごとの問い合わせは、道具が HTTP しか持たなくてよいという決まりによるもので、チェーンの問い合わせとは別である。

| 入力・状況 | 期待結果 |
|---|---|
| つないだ道具 | 200。出ている課題 |
| 授業が閉じた後 | 401 `tool_unlinked` |

## lesson.tool-progress.write

| 項目 | 内容 |
|---|---|
| 目的 | 道具が、課題の手順を済んだ、または試した結果を知らせる |
| 口 | `POST /v1/tool/progress` |
| 認証と認可 | 生徒の道具のトークンだけ。実演者は 403 |
| 副作用 | 進み具合。続けて失敗すると、操作卓に知らせる |
| 使う相手 | `ergo` |
| `waitMs` | 1000 |

要求は、`{ assignment_id, step, done:true }`、`{ status:"passed"|"failed", assignment_id, step }`、`{ status, test }` のどれか。
応答は `{ ok:true }`。

| 入力・状況 | 期待結果 |
|---|---|
| 出ている課題の手順 | 200。ページにチェックが付く |
| `done:false` | 400。付けたチェックは外さない |
| 課題が出ていない | 409 `not_assigned` |
| 同じ知らせを二度 | どちらも 200。進み具合は同じ |

## lesson.class.join

| 項目 | 内容 |
|---|---|
| 目的 | 生徒が授業に入り、話を聞き、答え、質問する |
| 口 | WebSocket `/v1/join?code=&name=[&resume=]` |
| 認証と認可 | 参加コード。間違いは全体で 1 分 30 回まで |
| 副作用 | 出席、答え、質問、進み具合 |
| 使う相手 | `browser` |
| `waitMs` | 1000 |

- 生徒から: `voice.level`、`voice.enroll`、`utterance`、`progress`、`help`、`answer`、`question`、`question.vote`、
  `question.unresolved`、`push.respond`、`activity.stuck`、`tool.link`、`tool.unlink`。
- 授業から: `welcome`、`section`、`slide`、`narration`、`demo`、`activity.*`、`assignment*`、`question.*`、`reply`、`hint`、
  `push.*`、`attention`、`tool.*`、`lesson.end` など。項目は [授業の API の節](../feature/ai-lesson.md) が指す所が正本である。

参加を断る理由は、開いた後の `error` で返す (`class_not_found`、`rate_limited`、`invalid_name`、`entry_locked`、`ejected`、`capacity`)。
`resume` を付けると、切れる前の自分として入り直す。

| 入力・状況 | 期待結果 |
|---|---|
| 正しいコードと名前 | `welcome` と今の場面 |
| 切れた後に `resume` で入る | 答えと進み具合が残っている |
| 入室を止めている間 | `entry_locked` |
| 1 秒に 121 通 | 閉じる |

## lesson.console.operate

| 項目 | 内容 |
|---|---|
| 目的 | 先生が授業を開き、進め、生徒に対応する |
| 口 | WebSocket `/v1/console?token=` (127.0.0.1 の操作卓だけ) |
| 認証と認可 | その PC を直接使う人。トークンが無ければ 401 `console_token_required`、ほかの経路は 403 `console_denied` |
| 副作用 | 授業の状態 |
| 使う相手 | `browser` (操作卓のページ) |
| `waitMs` | 1000 |

- 操作: `catalog`、`class.*` (`open`、`select`、`close`)、`lesson.*` (`start`、`pause`、`resume`、`skip`、`seek`)、`activity.*`、
  `assignment.*`、`questions.*`、`reports.*`、`student.*`、`push.config`、`entry.lock`、`tool.link`、`voice.diarized`、`progress.report`。
- 授業から: `console.welcome`、`snapshot`、`catalog`、`class.closed`、`conduct*`、`question.*`、`report.status` など。

| 入力・状況 | 期待結果 |
|---|---|
| トークンあり | `console.welcome` と `catalog` |
| 転送のヘッダーが付いた要求 | 403 |
| 9 件目の授業を開く | `capacity`。開いている授業は変わらない |
