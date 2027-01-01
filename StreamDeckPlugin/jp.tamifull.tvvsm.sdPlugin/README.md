# TVVSM Stream Deck プラグイン（v0.2.0）

TVVSMのクイック/PADボタンをStream Deckのキーに割り当て、ON/OFF状態をキー表示へ同期するプラグインです。

**専用ページは不要です。** プラグインのアクションを、普段使っている既存ページの好きなキーへドラッグして置き、Property Inspector（キー選択時に下部へ出る設定欄）で対象のクイック/PADボタンを選ぶ方式が基本です。BEEPなどのアンラッチ（押している間ON）はキーの押下・離しをそのまま送るので、ホットキー方式のようなFPSのS/Dキーとの衝突がありません。

## 導入手順

前提: Windows 10以降、Stream Deckアプリ 6.5以降、TVVSM本体（Stream Deck連携に対応した版）。

1. TVVSMを起動し、本体側でStream Deck連携を有効にします。
   - 有効化するとTVVSMが `%APPDATA%\LatencyProbe\streamdeck.json` に接続情報（ポート・トークン・バージョン・PID）を書きます。プラグインはこれを読んで自動接続します。ポートやトークンを手で入力する必要はありません。
2. `jp.tamifull.tvvsm.streamDeckPlugin` をダブルクリックしてインストールします。
   - Stream Deckアプリが開き、インストール確認が出たら許可します。
3. Stream Deckアプリ右側のアクション一覧で「TVVSM」カテゴリを開き、「クイック/PADボタン」を**既存ページの任意のキー**へドラッグします。
   - 専用ページを作る必要はありません。空いているキー、よく使うページの端など、好きな場所へ置けます。同じボタンを複数キーへ置くこともできます。
4. 置いたキーをクリックし、下部のProperty Inspectorで「割り当てるクイック/PADボタン」を選びます。
   - 一覧はTVVSMから取得します（アンラッチのボタンには「（アンラッチ）」と付きます）。選択はTVVSM側の永続IDで保存されるので、ボタンの並び替えや名前変更で別のボタンを指すことはありません。
   - 「表示名」は任意です。空欄ならTVVSMのボタン名がキーに表示されます。文字は大きめ表示で、横幅を超える長い名前は自動で横に流れます。
   - デザインはキーごとに作れます。「キーの色を自分で決める」をONにすると、そのキーだけ選んだ色になります。OFFならTVVSM側のボタン色に同期します。Stream Deckアプリ側で付けたタイトルや画像は、状態同期のためプラグイン表示で上書きされます。
5. キーを押して動作確認します。TVVSM側の表/PAD/スマホPADで切り替えても、キー表示が追従すれば成功です。

## キー表示の見方

| 状態 | 表示 |
|---|---|
| ON | ボタン色の明るい背景＋白枠＋下部の白丸 |
| OFF | ボタン色を暗くした背景＋下部の白抜き丸 |
| 一部ON（対象の一部だけON） | 右半分が明るい背景＋名前末尾に「◐」 |
| アンラッチ（押している間ON） | 上部に縦棒2本の印。押している間だけON |
| TVVSM未接続 | グレー背景＋斜線、「未接続」表示。押しても何も起きません |
| 未割り当て | 暗い背景＋「?」、「未割り当て」表示。押しても何も起きません |

- 対象未選択のキー、TVVSM側で削除されたボタンを指すキーは、どちらも「未割り当て」表示になり、押しても誤動作しません。勝手に別のボタンへ寄せることはしません。Property Inspectorでは削除済みの割り当てが「（削除済み？ ID: …）」と表示されるので、選び直してください。
- TVVSMを終了するとキーは自動でグレー表示になり、再起動すると自動で再接続して状態が揃います。
- 同じアンラッチボタンを2キーへ置いた場合、どちらか一方でも押している間はONを維持し、両方離したときにOFFになります。
- キー削除・プロファイル切替・Stream Deckアプリ終了で押下中のアンラッチは必ず解除されます。プラグインが落ちた場合も、生存信号（heartbeat、0.5秒間隔）が途絶えることでTVVSM側が解除します。

## 任意: TVVSM用ページを作りたい場合

必須ではありませんが、TVVSM用にキーをまとめたい場合はStream Deckアプリ側で自由に作れます。

- ページ追加: Stream Deckアプリでページを追加し、そこへ「クイック/PADボタン」を必要な数だけドラッグして、それぞれProperty Inspectorで対象を選ぶ。
- フォルダ: 既存ページにフォルダを作り、その中へ同じように配置する。普段のページから1キーで開けます。

同梱プロファイル（`.streamDeckProfile`）についてはElgato公式仕様を確認済みです。公式手順では、プロファイルはStream Deckアプリで実機向けに配置して書き出したファイルをプラグインへ入れ、`manifest.json` の `Profiles` 配列へ登録します（`AutoInstall: false` と `DontAutoSwitchWhenInstalled: true` にすれば、インストール時に強制表示されず任意導入にできます）。ただし今回は同梱していません。理由は次の3点です。

1. 書き出しは実機のStream Deckアプリで行う必要があり、手作りのプロファイルファイルは形式が公式に文書化されておらず不安定なため。
2. プロファイルは機種ごとに別物で、15キー機向けに作っても他の機種ではそのまま使えないため。
3. 同梱しても各キーの対象ボタン（永続ID）は利用者ごとに違うため、結局Property Inspectorで1つずつ選び直す必要があり、手間が減らないため。

将来、実機で書き出したプロファイルを任意導入として足す場合は、書き出したファイルを `jp.tamifull.tvvsm.sdPlugin/` へ置き、manifestへ次の形で登録します（`Name` は拡張子なしの相対パス）。

```json
"Profiles": [
  {
    "Name": "TVVSM",
    "DeviceType": 0,
    "Readonly": false,
    "DontAutoSwitchWhenInstalled": true,
    "AutoInstall": false
  }
]
```

## 連携契約（TVVSM本体側との取り決め）

| 項目 | 内容 |
|---|---|
| 接続情報ファイル | `%APPDATA%\LatencyProbe\streamdeck.json` に `{port, token, version, pid}` |
| 接続先 | `ws://127.0.0.1:<port>/?token=<token>`（同一PC内のみ、LANへ出さない） |
| TVVSM → プラグイン | `{type:"state", version, buttons:[{id, name, colour, onCount, total, momentary}]}` |
| プラグイン → TVVSM | `{type:"press", id, down:true/false}` と `{type:"heartbeat"}`（0.5秒間隔） |
| プラグインUUID | `jp.tamifull.tvvsm` |
| アクションUUID | `jp.tamifull.tvvsm.quick-button` |
| ボタン識別 | 位置番号ではなく永続ID（`id`） |

- トークンはTVVSM起動ごとに変わる想定で、プラグインは接続情報ファイルを1秒間隔で見張り、変わったら自動で接続し直します。トークンをログへ出すことはありません。
- 接続情報ファイルが無い・読めない間は「未接続」として扱います。古いファイルが残っていても、接続できなければグレー表示のままです。

## 困ったとき

- **キーがグレーのまま「未接続」**: TVVSMが起動しているか、本体側でStream Deck連携が有効かを確認してください。`%APPDATA%\LatencyProbe\streamdeck.json` が存在すれば連携口は開いています。TVVSM再起動で自動復旧します。
- **Property Inspectorの一覧が空**: 未接続の間は一覧を取得できません。先に接続状態が「TVVSM接続中」になるか確認してください。接続中なのに空なら、TVVSM側にクイック/PADボタンが1つも無い可能性があります。
- **「未割り当て」のまま**: 対象が未選択か、TVVSM側でボタンが削除されています。Property Inspectorで選び直してください。
- **プラグインがアクション一覧に出ない**: Stream Deckアプリを再起動してください。それでも出ない場合は `.streamDeckPlugin` をもう一度ダブルクリックして上書きインストールしてください。
- **アンインストール**: Stream Deckアプリの設定（プラグイン一覧）からTVVSMプラグインを削除します。キー配置も一緒に消えます。TVVSM本体や設定ファイルには影響しません。

## 開発メモ

- 依存ゼロ実装です。公式SDK（`@elgato/streamdeck`、確認時点で3.0.9、内部で `ws` に依存）はnpmレジストリから取得可能でしたが、使うとバンドラ（rollup）での梱包が必須になり、配布物が中身の見えないバンドルになります。このプラグインに必要なのはlocalhost上のJSON送受信だけなので、Node.js標準機能だけで書いた小さなWebSocketクライアント（`lib/ws-client.js`、RFC 6455）を使い、オフラインで再現可能・監査可能な形にしています。Property Inspector側は公式SDKを使っても手書きになるため、ここでも外部ライブラリなしです。
- manifestはNode.js 20ランタイム指定（Stream Deck 6.5以降で利用可、7.x系でもNode 20ランタイムは提供されています）。コード自体はNode 18以降で動きます。
- テスト: `node test/run-tests.js`（モックのStream Deck／TVVSMサーバーで統合テスト。未接続・未選択・削除済み対象・アンラッチの複数キー・再接続・終了時解除まで含む）
- 梱包: `node tools/pack.js`（manifest検証＋JS構文検証をして `dist/jp.tamifull.tvvsm.streamDeckPlugin` を生成。決定的zipなのでSHA-256を再現できます）
- アイコン生成: `python3 tools/make-icons.py`（`../Assets/icon.png` から各サイズを生成。要Pillow、ビルド時のみ）
- 実機（Stream Deck実機＋TVVSM本体）での確認は未実施です。モックでのプロトコル確認までが今回の範囲です。

### ファイル構成

```
StreamDeckPlugin/
  README.md                  このファイル（プラグイン内にも同梱）
  package.json               テスト/梱包コマンド定義（依存なし）
  jp.tamifull.tvvsm.sdPlugin/  プラグイン本体（zipの中身）
    manifest.json
    bin/plugin.js            本体（キー表示・押下転送・PI同期）
    lib/ws-client.js         依存ゼロWebSocketクライアント
    lib/tvvsm-client.js      接続情報ファイル監視・再接続・heartbeat
    lib/key-image.js         状態別キー画像（SVG生成）
    ui/property-inspector.html  設定欄（ボタン選択・表示名・接続状態）
    imgs/                    アイコン各種（@2x含む）
    LICENSE.txt              AGPLv3
  tools/pack.js              検証＋.streamDeckPlugin生成
  tools/make-icons.py        アイコン生成
  test/run-tests.js          ユニット＋統合テスト
  dist/                      生成した.streamDeckPlugin
```

## ライセンス

AGPLv3（TVVSM本体と同じ）。`jp.tamifull.tvvsm.sdPlugin/LICENSE.txt` を参照してください。Elgato／Stream Deckのロゴは使っていません。
