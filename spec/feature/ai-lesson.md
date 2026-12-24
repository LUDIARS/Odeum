# Odeum AI 授業 (`odeum-lesson`)

AI が進行する授業を Odeum の上で行うためのサービス。授業の著者が書いた **プロット** から、進行表 (タイムライン)・
予習シート (pptx)・授業中の問いかけ・課題の見守り・質問の共有までを一つのデータから作る。
映像と音声の配信は既存の `odeum-presenter` → `odeum-relay` が受け持ち、`odeum-lesson` は授業の進行と
生徒とのやり取り (回答・課題・質問・発話) を受け持つ。

生徒ページの講師欄はバン子と教室の共通イラストを表示し、現在のスライドの題と最初の要点を画面内へ
投影する。全文は下に表示し、携帯端末でも読める。これは静止画による講師表示であり、口の動きや
配信映像の埋め込みではない。仕様は [教室表示](ai-lesson-classroom.md)。

- 置き場所: `native/lesson/` (C++23、`odeum_protocol`・`odeum_relay_state`・Boost.Beast を利用)
- 組み込み教材（計 12 コース）:
  - **Ergo 向け 3 コース（既存維持）**: `action-game`（アクションゲームの作り方・90 分）、`action-lab`（アクションゲーム実験室・90 分）、`fair-combat`（強い敵と、理不尽な敵の違い・30 分）。
  - **Unity 向け 3 軸 × 3 本（計 9 コース、`GLabAI_Unity.pdf` 準拠）**:
    - 軸 1（ゲームプレイメカニクス）: `mech-game-feel`（90 分・演習）、`mech-risk-reward`（60 分・議論）、`mech-fair-combat`（90 分・演習）
    - 軸 2（ソフトウェアエンジニアリング）: `se-separation`（90 分・演習）、`se-observer`（90 分・演習）、`se-state-machine`（90 分・演習）
    - 軸 3（チームビルドワークフロー）: `wf-prototype`（60 分・議論）、`wf-playtest`（90 分・演習）、`wf-team-build`（60 分・議論）
    - 演習 6 本は `mode: "exercise"`, `push.failure_threshold: 2`, `push.private_questions: true`、各問いかけに段階 `hints`、手動 5 手順課題＋発展課題 `extra`（`check` なし）を備え、議論 3 本は `mode: "discussion"` で自動プッシュ・個人課題を停止する。
- サンプル教材詳細: `native/lesson/courses/action-game.plot.json`「アクションゲームの作り方」(Ergo Studio、90 分)。
  参考実装は <https://github.com/vtn-team/ActionGameSample> (Unity)。その演出 6 つ (`Setting` の切り替え: ヒットストップ・
  ノックバック・カメラの揺れ・ヒットエフェクト・ダメージの数字・体力ゲージの演出) を抜いた状態を考えさせ、何が足りないかを当てさせる。
  実演と課題は Ergo のサンプルのゲーム `examples/lesson_action_feel` (壁に囲まれたアリーナで敵の波とボスを倒す小さな
  アクションゲーム。演出の一覧 (10 個) と、敵・プレイヤーそれぞれのひるみ・スーパーアーマー・モーションキャンセルを ON / OFF でき、
  実際に起きたことを変数に出す。下の「道具との連携」) で行う。実演は先生の端末で `--play --autopilot` (自動で遊ぶ画面)、
  課題の前半は窓なしの自動 (ログ)、後半は生徒が `--play` で実際に遊ぶ。

## 誰が何をするか

| 立場 | 画面 | できること |
| --- | --- | --- |
| 生徒 | `GET /lesson` (参加コード + 表示名、ログイン不要) | 先生の言葉とスライドを見る、問いに答える、課題のチェック、ヒントを求める、質問する、声で話す |
| 操作者 (人間の先生) | `GET /console` (この機械の loopback のみ) | 開講、進行の開始・停止・移動 (セクションの頭、またはタイムラインの合図「この合図まで進める」)、問いを出す・締める・結果を見せる、課題を出す、発言停止・退出、質問への回答・共有・見送り |
| 講師モデル | `LessonModel` (C++ interface) | 語り、採点、発話の読み取り、質問の評価と回答、ヒント |

**講師モデルは未着のため仮実装** (`make_provisional_model()`、名前 `provisional-rules`)。プロットに書かれた採点観点・ヒント・FAQ を
キーワードで引くだけで、プロットに無い内容は作らない。本物のモデルが届いたら `LessonModel` を実装して差し替える
(`native/lesson/core/model.hpp`)。教室の制御の流れは変わらない。

## プロットからタイムラインを起こす {#SPEC-ODEUM-LESSON-PLOT}

プロット (JSON) は授業全体の時間、ゴール、準備、用語、FAQ と、セクションの並びを持つ。セクションは
語りの要点 (`points`)、実演の切替 (`demos`)、問い (`activity`)、課題 (`assignment`)、予習の問い (`prep`) を持てる。
実演は `note` (先生がすること、300 字) と `watch` (生徒が見るところ、任意、200 字) を持ち、生徒のページには
「先生の画面 (配信・教室のスクリーン) で実演中: <note> (ON/OFF)。見るところ: <watch>」と出る。映像は埋め込まない。
問いは任意の `explanation` (なぜその答えになるか、600 字) を持てる。結果を見せるときに全員に出し、予習シートには載せない。
`open` の問いには持たせられない (答えが無いので)。
道具 (Ergo Studio) と連携する教材は、実演の名前とゲームの変数の対応 (`tool.features`) と、課題の手順ごとの自動確認 (`check`) も書く
(下の「道具との連携」)。
FAQ の各項目は任意の `after` (問いの id) を持てる。その答えが授業のその問いの答えに触れるとき (後の問いを先回りして
明かしてしまうとき) に付け、その問いの結果を見せるまでは使わない (下の「答えを用意できない質問」)。
検証に通らないプロットは `invalid_plot` (どの項目かを添える)。

`build_timeline(plot, model)`:

- セクションの長さは `minutes` の比で授業時間 (`plot.minutes`) に割り付ける。
- セクション内は「語り → 問い (出す → 締める → 結果) → 課題」の順。語りの各行は文字数の比で時間を取り、
  少なくともセクションの 2 割は語りに残す。行ごとの持ち時間 (`seconds`) をモデルに渡す。
- 問いは回答時間 (`seconds`) の後に結果の説明 45 秒を取る。課題は 60 秒ごとに進み具合の確認を入れる。
- `share_questions: true` のセクションは終わりに良い質問の共有を入れる。

`TimelinePlayer` は外から渡された単調時計で進む (開始・一時停止・再開・位置指定・次のセクションへ)。
CLI: `odeum-lesson timeline <コース id | plot.json>` でタイムラインを JSON で出す。

## 予習シート (pptx) {#SPEC-ODEUM-LESSON-PREP-SHEET}

`build_prep_sheet` → `write_pptx`。表紙・今日のゴール・準備・キーワード・予習の問い (セクションごと)・授業の流れ。
授業の流れの分数はタイムラインから取る。**問いの答え (模範解答・採点観点) は載せない。**
pptx は OOXML を直接書き、ZIP は無圧縮。時刻を埋め込まないので同じプロットからは同じバイト列になる。
取得: `GET /v1/prep.pptx?plot=<id>` または `odeum-lesson prep-sheet <コース id | plot.json> <出力.pptx>`。

## 授業中の問い (ClassPoint 風) {#SPEC-ODEUM-LESSON-IN-CLASS}

問いは生徒の端末に出て、結果を見せるまで他人の回答は見えない。生徒が回答欄から後で出した回答は前の回答を置き換える。

**発話と回答。** 「先生に話す」(文字・マイク) と教室のマイク (`voice.diarized`) の発話は、文字の問いが開いていて
**その生徒がまだ答えていない**ときだけ回答として受け取る。そのとき生徒には `answer.ack` (`via: "utterance"`, `answer: {text}`) を
送り、ページは「話した言葉を回答として受け取りました」と、その文を「いまのあなたの回答」として出す。すでに答えている生徒の
発話は回答を置き換えない (操作卓には `heard` の `intent: "remark"`、本人には `utterance.ack` の `kept_answer` と
「置き換えていません」の文)。`answer.ack` と `welcome` は、サーバが持っているその生徒の回答 (`answer`) を返し、ページはそれだけを
自分の回答として出す。

**話した言葉は必ず受け取り方を返す。** 「先生に話す」・マイク・教室のマイクの発話には、読み取りが何であっても本人に
`utterance.ack` (`taken_as`: `answer` / `remark` / `question` / `help` / `trouble` / `chatter` / `disruption`、`note`: どう扱ったかの文) を返す。
ページは「先生に話す」の下に、話した言葉の冒頭と `note` を次の発話まで出す (読み違いに本人が気づけるように)。
`trouble` は「デモの画面が小さくて見えなかった」「声が途切れて聞こえなかった」のような、授業そのものについていけないという知らせで、
質問ではない。仮モデルは「見えなかった・聞こえなかった・読めなかった・ついていけない…」と「デモ・画面・スライド・声・文字…」の
両方が出て、文が問いの形 (「？」「ですか」) で終わらないときにそう読む。質問ボードには載せず、操作卓に `heard` (`intent: "trouble"`) と
`attention` (`cannot_follow`、`report_id`) を出し、本人には「質問ボードには載せず、人間の先生に対応が要ると知らせた」と返す。
「質問する」から送られた同じ知らせも同じに扱う (本人へは `reply` の `about: "trouble"`)。

**知らせの行方。** 知らせは「知らせ」(`r1`…) として残る (質問とは別の小さな台帳 `core/reports.*`。票も共有も無い)。
操作卓は確認されていない知らせを、生徒の名前と本文つきで画面上部の帯「対応が要る知らせ」に出し続け、「確認した」
(`reports.ack {id}`) か「返事する」(`reports.reply {id, text}`) で外れる。返事はその生徒にだけ先生からの言葉 (`reply` の
`about: "report"`、`from: "teacher"`) として届く。生徒のページの「あなたの知らせ」には、サーバが送る状態 (`report.status`、
`welcome` の `my_reports`) を出す: `reported` (知らせました、先生の確認待ち) / `acknowledged` (先生が確認しました) / `replied`
(先生から返事、返事の文つき)。操作卓の `snapshot` は `reports` と確認されていない数 `reports_open` を持ち、「授業を閉じる」の確認にも
その数を出す。`lesson.end` の時点で誰も確認していない知らせは、その生徒に一度だけ「授業の時間内に先生が確認できなかった」と
挙げて伝える (`reply` の `about: "reports_unacknowledged"`)。退出した生徒の知らせは消す。

| 種類 | 内容 | 採点 |
| --- | --- | --- |
| `choice` | 選択肢 (単一 / 複数)。`correct` が空ならアンケート | 選んだ組が正解と一致 |
| `text` | 短い記述 | 採点観点のうち `min_points` 個以上に触れている |
| `missing` | 実装を抜いたコードを見せ、足りないものを挙げる | 同上 (観点 = 抜いた実装) |
| `open` | 正解のない問い (観点は意見の分類にだけ使う) | 判定しない。模範解答も持てない |

結果を見せるとき、全員にはクラスの集計 (選択肢ごとの数 / 観点ごとの数)・模範解答・名前を伏せた代表的な回答を、
各生徒には自分の回答 (`text` / `choices`) とそれへの一言を個別に送る。一言は規則で言えることだけを言う
(当てはまった観点、`min_points` に届いたか、ほかの観点)。「ほかの人からは…という観点も出ています」は、自分以外の誰かの回答が
実際に当てはまった観点だけで、誰も挙げていなければ言わない。理由の良し悪しのような、キーワードで判定できないことは言わない。
選択式の一言は「正解です。」/「正解とは違いました。」と、解説があればそれを見るように促す。

**キーワードの当て方** (仮モデル、`core/text.cpp`): 比較の前に全角英数を半角・小文字に、半角カナを全角に (濁点・半濁点も)、
カタカナをひらがなにそろえ、空白と記号を除く。辞書形のキーワード (「見える」「広く」「下がる」) は活用した形
(「見えない」「広めに」「下がった」) にも当たる: 最後のかなを落とし、残りが漢字で終わるときは、その語の活用で続きうるかな
(形容詞は い・く・か・け・さ・め・そ、動詞は同じ行と音便) が続くときだけ当てる (「広く」は「広告」に、「重い」は「重なる」に当たらない)。サンプル教材の主な問い:
「ヒットストップをどう設計するか」(`text`)、「ノックバックで何が起きるか」(`text`)、
「カメラはどうするのが良いか」(`open`、正解なし)。

## 課題の見守りと個別対応

課題は手順 (ステップ) の列。進み具合は生徒のチェック (`progress`)、生徒の機械の道具からの報告 (`POST /v1/tool/progress`、
下の「道具との連携」)、操作者の代理チェック (操作卓の `progress.report`) のどれかで入る。どの経路でも生徒のページに反映する。

- 出して 90 秒手を付けない → 最初の一歩を個別に促す。
- `stall_seconds` 進まない / 「ヒントがほしい」/ 声で助けを求めた → その生徒のいるステップのヒントを個別に出す。
  ヒントは段階的で、出し切ったら操作者に「直接見る」を通知し、自動のヒントは止める。
- 同じステップで 3 人以上かつ 4 割以上が止まった → 個別ではなく全員に一度だけ話す。
- 全部終えた → 褒めて、発展課題 (`extra`) を示す。
- ヒントを出し切ったときの文は「人間の先生に知らせた、先生から直接声がかかることがある」で、行くとは約束しない。
- 課題の最中に「質問する」から送られた文を仮モデルが「手が止まっている」知らせと読んだとき (「手順」「進まない」
  「反映されない」など、課題中だけ使う語) は、質問ボードに載せず、ヒントの経路 (上と同じ) に回し、本人にその旨を返す。
  操作卓には `heard` (`intent: "help"`) で本文が出る。
- 進み具合を受け付けられないとき (課題が終わった・別の課題) は、エラーではなく `progress.rejected` (`code` とサーバが持つ
  その生徒のチェック `assignment`、無ければ `null`) を返す。ページはチェックをそれに戻す。課題が終わるとチェック欄は押せなくなる。
- 生徒に送る課題の手順 (`assignment.steps[]`) には `auto` と、`check` がある手順はその条件 (`check: {variable, op, value}`) も
  付く。ページは「自動: 道具が <変数> > 0 を見たらチェック」と出す。
- 手順は任意の `how` (800 字) を持てる。その手順のやり方そのもの (そのまま打てるコマンド、読むファイルの場所) で、ページは手順の下に
  等幅でそのまま出す。サンプル教材の `how` のコマンドは、Ergo の実物 (Linux、libcurl 版のビルド) で書いたとおりに打って確かめてある。

## 道具との連携 (Ergo Studio) {#SPEC-ODEUM-LESSON-TOOLS}

生徒や実演者の機械で動く道具 (Ergo Studio の「授業」プラグイン。Ergo 側の仕様は Ergo `spec/feature/tool/lesson.md`) が、
授業と HTTP でやり取りする。道具は HTTP しか持たなくてよい (WebSocket は使わない)。

**つなぎ方。** 生徒はページの「接続文字列を出す」、操作者は操作卓の「実演用の道具をつなぐ」を押す。10 文字の接続コード
(120 秒有効・1 回だけ・出し直すと前のコードは無効) が出るので、`<授業の origin>/v1/tool#<コード>` の形で道具に貼り付ける。
道具はコードをトークンに引き換える。トークンは「その授業のその生徒 (または実演者)」だけを表し、1 人につき 2 台まで
(3 台目は最も古いものと入れ替わる)。退出・授業を閉じる・プロセス終了で無効になる。コードもトークンも保存せず、ログにも出さない。
間違ったコードはサービス全体で 1 分 30 回まで。

| 経路 (生徒側の待受) | 内容 |
| --- | --- |
| `POST /v1/tool/pair` `{link, tool}` | → `{token, role: student \| presenter, class: {title}, poll_ms}`。`link_not_found` (404) / `rate_limited` (429) |
| `GET /v1/tool/state` (`Authorization: Bearer`) | → `{role, class, features, assignment, demo}`。無効なトークンは `tool_unlinked` (401) |
| `POST /v1/tool/progress` `{assignment_id, step, done: true}` または `{status: "failed" \| "passed", assignment_id+step \| test}` | 生徒の道具だけ。`not_assigned` (409) / `forbidden_role` (403)。`status` 未指定時は `done: true` 必須（`done: false` は拒否）。`status` 指定時は `StruggleDesk` の連続失敗／成功を記録し、演習モードでしきい値到達時に本人のみへ `push.offer` を送る |

- POST は `Content-Type: application/json`、本文 4 KiB まで (JSON は値 64 個・入れ子 4 段まで。超えたら `invalid_request` (400))。Host / Origin の検査は他の経路と同じ (別サイトからは呼べない)。
- `features`: 実演の名前 → ゲームの bool 変数名 (プロットの `tool.features`)。
- `assignment` (生徒): 出ている課題の手順と、その生徒の済み・未済み。`check` (`{variable, op, value}`、`op` は
  `gt` `ge` `lt` `le` `eq` `ne`) の付いた手順は、道具がゲームの変数を見て満たしたときに `progress` を送る。一度付けたチェックを道具は外さない。
- `demo` (実演者): `{seq, states}`。`states` はタイムラインがここまでに切り替えた実演の ON / OFF、`seq` は切替のたびに増える。
  `feature: "all"` は `tool.features` の全部を切り替える。位置の移動 (seek / 次のセクションへ) をしたときは、飛ばした切替も
  反映した状態に作り直す。道具は `states` に合わせて変数を設定する。
- 操作卓の生徒一覧には道具をつないだ生徒に「道具」が付き、実演用の道具の接続有無も出る。
- **つながったことを生徒に伝える。** 道具が生徒の接続コードを引き換えると、その生徒のページに `tool.linked`
  (`tools`: つないだ道具の名前の列、`count`) を送る。名前は道具が `pair` の `tool` で名乗ったもので、英数字・空白・`. _ - + ( )` だけを
  残して 40 文字まで (空なら「名前の無い道具」) にする。ページは残り時間の表示をやめ、「道具がつながりました: <名前>」を出し続ける。
  入り直したページには `welcome` の後に同じものを送る。生徒はページの「道具の接続を切る」(`tool.unlink`) で自分の道具を切れ、
  そのときは `tool.unlinked` (`reason: "student"`) を返す (道具は次の問い合わせで `tool_unlinked`)。`/v1/tool/*` の形は変えていない。

サンプル教材の `tool.features` は、演出の一覧をまとめて切り替える `effects` (`feel.all`。書くと一覧の 10 個がすべて ON / OFF、
読むと「全部 ON か」)、`hit_stop` / `knockback` / `camera_shake` / `boss_blur` / `motion_blur` (`feel.*`)、敵のスーパーアーマー
`super_armor` (`feel.super_armor`)、敵のひるみ `enemy_flinch` (`combat.enemy.flinch`)、プレイヤーのモーションキャンセル
`player_cancel` (`combat.player.motion_cancel`)。冒頭の「演出が入った状態」は `effects` を ON、「何が足りない？」の「演出をすべて
抜いた状態」は `effects` を OFF にする (一覧の全部が切れる。戦闘の決まりのひるみ等は演出ではないので変わらない)。`feature: "all"` は
`tool.features` の全部を切り替えるので、サンプル教材では使わない (スーパーアーマーまで付いてしまう)。課題の自動確認は
`feel.hit_stop_last_seconds > 0`・`feel.knockback_last_impulse > 0`・`combat.enemy.armor_absorbed > 0`。これらを公開するのは
Ergo のサンプル `examples/lesson_action_feel` (仕様は Ergo `spec/feature/tool/lesson-action-game.md`、授業との通信は
`spec/feature/tool/lesson.md`)。既定はプログラムが自動で遊び (窓なし、2 秒ごとにログ: `real=` `world=` `hits=` `defeated=`
`hit_stop_last_seconds=` `knockback_last_impulse=` `knockback_travel=` と、陣営ごとの `flinches=` `armor_absorbed=` `cancels=`)、
`--plain` で演出の一覧を全部 OFF にして始まる。`--play` で端末の中で遊べる (Linux / macOS)。`..._last_*` は実際に止めた秒数
(剣で 0.083)・与えた撃力 (剣で 12) で、OFF に戻しても残る。

## 生徒の声の聞き分け

- **一人一台**: 声は生徒ごとの接続で届くので、誰の声かは接続で決まる。端末は音量 (0–100) だけを送り、
  サーバが「話し中」を判定する (700ms 以内の間は同じ発話)。複数人が同時に話しても、それぞれ別に扱う。
- **発話の中身**: 既定では生徒が文字で送る。`ODEUM_LESSON_BROWSER_STT=1` のときだけブラウザの音声認識を使う
  (ブラウザによっては音声がブラウザ提供元へ送られるため、既定は無効)。サーバ側の音声認識はモデル到着後。
- **教室にマイクが 1 本**: 外部の話者分離が付けた話者ラベルを `voice.diarized` で受ける。生徒は自分の端末に出た
  3 桁の番号を読み上げて、自分のラベルを登録する (60 秒有効)。未登録のラベルの声は操作者にだけ見せる。
- 発話はモデルが読み取り、質問 → 個別に回答、助けて → ヒント、問いが開いていれば回答として受け取る、
  ふざけ → 素行の記録、に振り分ける。読み取り結果は操作卓に出す。

## ふざけた生徒の発言停止と退出

| 出来事 | 点 |
| --- | --- |
| 中身のない連投 (同じ文字 6 連続、記号だけ) | 1 |
| 暴言 | 2 |
| 10 秒に 9 件以上の投稿 | 1 (連投 1 回につき) |
| 授業と関係ない発言が 1 分に 4 回 | 1 |

点は 10 分で消える。初回は注意、3 点で発言停止 (60 秒、次は倍、最長 15 分)、6 点または 3 回目の発言停止で退出。
発言停止中は授業を見ること・課題・ヒントの要求はできるが、回答・質問・発話はできず、「話し中」にも出ない。
退出は接続を切り、その授業が終わるまで戻れない。同時に入室を締め切る (別名での入り直しを防ぐ。操作者が解除できる)。
操作者は手動で発言停止・解除・退出・復帰ができる。黙っている生徒が罰を受けることはない。

## 良い質問の共有 {#SPEC-ODEUM-LESSON-QUESTIONS}

質問には必ず本人だけに答えを返す。似た質問 (文字 2-gram の一致 0.6 以上) は 1 件にまとめ「私も知りたい」に数える
(同じ人が同じ質問を出し直したときは数えない)。「私も知りたい」は質問した本人には出さず、本人の投票は `own_question` で断る。
数はサーバが送ったもの (`question.votes`、全員へ) だけを出し、押した人には `question.voted` を返す。
モデルの評価 70 点以上で、答えを用意できた質問だけが自動共有の対象 (1 回に 2 件まで)。
共有は名前を付けない (本人が選んだときだけ名前を出す)。

**自分の質問の行方。** 質問した生徒 (と「私も知りたい」を押した生徒) のページには「あなたの質問」の一覧があり、サーバが送る
状態 (`question.status`、`welcome` の `my_questions`) を出す: `answered` (答えあり、用意した答え) / `waiting` (先生の回答待ち) /
`teacher` (先生から回答) / `dismissed` (見送り)。操作者が見送ったときは、本人と「私も知りたい」の人に「この授業の中では答えが届かない」と
そのまま伝え、共有済みなら全員の一覧から外す (`question.removed`)。

**規則で言えることだけを言う。** 規則で分かるのは「用意した答えがある」「同じことを N 人が知りたがった」までで、その答えで疑問が
解けたかは分からない。質問した本人は、受け取った答えに「まだ分からない」(`question.unresolved {id}`) を返せる。その質問は先生の
回答待ちに戻り、自動共有の対象から外れ、操作卓に `attention` (`question_unresolved`) が出る (本人以外は `not_your_question`、すでに
回答待ちなら `no_answer_yet`)。自動で共有したときの本人への文は「答えが用意してあり、規則による評価 (質問の言葉と、知りたい人 N 人) が
基準を超えたため。疑問が解けたかはこの判定では分からない」で、褒めない。共有された質問は答えの出どころ (`answer_from`: `prepared` /
`teacher` / `none`) を持つ。

**答えを用意できない質問** は、本人に「用意した答えがありません。人間の先生に回しました。先生から直接答えが届くことがあり、
届いたらここに出ます」と返し (授業で取り上げるとは約束しない)、操作者に `attention` (`question_needs_teacher`) を出す。
操作卓の質問一覧では、答えるか見送るまで「先生の回答待ち」として一番上に残り、回答欄がある。操作者の回答
(`questions.answer {id, text}`) は、質問した本人と「私も知りたい」の人に、その質問への答え (`reply`、`question_id`・`from: "teacher"`)
として届き、以後その質問は答えのある質問として共有できる (共有済みなら全員の表示も更新する)。
操作者はどの質問も手動で共有・見送りにできる。

**後の問いの答えに触れる用意した答え** (FAQ の `after`) は、その問いの結果を見せるまで使わない。いちばん当てはまる答えが
それなら、質問は答えを用意できない質問と同じに人間の先生へ回し、本人には「用意した答えは、このあとの授業の問いの答えに触れるため、
いまは出せない」と返す (別の、当てはまりの弱い答えで代えない)。サンプル教材では、ヒットストップの長さ・何を止めるか・重なり・
カメラの揺れ・Ergo の hit_stop の答えが `hitstop-design`、ノックバックの向き・地形と、ダメージと威力の違いの答えが
`knockback-effects`、敵の配置の答えが `enemy-placement` を待つ (3 回目の出席で、ヒットストップの長さの答えの「威力 ÷ 24 秒」が
その後の `weapon-power` の答えを明かしていた)。単体テスト (`lesson_faq_tests`) が、どの FAQ の答えも、規則で採点すると後の問いの
正解になる、またはその問いの解説・模範解答と 10 文字以上 (うち 5 文字以上が非 ASCII) 同じ、のどちらかなら、その問い以降を `after` に
持つことを確かめる。

**授業の終わり。** `lesson.end` の時点で先生の回答待ちの質問がある生徒 (質問した人と「私も知りたい」の人) には、その質問を挙げて
「授業の時間内に答えが届かなかった」と一度だけ伝える (`reply` の `about: "questions_unanswered"`)。操作卓は先生の回答待ちの数
(`snapshot` の `questions_waiting`) を常に目立つ帯で出し、「授業を閉じる」の確認にもその数を出す。

## API {#SPEC-ODEUM-LESSON-API}

生徒側 (`ODEUM_LESSON_BIND`:`ODEUM_LESSON_PORT`):

- `GET /api/health` → `{ok:true,service:"odeum-lesson",version}` (`version` は Excubitor が渡す版。`GET /health` は同じ答えを返す古い口)
- `GET /lesson`, `GET /web/*` — 埋め込みページ
- `GET /v1/prep.pptx?plot=<id>` — 予習シート
- `POST /v1/tool/pair`, `GET /v1/tool/state`, `POST /v1/tool/progress` — 道具 (上の「道具との連携」)
- `GET /v1/join?code=&name=[&resume=]` — WebSocket。拒否理由は upgrade 後に `error` で返す
  (`class_not_found` / `rate_limited` / `invalid_name` / `entry_locked` / `ejected` / `capacity`)

操作卓 (`127.0.0.1`:`ODEUM_LESSON_CONSOLE_PORT` 固定):

- `GET /console`, `GET /web/*`, `GET /v1/prep.pptx`, `GET /api/health`, `GET /health`
- `GET /v1/console?token=` — WebSocket

メッセージは JSON、受信は 16 KiB まで (値 1024 個・入れ子 8 段まで。relay と同じ。超えたら `invalid_message`)、毎秒 120 件を超えたら切断。種類と項目は
`native/lesson/core/classroom.cpp` (受信) と `classroom_cues.cpp` / `classroom_views.cpp` (送信) が正本。

## 操作卓の保護

操作卓は開講・発言停止・退出を行えるので、この機械を直接操作している人だけが使える。

1. 待受は `127.0.0.1` 固定 (設定で変えられない)。
2. `Forwarded` / `X-Forwarded-*` / `X-Real-IP` / `CF-Connecting-IP` の付いた要求は拒否 (転送経路は接続元が loopback に見えるため)。
3. `Host` は `127.0.0.1` / `localhost` / `[::1]` + 操作卓のポート、`Origin` は同じ origin、`Sec-Fetch-Site` が cross-site / same-site なら拒否。
4. WebSocket は起動のたびに作り直すトークンが要る。トークンは `ODEUM_LESSON_CONSOLE_TOKEN_FILE` に所有者だけが読める権限で書く
   (Windows はファイルを置くフォルダの ACL に従う)。ページは `/console#token=<値>` で開き、読み取った後に URL から消す。
5. 操作は種類・授業 id・生徒 id・結果だけを標準エラーに記録する (名前と本文は記録しない)。

**転送経路 (Cloudflare Tunnel 等) の転送先に操作卓のポートを登録しないこと。**

## 設定

| 環境変数 | 既定・形式 |
| --- | --- |
| ODEUM_LESSON_CONSOLE_TOKEN_FILE | 必須。操作卓トークンを書くファイル |
| ODEUM_LESSON_BIND | 127.0.0.1、IP literal |
| ODEUM_LESSON_PORT | 4410、1–65535 |
| ODEUM_LESSON_CONSOLE_PORT | 4411、1–65535、`ODEUM_LESSON_PORT` と別 |
| ODEUM_LESSON_MAX_STUDENTS | 60、1–300 (1 授業あたり) |
| ODEUM_LESSON_PLOT | 任意。追加するプロットの JSON ファイル |
| ODEUM_LESSON_BROWSER_STT | 0。1 でブラウザの音声認識を使う |
| ODEUM_LESSON_PUBLIC_URL / ODEUM_LESSON_ALLOWED_ORIGINS / LUDIARS_ALLOWED_HOSTS | relay の同名設定と同じ規則 (`WebAccess`) |

明示された空値・不正値は起動失敗。同時に開ける授業は 8 件。参加コードは Crockford base32 の 10 文字で、
間違ったコードはサービス全体で 1 分 30 回まで。

## セクションが変わるとき

セクションの始まりで、前のセクションの問い (結果を含む)・スライド・語りは片付ける。ページは題を変えると同時に、実演の表示・
スライド・語り・問いの欄を消し、新しいスライドと最初の語りを待つ。途中から入った生徒にも前のセクションの結果は出ない。
課題は出ている間は残る。

## 生徒のページの「先生からあなたへ」

個別のヒント・質問の答え・先生からの一言は「先生からあなたへ」に届く。一覧は `aria-live="polite"` の領域で、さらに一覧が
画面に見えていないときは、画面下に「先生からあなたへ 新着 N 件: <冒頭>」の知らせを出す (フォーカスは動かさない。押すと一覧へ
移り、一覧が見えたら消える)。知らせが出ている間は、ページの最後の操作 (共有された質問の「私も知りたい」) が知らせの上まで
スクロールできるよう、知らせの高さだけ下に余白を取る。各操作の確かめの表示 (トースト) は、その操作でサーバが実際にしたことだけを言う
(「まだ分からない」→ 先生の回答待ちに戻した、「私も知りたい」→ 受け付けた、「質問する」→ 送った)。

## 授業モード切替とつまずき検知・3 択プッシュ

授業前に **演習モード (`exercise`)** と **議論モード (`discussion`)** を選択できる。プロットの `mode`（既定 `exercise`）と `push` 設定（`failure_threshold`: 1..20 既定 2、`activity_nudge_percent`: 10..95 既定 50、`cooldown_seconds`: 15..1800 既定 120、`private_questions`: 既定 `false`）、および `activity.hints`（最大 5 件・各 400 字、予習シートには一切出力しない）で制御し、操作卓の開講時 (`class.open` の任意 `mode`) にも上書きできる。

- **議論モード (`discussion`) のハード不変条件**:
  - 自動つまずき判定・自動 `push.offer` は一切発火させない（連続失敗・問いかけ未回答・結果不正解・課題滞留・質問未解決のいずれでも自動提案しない）。
  - `AssignmentBoard` の自動声かけ（未着手／滞留・全体ヒント）も抑止し、本人が明示的に `help`／質問したときのみ応答する。
  - タイムラインの自動 `questions.share`（`share_best`）では質問を教室全体へ投影しない（`push.private_questions: true` の場合も同様）。
- **演習モード (`exercise`) のつまずき検知と個別 3 択プッシュ (`core/struggle.*`)**:
  - 同じテスト／課題手順の連続失敗（`POST /v1/tool/progress` の `status: "failed"` が `failure_threshold` 回以上。`status: "passed"` または `done: true` でリセット）、問いかけ開始から `seconds * activity_nudge_percent / 100` 経過時の未回答 (`activity_unanswered`)、結果発表後の無回答／不正解 (`activity_missed`)、質問の「まだ分からない」 (`question_unresolved`) を検知すると、対象学生の個別画面だけ（`Audience::student`、教室全体へは投影しない）に `push.offer`（1 生徒あたり同時 1 件まで）を提示する。
  - 生徒は `push.respond` `{id, choice: "hint" | "consult" | "continue"}`（発言停止中でも利用可）で応答する:
    - `hint`: 段階ヒントを 1 つ返す（用意ヒントが無ければ一歩目の確認ヒント。出し切ったら `exhausted=true` で操作卓へ `attention` (`push_hints_exhausted`)＋要フォロー）。再開時間計測を開始。
    - `consult`: `consult_requested` / `needs_followup` を立てて操作卓へ `attention` (`push_consult_requested`) を通知。再開時間計測を開始。
    - `continue`: `cooldown_seconds` のあいだ自動再提案を抑止して静かに閉じる。
  - 問いかけ中の「わからない（ヒントを見る）」(`activity.stuck` `{activity_id}`、発言停止中でも利用可) は段階ヒントを個別返信し、枯渇時は `push_hints_exhausted` を通知する。演習モードで接続中生徒の 3 人以上かつ 4 割以上がつまずいたら全体へ `class_hint` を 1 回だけ送る。
  - 2 問連続して問いかけに無回答または不正解だった場合は `needs_followup` を立てて操作卓へ `attention` (`repeated_activity_misses`) を通知する（正解・`open` 回答でリセット、`student.tell` / `questions.answer` でフォロー解除）。
  - 支援応答（`hint` / `consult`）後に次の操作・回答（回答・課題進捗・ツール報告・質問・発話）へ戻るまでの経過時間をメモリ上で計測し、操作卓スナップショットの `push`（提案数・3 択内訳・再開件数・平均再開時間 `avg_resume_ms`、匿名カウントのみ）で確認できる。操作卓コマンド `push.config` で `failure_threshold` / `cooldown_seconds` を実行時に調整できる。
  - 生徒ページの `welcome` には `lesson.mode` と `state.push_offer`（再接続復元用）を含める。「先生からあなたへ」には任意同意のデスクトップ通知トグルを備え、許可済みかつ `document.hidden` のときのみ最小限の文言で通知する。

## 個人データ

表示名・回答・質問・発話・プッシュ提案本文は授業が動いている間だけメモリに持ち、ファイルにも DB にも書かない。授業を閉じるかプロセスを
終えると消える。音声そのものはサーバに送らない (音量の数値だけ)。ログに名前と本文を出さない。

## ビルドと検証

`cmake -S native -B native/build && cmake --build native/build` で `native/build/bin/odeum-lesson`。
`ODEUM_BUILD_LESSON=OFF` で外せる。テストは `ctest --test-dir native/build -R lesson` (`native/tests/lesson_*_tests.cpp`)。

確認済み (2026-11-11、Linux / GCC 13): 単体テスト 16 本 (欠陥の修正分を含む)、道具の HTTP 経路 (接続コードの発行と引き換え、状態の取得、進み具合の報告、
拒否の各種、退出・閉講での失効) とページの表示、CLI での pptx 生成 (python-pptx で 13 枚として開ける、
LibreOffice で描画)、ブラウザでの通し (操作卓 1 + 生徒 2: 開講 → 問い → 結果 → 課題とヒント → 質問共有 → 発言停止 → 退出 → 入り直し拒否)。

授業の評価用に、AI エージェントを生徒の 1 席として出席させ、出席者の画面と操作卓を 1 本の動画に録るハーネスがある
(`native/lesson/tools/attend/`、使い方は同フォルダの `README.md`)。`classroom.cjs` が操作卓の本物の操作 (「次のセクションへ」と「この合図まで進める」で、問い・課題・実演はタイムライン自身が出す)
で 90 分の授業を約 17 分に縮めて進め (記述の問いは 90 秒、選択は 60 秒、共有の後に 45 秒)、出席者は `seat.cjs` (observe / wait / answer / tick / help / ask / say / vote / tool-link /
unresolved / status) で参加する。`--teacher-answers` で、作者が用意した答えを操作卓の回答欄から返し、「見えない・聞こえない」の
知らせを「確認した」で受ける「人間の先生」役を付けられる。台本の級友は画面がいま出している操作だけを試し、もう出ていない操作は
飛ばして記録する (画面が出しているのに通らなければ止まる)。
`smoke.cjs` がハーネス自体の通し確認。動画とログは指定した作業フォルダに出る試験成果物で、リポジトリには入れない。

## 未実装・未確認

- 講師モデル本体 (語りの肉付け、採点、音声認識、音声合成、話者分離)。いまは仮のルール。
- Ergo Studio との実接続は、Ergo 側で Linux の libcurl 版 + ヘッドレスのサンプル + `odeum-lesson` で確かめた記録がある
  (Ergo `spec/feature/tool/lesson.md`)。Odeum 側でも 2026-11-11 に、サンプル教材の課題の `how` のコマンドを書いたとおりに
  `ergo_studio --headless` + `ergo_example_lesson_action_feel --plain` + `odeum-lesson` に対して打ち、接続 (ページの「道具がつながりました」)、
  `add-hitstop` / `add-knockback` の自動チェック、ページからの切断を確かめた。Windows (WinHTTP・クリップボード) と窓のある Studio では未確認。
  サンプルを遊べるゲームにした改訂 (2026-11-12、Ergo の作業ブランチ `wip/lesson-action-game`、未 push) では、Ergo 側で
  `odeum-lesson` + `ergo_studio --headless` + サンプルを非既定のポートで動かし、課題の自動の 3 手順 (`add-hitstop`・`add-knockback`・
  `super-armor`) が授業に届くこと、実演の合図 (`effects`、敵のひるみ、スーパーアーマー、モーションキャンセル、ボスのブラー、
  モーションブラー) がゲームの変数に反映されることを確かめた (Ergo `spec/feature/tool/lesson-action-game.md` の「検証」)。
  生徒が実際に遊んだ手触りは未確認 (擬似端末の操作役と画面の記録だけ)。
- 生徒ページへの配信映像の埋め込み (映像は relay の視聴ページで見る)。
- GLab / Cernere のチケットによる本人確認 (いまは参加コード + 表示名。退出の強制力は入室締め切りに頼る)。
- Windows / macOS でのビルド、PowerPoint 実機での表示、マイク入力の実機確認。
- ポート 4410 / 4411 は仮の値 (Excubitor の割当と未照合)。

## 外から入る入力の上限 {#SPEC-ODEUM-LESSON-INPUT-LIMITS}

正本は `native/lesson/input_limits.hpp`。JSON は Lorica の `input_budget` (`odeum::parse_json_within`) で、バイト数・値の数・入れ子を
読みながら数え、超えた時点で断る (job cpp-lorica-20261111)。

| 入力 | 上限 | 断ったとき |
| --- | --- | --- |
| WebSocket のメッセージ (生徒・操作卓) | 16 KiB、値 1024、深さ 8 | `invalid_message` を返し、接続は続く |
| HTTP の要求 | ヘッダ 16 KiB、本文 4 KiB (Beast のパーサ)、10 秒 | 接続を閉じる |
| 道具の POST 本文 | 4 KiB、値 64、深さ 4 (正しい本文は値 7 個) | `invalid_request` (400) |
| プロットのファイル (`ODEUM_LESSON_PLOT`、`timeline` / `prep-sheet` の引数) | 1 MiB (1 MiB + 1 バイトで読むのをやめる)、値 16384、深さ 16 | `invalid_plot` で起動・コマンドが止まる |

組み込みの教材 (90 分) は値 1,427 個・深さ 7 で、プロットの上限の 10 分の 1 未満。
