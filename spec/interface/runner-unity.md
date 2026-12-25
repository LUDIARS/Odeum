---
title: runner の Unity の API
type: interface
service: odeum
domain: unity-bridge
status: draft
---

# runner の Unity の API

runner が、Unity の中で動く橋へ取り次ぐ口である。橋そのものの口と項目は [Unity の橋](../../custos/spec/feature/unity-bridge.md) が正本で、
ここには取り次ぎの決まりだけを書く。共通の決まりは [runner の共通の決まり](runner-apps.md#runner-の共通の決まり)に従う。

| 項目 | 値 |
|---|---|
| 応答 | 200 `{ bridge:"up", data }`。橋が答えないときは 200 `{ ok:false, bridge:"down", error:"bridge_down", detail }`、Unity が答えないときは 503 `{ ok:false, bridge:"busy", error:"bridge_busy", detail }`。橋のほかの失敗は橋の状態のまま `bridge:"up"`、`bridge_error` |
| 橋を待つ上限 | 10 秒 |
| 変える操作 | 操作権を持つ人だけ (`x-custos-client`)。ほかの人が持っていれば 409 `spectating` |

`down` は Unity が動いていないか再読み込みの途中、`busy` は動いているがメインスレッドが答えない状態である。

## unity.editor.read

| 口 | 中身 |
|---|---|
| `GET /api/unity/:appId/health` | 橋の版と生存 |
| `GET …/status` | 再生中か、コンパイル中か |
| `GET …/compile-status` | 直前のコンパイルの結果とエラー |
| `GET …/scene`、`GET …/hierarchy?depth=&root=` | 開いているシーンと、その木。`depth` の既定は 2 |
| `GET …/log?since=&limit=&level=` | ログ。`limit` の既定は 200 |

副作用は無い。`waitMs` は 10000。Unity のメインスレッドを 1 回待つだけなので、単発とする。使う相手は `browser` と `cli`。

| 入力・状況 | 期待結果 |
|---|---|
| Unity が動いている | `bridge` は `up` |
| Unity が閉じている | 10 秒以内に `down` |
| 重い処理の途中 | `busy` |
| 橋の設定が無いアプリ | 409 `not_configured` |

## unity.compile.run

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | スクリプトをコンパイルし、再読み込みの後の結果とエラーまでを受け取る |
| 口 | `POST /api/unity/:appId/compile`、`/refresh`。チェーン (運び方は未確定) |
| 版 | 1 |
| 認証と認可 | runner の共通の決まりと操作権 |
| 副作用 | Unity のアセットとスクリプトの再読み込み。再生中なら止まる |
| 使う相手 | `browser`、`cli` |
| `waitMs` | 1000 |
| `timeoutMs` | 630000。コンパイルと再読み込みの上限 10 分に、前後の確かめを足した |
| `retainMs` | 600000 |
| `durable` | `true` |
| `cancel` | `none`。Unity のコンパイルは止められない |
| 同時に進める数 | アプリに 1。超えたら `CHAIN_BUSY` |

要求は `{ kind:文字列 }` で、`compile` はスクリプトだけ、`refresh` はアセットも読み直す。

### チェーンの形

```text
unity-compile
├─ request                    橋へ頼む
├─ reload   after request     コンパイルと再読み込みが終わり、橋が戻るまで待つ
└─ report   after reload      エラーと警告を読む
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `request` | - | 必須 | `queued:真偽` | `bridge-down`、`busy` (再試行可) | Unity の橋 | 0.1 秒、上限 10 秒 |
| `reload` | `request` | 必須 | `reloaded:真偽` | `reload-timeout` (再試行不可) | 自分 (橋を見に行く) | 10 秒、上限 600 秒 |
| `report` | `reload` | 必須 | `errors:{ file, line, message }[] (100 件まで), warnings:整数` | `compile-failed` (再試行不可。`detail` に最初のエラー)、`bridge-down` (再試行可) | Unity の橋 | 0.2 秒、上限 10 秒 |

深さは 2、単位の数は 4。`reload` の間は橋が答えないのが普通なので、`down` を失敗とみなさない。

### 応答とエラー、受け入れケース

成功の `data` は `warnings` と `reloaded`。操作権が無ければ 409 `spectating`。

| 入力・状況 | 期待結果 |
|---|---|
| 変更が無い `compile` | 1 秒以内に `succeeded`。`reloaded` は `false` |
| 再読み込みに 40 秒かかる | 1 秒で `pending`。戻った後に push で `succeeded` |
| 文法の誤りがある | `report` は `failed` (`compile-failed`)。`errors` に場所 |
| 再読み込みから戻らない | `reload` は 10 分で `failed` (`reload-timeout`) |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 頼んだ時点で `{ bridge:"up", data:{ requested:true } }` (`refresh` は `refreshed:true`)。結果は `compile-status` を繰り返し読む |
| 今の相手 | `browser`。`odeum-unityctl compile --wait` は、橋を直接、最長 10 分問い合わせる |
| 変わること | 結果まで一つの頼みで受け取れる。繰り返しの問い合わせが要らない |
| 並べて動かす間 | `compile-status` は残す。CLI はそのまま使える |

橋が「頼みを受けた (まだ始まっていない)」と `queued` で返したら、今の口の `data` にも `queued` が入る。

## unity.editor.operate

`POST /api/unity/:appId/play`、`/stop` は再生と停止、`/publish-capture` `{ caption?, source? }` は画面を 1 枚保存して知らせる。
`source` の既定は `gameview`。どれも操作権が要る。副作用は Unity の状態。`waitMs` は 10000 で、再生の切り替わりは待たず、
`status` で確かめる。使う相手は `browser` と `cli`。

| 入力・状況 | 期待結果 |
|---|---|
| 操作権を持つ人の `play` | `bridge` は `up`。後の `status` が再生中 |
| ほかの人が操作している | 409 `spectating`。Unity は変わらない |
