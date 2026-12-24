# Augur の契約

`augur.contracts.json` の C-1〜C-27 が指す条件。1契約につき C++ のヘッダが1つあり、中に
`augur::post_only(…)` (または `predicates` / `pre_only`) を1つだけ書く。

- **普段のビルドには入らない。** `augur inject apply --project . --rule contract-wrap` が対象の関数を包み、
  `augur inject remove` が元に戻す。包んだビルドを動かすと、結果が `VESTIGIUM_LOGS_DIR` の
  `contracts.jsonl` に残り、`augur contracts report --project . --logs <場所> --all` で読める。
- **条件が見るのは、関数の結果と引数だけ。** オブジェクトの中身と例外は Augur の C++ の実行時から渡らない。
  その分は同じヘッダに普通の関数 (`…_holds`、`…_refusal`) として置き、テストで確かめる。
- **テスト:** `odeum.relay_contract`、`odeum.presenter.contract`、`odeum.program.contract`。本物の関数の結果で
  通ることと、壊した結果で落ちることの両方を見る。
- **`include/augur/contract_runtime.hpp` は Augur が配る写し。** 手で直さず
  `augur contracts runtime sync --project .` で更新する。
- 名前が重なる関数 (オーバーロード) は包めない。同じ `.cpp` に定義を1つだけ置く。
