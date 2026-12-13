# Androidデータ移行（0.0.8.1）

対象は Android Sumire Keyboard 1.7.182。全処理はローカルで行う。

## 設定画面から通常ユーザー辞書を移行する

1. Android のユーザー辞書でバックアップを作り、`user_dictionary_backup.txt` を Windows にコピーする。
2. 「Sumire 設定」の「Android ユーザー辞書」で「読み込み」を押し、ファイルを選ぶ。読みと表記が両方同じ語を登録済みとして数える。表記が違えば同じ読みでも追加する。
3. 品詞・スコアが異なる登録済みの語について、「はい」で取り込む値に更新、「いいえ」で既存の値を維持する。どちらでも新規語を追加し、ファイルにない既存語は残す。「キャンセル」で全体を中止する。
4. 変更はその場で保存される。設定の保存や TXT のビルドは不要。使用中のアプリを再起動すると、新しい変換器が辞書を読み込む。
5. 「書き出し」で保存したファイルを Android にコピーし、ユーザー辞書の復元で選ぶ。Android 1.7.182 は復元時に ID を採番し、登録済みの同一語は無視する。Windows で更新したスコアは Android の既存語には反映されない。

対象は `%LOCALAPPDATA%\SumireIME\android-user-dictionary.tsv`。変更する場合は元のファイルを同じフォルダーに `android-user-dictionary.tsv.*.bak` として保存し、保存先を表示する。既存ファイルがない場合や変更がない場合はバックアップを作らない。元に戻すには IME を使うアプリを閉じ、現行 TSV を退避してから、該当する .bak を元のファイル名にコピーする。

バックアップは UTF-8 の JSON 配列（.txt または .json）。読みは128、表記は256 UTF-16単位まで。タブ、改行、NUL、読みの先頭の BOM は使用不可。品詞は0～11、スコアは -32768～32767。最大20万語、各ファイル64 MiB。ファイル内に同じ読み・表記の重複や不正なレコードがあれば、全体の読み込みを中止する。

設定画面で扱うのはこの通常ユーザー辞書のみ。Windows の辞書プロファイルやビルド済み辞書は含まない。以下の移行スクリプトには Python 3.10 以上、DAT の処理には JDK 17 以上が必要。

## AndroidからWindows

```powershell
py -3 .\scripts\android-data-import.py --db .\android.db --output .\android-import
py -3 .\scripts\android-data-import.py --user .\user_dictionary_backup.txt --output .\user-import
py -3 .\scripts\android-data-import.py --system-user-zip .\dictionary.zip --output .\dict-import
py -3 .\scripts\android-data-import.py --system-user-dat-dir .\dat-folder --output .\dat-import
```

上記は別々の入力例。重複入力を同時指定しない。出力先は存在しないフォルダを指定。DATディレクトリでは `yomi`、`tango`、`token`、`pos_table` に `_system_user_dictionary.dat` を付けた4ファイルが必要。ZIPは4ファイルのみでもデコード可能。JSONがある場合は従来互換のためJSONを優先し、元DATは照合しない。両者を厳密に照合するには `--verify-system-dat` を追加。不一致はエラー。元アーカイブは変更しない。

反映前に出力TSVと `import-report.json` を確認。IME使用アプリを終了し、以下を実行。

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\install-android-data.ps1 -ImportDirectory .\dict-import
```

既存データがあれば拒否する。`-Replace` は内容を確認してから指定。インストール時にバックアップが作られる。学習は自動で有効化しない。

## WindowsからAndroid

```powershell
py -3 .\scripts\android-data-export.py --source "$env:LOCALAPPDATA\SumireIME" --output .\android-export
py -3 .\scripts\android-data-export.py --source "$env:LOCALAPPDATA\SumireIME" --template-db .\android.db --output .\android-export-db
py -3 .\scripts\android-data-export.py --source "$env:LOCALAPPDATA\SumireIME" --compile-system-zip --output .\android-compiled
```

最後のコマンドは `system_user_dictionary.zip` を再生成。Androidの実装と同じJava ObjectOutputStream形式で4 DAT、meta、entries JSONを格納し、再デコードして読み・表記・左右ID・コストを照合する。元のままのZIPが保存されている場合は従来どおり別名で復元可能だが、それ自体は検証済みであるとは限らない。新規ZIPを推奨。

DATだけの元ファイルからはDBのID、作成・更新日時を復元できない。JSON出力では不明な値に0を設定。読みと異なるかな表記は実表記をトライに格納（Android元ビルダーのかな短縮による欠落回避）。空辞書はAndroid元ビルダー同様にコンパイル対象外。上限は20万行、トライ各200万ノード、各DAT 64 MiB、POS組32768。ZIP 256 MiB。移行時の他の制限も適用。Android実端末での復元試験は未実施。

## 互換範囲
- ユーザー辞書 JSON/TXT、学習JSON v2/旧形式、Room v56対応テーブル、候補順位、NG、ローマ字、独自N-gram（最大32規則）、一部設定は従来の双方向移行を維持。
- Room v56 全28表のうち13表を取り込み対象とする。物理キーボードの設定やマクロ、タッチ向けレイアウトを含む残り15表は移行対象外。
- DAT対象はシステムユーザー辞書の非圧縮4ファイル形式。単独DATだけや他の辞書圧縮形式すべてを扱うものではない。
- 変換データ、元アーカイブ、バックアップには個人の学習履歴が含まれる。不要になったら各自削除する。

## 定型文と履歴

「定型文…」で読み、本文、スコアを編集し、Space で変換する。完全一致する読みの最新8件をスコアの小さい順に使う。Android の user_template_backup.txt は設定から直接読み書きできる。変換用のファイルは android-templates.json。

「履歴・AI…」で記号、クリップボード、Gemma 指示文を管理する。記号履歴は「きごう」「えもじ」「かおもじ」の変換に使う。クリップボードは「貼付・追加」を押した時だけテキストを保存する。内容は平文で保存される。秘密情報は登録しないこと。固定、コピー、削除に対応する。既存の PNG は Windows の PNG 形式でコピーできる。Gemma 指示文は登録、編集、有効切替、削除ができる。実行には SUMIRE_AI_MODEL にローカル GGUF のパスを設定する。実行対象はテキストのみ。画像・音声用の指示文や出力設定は保持する。入力は1024、指示は4096 UTF-16単位まで。

スクリプトは --templates、--symbols、--clipboard、--prompts または --db を使用する。クリップボードは DB にファイル名とプレビューのみがある。元の clipboard_*.txt と clipboard_*.png を1フォルダーに集め --clipboard-files で指定する。DB 記載の絶対パスを直接開かない。本文なしの場合は警告を出して一覧だけを移す。書き出した本体は clipboard-files に入る。Android 側のファイル配置や絶対パスの調整は自動化していない。

## 学習

初期状態は無効。scripts/set-ime-learning.ps1 -Strength medium で有効化できる。弱・中・強は low、medium、high。登録内容は %LOCALAPPDATA%\SumireIME\learning-v2.tsv に保存する。手動スコアを保護し、通常学習は8,000件超で7,000件を目標に、前後の組は6,000件超で5,000件を目標に、それぞれ50回書き込むごとに整理する。移行時点では保持する。異常な入力に備え20万行・64 MiBの読み込み制限がある。

前後の組は prevOut、nextInput、nextOut、usageCount、lastUsedAt、id を保持する。TSV の前後行は従来の14列に ID と時刻のミリ秒端数を追加する。空の nextInput は - を使う。旧形式も読み込める。組は同じ入力文書で前の確定から30秒以内かつ直前の文字列が一致するときに使用する。Ctrl + Shift + Space で無入力候補を表示する。直近32件から減衰後の重みで最大6件を選ぶ。強は2回以上または7日以内、中は2回以上、弱は3回以上を使う。辞書の無入力候補も合成し NG 設定を適用する。

複数文節では個別の読み・表記を学習し、強は4文節、読み20・表記24まで、中・弱は3文節、読み16・表記20までの全文も記録する。中・弱では句読点を含む全文を除く。各文節の候補コストがない場合は4500を使う。10秒以内に全文が消えて元の左文脈に戻ったことを TSF の編集通知から検出し、同一または前方一致する読みで異なる表記に直すと新規学習を取り消す。既存語は評価を下げる。編集通知や左文脈を取得できない入力欄では判定に制約がある。
