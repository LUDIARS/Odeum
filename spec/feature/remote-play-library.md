# 遠隔プレイのライブラリ `odeum_remote_play` {#SPEC-odeum-remote-play-lib}

依頼 (2026-11-23, neco): Ergo Studio を限定 Web 公開し、ゲームのビルド・実行・実行しながらの調整をブラウザから行う。
遠隔プレイは「Custos 廃止して Odeum にした。初期案どおり Odeum 組み込みで」。Ergo Studio が Odeum の遠隔プレイを
ライブラリとして組み込む (Ergo `spec/feature/tool/play.md`)。

odeum-runner (Custos の C++ 版) の遠隔プレイと同じ決め事を、他のアプリが組み込める形にしたもの。

## 範囲

| 持つ | 持たない (使う側が持つ) |
|---|---|
| 窓の撮影 (Windows Graphics Capture → ffmpeg → H.264 RTP)、視聴ごとの WebRTC 接続 (libdatachannel、send-only H.264)、RTP の付け替えと配信 | ゲームのビルド・実行・停止、アプリ定義の保存場所 |
| SDP から H.264 を選ぶ、ICE サーバー (STUN の設定、Cloudflare TURN 応答の解釈、接続に渡す URL の絞り込み) | TURN の資格情報を取る HTTPS (URL と本文はここが作る) |
| 窓への入力 (キー・ポインタ・ホイール、Windows の `SendInput`)、キー名の表 | ブラウザとの通信路 (シグナリングと入力のメッセージの運び方)、認証 |

## 公開 API (`include/odeum/remote_play/*.hpp`)

使う側が C++17 でも読めるヘッダーにする (Ergo は C++17)。libdatachannel・Boost・nlohmann_json の型を出さない。

| ヘッダー | 内容 |
|---|---|
| `target.hpp` | `CaptureTarget {name, window, fps, bitrate, cwd}` と範囲 (fps 5..60、bitrate 250k..20M) |
| `stream_hub.hpp` | `StreamHub` (`open(viewer, target, offer, ice, on_closed, answer, err)` / `close` / `viewers` / `available`)、`make_stream_hub(StreamHubConfig{ffmpeg, log})` |
| `ice.hpp` | `IceServer`、`stun_servers(env)`、`parse_turn_response(json_text)`、`for_peer(servers)`、`turn_request(key_id)` (URL と本文) |
| `sdp.hpp` | `pick_h264(offer)`、`rewrite_rtp_header(packet, pt, ssrc)` |
| `capture.hpp` | `capture_args(target, rtp_port)` (ffmpeg の引数) |
| `input.hpp` | `VirtualKey`、`virtual_key_of(name)`、`DesktopInput` (`key` / `pointer` / `wheel`)、`make_desktop_input()` |

`make_stream_hub` は `ODEUM_REMOTE_PLAY_WEBRTC=ON` (既定 ON) でだけ WebRTC を持ち、OFF ではすべての `open` が
`webrtc_unavailable` を返す。窓の撮影と入力は Windows だけ (他の OS は `unsupported` を返す)。

## 不変条件

### RP-INV-01 窓 1 つに ffmpeg 1 つ {#SPEC-odeum-remote-play-one-capture}

目標ごとに ffmpeg は 1 つ。最初の視聴で起動し、最後の視聴が閉じたら止める。ffmpeg が終わったらその目標の視聴を全部閉じ、
`on_closed` を呼ぶ。ffmpeg は子孫ごと止まる (Windows の job object)。

最初の視聴時にゲームの窓タイトルから一意の HWND を取得する。Windows Graphics Capture がその窓のクライアント領域を配信し、
別の窓を手前に重ねても、その窓の内容は映らない。対象が見つからない場合や同名の窓が複数ある場合は開始を拒否する。
対象が閉じられたら配信を終了する。同じタイトルで開き直した窓を見るには、新しい視聴を開始する。

### RP-INV-02 libdatachannel のコールバックの中で接続を閉じない {#SPEC-odeum-remote-play-reaper}

接続が `Failed` / `Closed` になったとき、ffmpeg が終わったときの片付けは専用のスレッドが行う。
`Disconnected` は回復しうるので閉じない (使う側が通信路の終わりで閉じる)。

### RP-INV-03 上限 {#SPEC-odeum-remote-play-limits}

視聴は目標ごとに 4、SDP 32 KiB、ffmpeg からの UDP は 2 KiB 未満だけ (1200 バイトで送らせる)、
ICE の取りまとめを待つのは 5 秒まで。キー名は表にあるものだけ、座標は 0..1、ホイールは ±10 に切る。

### RP-INV-04 秘匿 {#SPEC-odeum-remote-play-secrets}

libdatachannel のログは止める (SDP と候補を出さない)。TURN の鍵はライブラリに渡さない (使う側が HTTPS で取り、
返ってきた一時的な資格情報だけを `IceServer` で渡す)。

## 決め事

- H.264: baseline (`profile-level-id=42e01f` を優先)、`packetization-mode=1`、送るときの payload type は相手の offer に合わせ、
  SSRC は接続ごとに乱数。他の m 行は拒否 (port 0)。
- ffmpeg: Windows Graphics Capture の映像フレームを標準入力で受け取る (`-f image2pipe -c:v bmp -i pipe:0`) → 辺を偶数に → libx264 `veryfast` / `zerolatency` / baseline /
  yuv420p / `-g <fps>` / `-bf 0` → `-f rtp -payload_type 96 rtp://127.0.0.1:<port>?pkt_size=1200`。
- ICE: Studio 側の接続には `stun:` と UDP の `turn:` だけを渡す。TURN の URL はポート 53 を捨てる。

## 後続

odeum-runner の `webrtc/` (Boost.Asio の上で同じことをしている) をこのライブラリに寄せるのは別の PR で行う。

## テスト

`native/tests/remote_play_tests.cpp` (`odeum.remote_play`): ffmpeg の引数、RTP の付け替え、SDP の H.264 選び、
STUN の設定・TURN 応答・接続に渡す URL、キー名、目標の範囲。WebRTC の実接続・ffmpeg・SendInput は自動テストにしない。

Windows の対話デスクトップでは `ODEUM_TEST_INTERACTIVE_CAPTURE=1` で `odeum.remote_play.window_overlap` を実行できる。
青い試験用の窓を赤い窓で覆い、覆ったまま青から緑への更新が届くこと、赤が一度も届かないこと、対象を閉じて同名の窓を開いても元の配信が終了することを調べる。
