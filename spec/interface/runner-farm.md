---
title: runner の端末の貸し出しの API
type: interface
service: odeum
domain: remote-runner
status: draft
---

# runner の端末の貸し出しの API

持っている実機を、一人ずつ借りて使うための口である。要求の例、貸し出しの状態の移り方、復旧は
[端末の貸し出し](../../custos/spec/feature/device-farm.md) が正本で、ここでは口ごとの契約だけを書く。設定したときだけ開き、
無ければ 404 になる。共通の決まりは [runner の共通の決まり](runner-apps.md#runner-の共通の決まり)に従う。

| 状態 | `error` | 再試行 |
|---|---|---|
| 400 | `invalid_body`、`report_must_include_exact_host_inventory` | 不可 |
| 401 | `unauthorized`、`unauthorized_host` | 不可 |
| 403 | `lease_owner_mismatch`、`owner_required` | 不可 |
| 404 | `unknown_device`、`unknown_host` | 不可 |
| 409 | `device_unavailable`、`stale_lease` | 一覧を読み直してから |
| 503 | `farm_store_locked` | 可 |
| 503 | `farm_storage_unavailable` | 不可。記録のファイルを確かめる |

貸し出しは、人かチェーンが一定の時間だけ持つ印で、それぞれの口は記録を一度書くだけである。長い仕事ではないので、どれも単発とする。
借りて使って返すまでの全体は [`app.session.run`](runner-apps.md#appsessionrun) が持つ。

登録したアプリを借りた端末で動かすときの決まりは [操作権と端末の確かめ](runner-apps.md#操作権と端末の確かめ) にある。

現物との差 (2026-12-25): WebSocket の入力は、貸し出しを見ずに端末へ届く。期限が切れても、動いているアプリは自動では止まらない。

## farm.device.list

`GET /api/farm/devices` → 200。端末ごとの種類、型、OS、印、つないだ PC、空き (`offline`、`cleanup`、`available`、`leased`)、最後に見えた
時刻、今の貸し出し。証明は Cernere の利用者。副作用は無い。`waitMs` は 1000。使う相手は `browser` と `cli`。

| 入力・状況 | 期待結果 |
|---|---|
| 報告が途絶えた PC の端末 | `offline` |
| 返した直後 | `cleanup`。片付けの報告が来るまで借りられない |

## farm.lease.create

`POST /api/farm/devices/:id/lease` `{ ttlSec:整数 }` (10〜1800) → 201。端末と `leaseId`、期限を返す。借りた人は証明から決め、要求では
受けない。副作用は貸し出しの記録。`waitMs` は 1000。

| 入力・状況 | 期待結果 |
|---|---|
| 空いている端末 | 201 |
| 二人が同時に借りる | 一人だけ 201、もう一人は 409 |
| `ttlSec` が 9 | 400 |

## farm.lease.renew

`POST /api/farm/devices/:id/lease/renew` `{ leaseId, ttlSec }` → 200。借りた本人が、期限の前にだけ延ばせる。副作用は記録。`waitMs` は 1000。

| 入力・状況 | 期待結果 |
|---|---|
| 期限の前 | 200。新しい期限 |
| 期限の後 | 409 `stale_lease`。借り直す |
| ほかの人 | 403 |

## farm.lease.release

`POST /api/farm/devices/:id/lease/release` `{ leaseId }` → 200。端末は `cleanup` になる。副作用は記録。`waitMs` は 1000。

| 入力・状況 | 期待結果 |
|---|---|
| 借りた本人 | 200。空きは `cleanup` |
| もう返した `leaseId` | 409 `stale_lease` |

## farm.host.report

`POST /api/farm/hosts/:hostId/report` `{ devices:{ id, connected, readyGeneration? }[] }` → 200。端末をつないだ PC が、持っている全部の端末を
報告する。証明は PC ごとの資格で、利用者の証明では呼べない。`readyGeneration` は、片付けが済んだ世代を示す。副作用は記録。
`waitMs` は 1000。

| 入力・状況 | 期待結果 |
|---|---|
| 登録どおりの全部 | 200。端末の今の世代 |
| 一つ足りない | 400 `report_must_include_exact_host_inventory` |
| 古い世代の `readyGeneration` | 200。`cleanup` のまま |
| ほかの PC の資格 | 401 |
