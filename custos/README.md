# custos/

Custos から取り込んだもののうち、今も使うもの。遠隔テストランナー本体は C++ へ移し、
[`native/runner`](../native/runner/README.md) にある。取り込みと撤去の経緯は
[CUSTOS-SOURCE.md](../CUSTOS-SOURCE.md)。

| 場所 | 中身 |
|---|---|
| `unity/com.ludiars.custos-bridge` | Unity ブリッジ (UPM パッケージ、正本)。Unity プロジェクトが `file:` と git URL でこのパスを読むので、動かさない |
| `native/custos-h264` | ブリッジが使うハードウェア H.264 の DLL。`build.cmd` が上のパッケージへ置く |
| `config/` | `apps.json` と実機ファームの設定例。使うときは `CUSTOS_APPS_FILE` などで指定する |
| `spec/` | 設計と導入手順。文中の `src/...ts` は撤去した Node 版のファイルで、対応する C++ は [移行の記録](../spec/plan/2026-10-30-runner-cpp-port.md) の表にある |
| `review/` | 取り込み前のレビューの記録 |

キーを変えるときは `../native/runner/core/keys.cpp`、
`unity/com.ludiars.custos-bridge/Runtime/Input/HidKeyMap.cs`、Ergo の `include/ergo/input/types.h` の
3 か所をそろえる。
