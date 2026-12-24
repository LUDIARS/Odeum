# odeum-runner

登録したアプリをブラウザから build / run / test / kill し、ログを見ながら仮想キーとポインタで操作する
遠隔テストランナー (旧 Custos の C++ 版)。画面は WebRTC で送る。`odeum-unityctl` は Unity ブリッジの CLI。
Node は使わない。

```sh
cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release
cmake --build native/build --config Release
native/build/bin/odeum-runner        # リポの直下で起動する。画面は http://localhost:4649/
```

7676 と 4649 は同じ画面と API を出す。生存確認は `GET /api/health`
(`ok`・`service` (`odeum-runner`)・`version` は Excubitor が渡す版。`status` と `apps` は以前からの項目)。Excubitor の定義は
`excubitor.catalog.yaml` の `odeum-runner`。機能ごとの設計は [`custos/spec`](../../custos/spec/feature)、
Node 版との違いと上限値は [移行の記録](../../spec/plan/2026-10-30-runner-cpp-port.md)。

## 環境変数

| 名前 | 既定 | 用途 |
|---|---|---|
| `CUSTOS_PORT` / `CUSTOS_FRONTEND_PORT` | 7676 / 4649 | 待ち受け。0 で無効 |
| `CUSTOS_HOST` | 127.0.0.1 | bind。loopback 以外は認証なしでは起動しない |
| `CERNERE_URL` | (なし) | Cernere 認証。`CUSTOS_AUTH_REQUIRED=1` は未設定でも token を求める。`CUSTOS_OPEN=1` は認証なし |
| `LUDIARS_ALLOWED_HOSTS` / `CUSTOS_ALLOWED_ORIGINS` | (なし) | 追加で受け付ける Host / Origin (カンマ区切り) |
| `CUSTOS_APPS_FILE` | `config/apps.json` | 対象アプリの設定。例は `custos/config/apps.json` |
| `CUSTOS_PLAYLOG_DIR` / `CUSTOS_PLAYLOG_SALT` | `logs/plays` / 自動生成 | 行動ログの置き場所と `player` 列の salt |
| `CUSTOS_SCREENSHOT_INTERVAL_SEC` | apps.json | スクリーンショット配信の間隔 |
| `CUSTOS_FFMPEG` / `CUSTOS_ADB` | `ffmpeg` / `adb` | 外部コマンド |
| `CUSTOS_VIDEO_ENCODER` / `CUSTOS_VIDEO_BITRATE` | 自動 / 4 Mbps | ffmpeg で送るときの映像 |
| `CUSTOS_STUN_URLS`、`CUSTOS_TURN_KEY_ID` + `CUSTOS_TURN_KEY_API_TOKEN` | 既定の STUN / なし | LAN の外から見るとき |
| `CUSTOS_FARM_CONFIG` + `CUSTOS_FARM_STATE_FILE` | (なし) | 実機ファーム (絶対パス) |
| `ODEUM_RUNNER_GAZE_ASSETS_DIR` | `native/runner/web/gaze-assets` | 視線推定の資材 |
| `ODEUM_RUNNER_PROCESS_LOOPBACK_SOURCE` | `native/runner/process_loopback/ProcessLoopback.cs` | プロセス音声の取り込み (Windows)。初回に csc.exe でビルドする |
| `CUSTOS_LOG_LEVEL` | info | debug / info / warn / error |

相対パスの既定は起動したディレクトリから引く。

## 視線推定 (任意)

`cmake -P native/runner/setup_gaze.cmake` が MediaPipe の wasm とモデルを取得し、ハッシュを確かめて
`web/gaze-assets/` に置く (リポには入れない)。

## テスト

- C++: `ctest --test-dir native/build -C Release -R odeum.runner --output-on-failure`
- 画面の JS: `node --test "native/runner/tests/web/*.test.mjs"` (npm パッケージ不要、Node 22.7 以降)
- 2 つの版の HTTP / WebSocket の応答の比較: `tests/compat/http_compat.mjs`
