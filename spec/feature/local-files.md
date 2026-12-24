# 手元のファイルの置き換え {#SPEC-ODEUM-LOCAL-FILES}

発表者アプリと番組アプリの設定、Windows で封をした YouTube のストリームキーは、`odeum::replace_file`
(`native/files/replace_file.hpp`) で書く。AIFormat `RULE_CODE_CPP` §C6.8 (1) の書き方。

1. 親フォルダを作る。
2. 同じフォルダの `<名前>.tmp` に全部書き、ディスクまで書き出す (POSIX は `fsync`、Windows は `FlushFileBuffers`)。
3. 元のファイルへ改名して置き換える (Windows は `MoveFileExW`)。POSIX はフォルダも書き出す。

途中で落ちても、残るのは前の中身か新しい中身のどちらかで、切れたファイルや空のファイルにはならない。
失敗したときは例外を投げ、元のファイルは変えず、`.tmp` は消す。同じファイルを同時に置き換える呼び方はしない。

使わないもの:

- 録画とアーカイブ (`ArchiveRecorder`): 書きながら増える大きなファイルで、`.partial` からの改名を自分で持つ。
- 授業の操作卓の鍵 (`write_console_token`): 起動のたびに作り直す。先に権限を絞ってから書く順番が要る。
- 実機ファームの状態 (`FileFarmStore`): 排他のロックと一体で、書き出しまで自分で持つ。

テストは `odeum.files` (`native/tests/files_tests.cpp`)。
