# ApoProbe v0.1.7 手順書（APO試作・診断ログ拡充／LFXのみ追加版）

実マイクにAPO（Audio Processing Object）を挟んで、仮想デバイスなしで
Discord／ゲームVCに処理済みの声を届けられるか確かめる**試作**です。
この版は「素通し／ゲインだけ」で、ミキサーの音はまだ入りません。
まず「未署名APOが読み込まれるか」「音が壊れないか」「遅延は増えるか」を測ります。

**v0.1.7で変わったこと（診断版。音の挙動は変えていません）:**
v0.1.6をVoice（キャプチャ）にLFX+GFXで入れて再起動した実機結果は、
「`apo.log` に audiodg のpidで `DllGetClassObject` の行が繰り返し出る
（283行）が、`CreateInstance` 成功・`Initialize`・`LockForProcess` の
行は無し。ゲイン0で無音、1.0に戻しても無音（Discord再起動2回）。
`3) 元に戻す` でマイク復旧」というものでした。つまりAPOはグラフに
採用を試みられているのに、生成（CreateInstance）成功前に失敗して
繰り返し、結果として無音になっている可能性が高い状態です。
ただしv0.1.6は「何のインターフェースを要求されたか（riid）」も
「失敗コード（hr）」も記録していなかったため、どこで弾かれているか
分かりませんでした。

> ⚠ **このv0.1.7は、現在実施中のv0.1.6再テスト
> （入れ直し直後・ゲイン1.0で音が出るかの確認）の結果を見てから
> GitHubに上げてください。** 再テストで音が出る／出ないのどちらでも
> v0.1.7の診断は役に立ちますが、先に上げると「どちらの版の結果か」が
> 混ざります。上げる版は常に1つに絞ってください。

- ログ拡充（リアルタイム経路＝`APOProcess` 内では一切I/Oしません）:
  - `DllGetClassObject entry/result`: 要求riidのGUID＋名前、rclsid、
    返却hr
  - `ClassFactory QI FAIL` / `ApoProbe QI FAIL`: 失敗したriidのGUID＋名前
  - `CreateInstance entry/result`: riid、集約（aggregation）有無、結果hr
    （成功・失敗とも）
  - `GetRegistrationProperties entry/result`: 呼び出しと結果hr
    （Flags／バージョン／インターフェース数）
  - `IsInputFormatSupported` / `IsOutputFormatSupported` の
    `entry`/`result`: 要求形式・反対側形式・結果hr（成功も含む。
    従来は拒否時のみ）
  - 同じ内容の繰り返しは抑制します（`seen=1,2,3,10,100,…` の回だけ
    出力し、飛ばした数を `suppressed=` に書きます）。再試行ループでも
    ログが溢れず、繰り返し回数自体は数えられます
- スロット選択に **`7) LFXのみ`** と **`8) GFXのみ`** を追加しました
  （既存の `1`〜`6` の番号は変えていません。コマンドでは従来通り
  `--slot lfx` / `--slot gfx`）。キャプチャではLFXのみが本来の形という
  説があり、GFX側が失敗要因か切り分けるためです。単一スロットでも
  バックアップ／復元（`3) 元に戻す`）は従来通り動きます
- バージョンを0.1.7に統一しました（CMake、Artifact名、ツール／DLL表示・
  ログ文字列、登録のMinorVersion=7）

**v0.1.6で変わったこと（LFX+GFX追加版）:** v0.1.5の実機結果は
「Voice（ZG01入力）にSFX+EFX同時登録・全モード申告・DLL自己診断OK・
DisableProtectedAudioDG=1・拡張機能オン・CompositeFXなし・
UserSelectedEffectPackなし。なのにゲイン0でもDiscordで音が出て、
`apo.log` は自己診断分のみ」でした。LastSetを解読すると
Device Default Effects（ドライバ既定）のセンチネルGUIDで、
Effect Packに乗っ取られている状態でもなさそうです。

次に疑う本命はスロット方式です。Windows 11 24H2以降、
**マイク（キャプチャ）ではSFX/EFXが効かず、旧方式LFX/GFXで
インストールしないとAPOが経路に入らない**という報告が
Equalizer APO利用者から複数あります（再生側はSFX/EFXで効くのに
マイクだけ効かない形）。v0.1.6はこれを試せるようにしました。

- インストール選択に **LFX+GFX** を追加（対話メニュー `3`、
  コマンド `--slot lfx+gfx`）。スロット選択は
  `1) SFX+EFX`／`2) SFX+MFX`／`3) LFX+GFX`／`4) SFXのみ`／
  `5) MFXのみ`／`6) EFXのみ` になりました
- `status` に、LastSetEffectPackの解読（Device Default Effectsか）、
  登録済みEffect Pack一覧、メモリ整合性（HVCI）の状態を追加しました

**v0.1.5で変わったこと:** v0.1.4はGitHub ActionsのMSVCビルドで
`IID_IAudioProcessingObjectRT` 等5件のリンクエラー（LNK2019）になり
ビルドできませんでした（APO用IIDシンボルは `uuid.lib` に入っていません）。
自己診断（`7) DLL自己診断`）のIID参照を `__uuidof()` に置き換えて
直しただけの版で、APO本体の動作はv0.1.4の設計のままです。
v0.1.4は飛ばして、この版を上げてください。

**v0.1.4で変わったこと（2スロット＋自己診断版）:** v0.1.3の実機結果は
「Voice（ZG01入力）のEFXスロットに登録済み・再起動後もゲイン0で
Discord／Windowsマイクテスト両方音が出る・`apo.log` 0バイト」でした。
つまりRAW迂回だけでは説明できず、**APOがグラフに採用されていない**
可能性が高くなりました。v0.1.4は候補をまとめて潰す診断／修正版です。

- **SFX+EFXの2スロット同時インストールが既定**になりました
  （Equalizer APOの現代的な既定方式。単体スロットだけでは
  グラフに入らない可能性への対策）。SFX+MFX／単体も選べます
- 処理モード申告に **SPEECH** とMOVIEを追加しました
  （マイクテスト／音声アプリがSPEECHモードで開くと、
  申告していないAPOは外れる可能性があります）
- DLLの置き場所を `C:\ProgramData\...` から
  **`C:\Program Files\LatencyProbeApoProbe\ApoProbe.dll`** に移しました
  （管理者だけが書ける場所。ログは今まで通りProgramDataです）
- APO登録のインターフェース一覧に `IAudioSystemEffects` を追加し
  3件にしました（APOInterface0/1/2）。DLLの埋め込みマニフェストも
  無効化しました（MicrosoftのAPO指針）
- メニュー `7) DLL自己診断`（コマンド `selftest`）を追加しました。
  DLLをその場で読み込んでCOM生成・インターフェース・登録申告を
  確認します。**ここがOKで `apo.log` が空なら、DLLではなく
  スロット／モード／Effect Pack側の問題**と切り分けられます
- `status` にCompositeFX（,13/,14/,15）とAssociation（,0）の
  現在値を追加しました（Compositeがあると単体スロットは無視されます）

**v0.1.3で変わったこと（RAW/EFX切り分け版）:** v0.1.2の実機結果は
「Voice（ZG01入力）のSFXスロットに登録済み・`DisableProtectedAudioDG=1`・
拡張機能オンなのに、ゲイン0でもDiscordで音が消えず、`apo.log` は0バイト」
でした。最有力の仮説は、**Discord等の通話アプリがRAWモードでマイクを開き、
SFX/MFXスロットのAPOを迂回している**ことです（RAWでも残るのは
エンドポイント固有の常時処理＝EFXスロットだけ、とされています）。
次点は「APO自体が読み込まれていない／形式で拒否されている」ことです。
v0.1.3はこの2つを切り分けるための版です（断定ではなく仮説です）。

- APOが `IAudioSystemEffects2`（エフェクト発見用インターフェース）を実装し、
  登録にも追加しました。読み込まれれば `apo.log` に
  `CreateInstance` / `Initialize v0.1.3 … mode=… discoveryOnly=…` /
  `GetEffectsList` / `LockForProcess … kind=…` の行が増えます
- 形式対応を広げました: float32に加え、PCM 16bit／24bit（packed）／
  24bit（32bitコンテナ）／32bit整数でもゲインが効きます。
  EFXスロットはデバイス形式（ZG01なら24bit/48kHz等）で呼ばれる可能性が
  あるためです。形式で拒否した場合は理由が `apo.log` に残ります
- 対話インストールでスロット選択（`1) SFX（既定）`／`2) MFX`／
  `3) EFX（Discord等のRAW対策・全アプリに効く）`）を追加しました
- メニュー `6) DLL更新`（コマンド `update-dll`）を追加しました。
  インストール済みのまま、ツールと同じフォルダの新しい `ApoProbe.dll` に
  差し替えて登録を貼り直します（スロットやバックアップは触りません）
- `status`（メニュー `4) 状態`）を拡張しました（OSビルド・SFX/MFX/EFX
  全スロット現在値・FxProperties全値・UserSelectedEffectPack/LastSet・
  `apo.log` 末尾10行）
- 処理モード一覧にRAWを追加しました（EFXがRAWストリームでも
  経路に残るための申告です）

## ⚠ 先に読んでください（リスクと復旧）

- Windowsの音声エンジン（audiodg.exe）の中にDLLを読み込ませます。
  不具合があると**そのマイクが無音**になったり、音声サービスが落ちる可能性があります。
- 未署名APOを許可するため、レジストリ
  `HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Audio` の
  `DisableProtectedAudioDG=1` を設定します（Equalizer APOと同じ方式）。
  副作用として、DRM保護付き再生など「保護された音声経路」を要求するアプリが
  音を出さなくなる場合があります。
- 既存のドライバAPOは**上書きしません**。選んだ方式の空きスロットだけを使い、
  全部埋まっているマイクにはインストールを拒否します。
- 変更するレジストリ値（スロット・処理モード・拡張機能・DisableProtectedAudioDG・ゲイン）は
  バックアップし、`uninstall` で元の値・元の不在状態まで戻します。
  DLL・ログ・`ApoProbe-backup.txt` は残ります（手動復旧の材料として、値も16進で書いてあります）。

### 元に戻す方法（最重要）

1. `ApoProbeTool.exe` を右クリック →「管理者として実行」
2. メニューで `3) 元に戻す`（またはコマンドで `ApoProbeTool.exe uninstall`）
3. Windows Audioサービスが自動で再起動します（一瞬音が止まります）。
   失敗したらPCを再起動してください。
4. それでもマイクが戻らない場合:
   - 設定 → システム → サウンド → そのマイク →「オーディオの拡張機能」をオフ→オン
   - デバイスマネージャーでそのマイクを無効→有効（それでも駄目ならドライバ再インストール）
   - インストール前に作った復元ポイントへ戻す（下記）

**おすすめ:** インストール前に「復元ポイントの作成」で1つ作っておいてください。
配信直前・大事な通話の直前には試さないでください。

## ビルド（GitHub Actions）

ミキサー本体とは**別のリポジトリ**（または別ブランチ）でビルドしてください。
ミキサーの `CMakeLists.txt` を上書きしないこと。

1. この `apo-probe` フォルダの中身をリポジトリのルートに置く
   （GitHubのWebアップロードは `.github` フォルダが落ちやすいので、
   アップロード後に `.github/workflows/apo-probe.yml` があるか確認してください）
   （`CMakeLists.txt`、`Source`、`.github`、`README.md`、`RESEARCH.md`）
2. Commit すると GitHub Actions の「ApoProbe」が走る
3. Actions → 最新の実行 → Artifacts の `ApoProbe-v0.1.7` をダウンロード
4. 中身は `ApoProbe.dll`、`ApoProbeTool.exe`、`README.md`、`RESEARCH.md`

Windows SDKのヘッダ（`audioenginebaseapo.h` 等）だけでビルドでき、
WDKやJUCEは不要です。x64専用です。

**v0.1.7でGitHubに上げるファイル:** `Source` フォルダの中身
（`ApoProbe.cpp`、`ApoProbeTool.cpp`、`ApoProbe.def`）と `CMakeLists.txt`、
あわせて `README.md`、`RESEARCH.md` も更新してください。
`.github/workflows/apo-probe.yml` は Artifact名が `ApoProbe-v0.1.7` に
変わっています。Webアップロードで `.github` が落ちる場合は、
既存ワークフローの `name: ApoProbe-v0.1.x`（古いバージョン）の行だけを
`name: ApoProbe-v0.1.7` に手で編集してください（名前だけなので、
編集し忘れてもビルド自体は通りますが、Artifact名が古いままになります）。

## 使い方

対象は**マイク1本だけ**です。インストール前にDiscordなどマイクを使うアプリを閉じてください
（音声サービスの再起動でアプリ側が不安定になることがあります）。

1. ダウンロードしたフォルダで `ApoProbeTool.exe` を右クリック →「管理者として実行」
   - SmartScreenで止まったら「詳細情報」→「実行」（未署名のため）
2. `1) デバイス一覧` で、使いたいマイクの番号とスロットの空きを確認
   - 既定のSFX+EFXは両方の空きが必要です。どちらか埋まっていたら入れられません。
     一覧の表示をそのまま報告してください（次は既存APOを包む方式を検討します）
   - 「CompositeFXあり」や「旧方式」に既存APOがあると出たら、まず一覧を報告してください。
     強制する場合はコマンドで `install <番号> --force` です
     （スロットは対話メニューでもコマンドでも選べます。省略時の既定は
     SFX+EFXの2スロット同時です）
3. `2) インストール` → マイクの番号 → スロット選択
   （`1) SFX+EFX（既定）`／`2) SFX+MFX`／`3) LFX+GFX`／`4) SFXのみ`／`5) MFXのみ`／`6) EFXのみ`／`7) LFXのみ`／`8) GFXのみ`）
   → 対象名とスロットを確認して `YES` と入力
   - **EFXの注意:** EFXは全アプリ（OBS等の共有モード含む）に効きます。
     ゲインを0にすればOBSのマイクも無音になります。排他モード／ASIOで
     開くアプリはEFXでも迂回します。形式は24bit等のデバイス形式でも
     対応済みです（上記）
   - DLLは `C:\Program Files\LatencyProbeApoProbe\ApoProbe.dll` にコピーされます
     （ログは `C:\ProgramData\LatencyProbeApoProbe\apo.log`）
   - Windows Audioサービスが再起動します
4. Discord等を**完全終了して開き直し**、入力デバイスにその実マイクを選んでテスト
   - Discordはウィンドウの×だけではタスクトレイに残ります。
     トレイのDiscordアイコンを右クリック→「終了」してから開き直してください
     （ゲインはマイクを開く時にしか読み直されないため、起動したままでは反映されません）
   - まずゲイン1.00（素通し）で音が普通に出るか
   - 次に `5) ゲイン設定` で `0.5` にして、Discordを完全終了→開き直し、声が小さくなるか
     （2スロット両方を通る経路ではゲインが二重に効いて0.5→0.25になります。
     ログのInitialize／LockForProcessも2組出ます。0と1.0の判定には影響しません）
   - `1.0` に戻すのも忘れずに（戻した後も完全終了→開き直しで反映）
5. 効いている証拠: `C:\ProgramData\LatencyProbeApoProbe\apo.log` に
   `Initialize` と `LockForProcess channels=… rate=…` の行が増えます
   （UTF-16・BOM付きで書きます）。
   **注意:** `7) DLL自己診断` でも同じログにツールのpidで同じ行が書かれます。
   証拠になるのはaudiodgのpidの行だけです（行頭のpidで見分けてください）

コマンドでも同じことができます（管理者コマンドプロンプト）:

```
ApoProbeTool.exe list
ApoProbeTool.exe install 1
ApoProbeTool.exe install 1 --slot lfx   （LFXのみ。gfx / lfx+gfx 等も可）
ApoProbeTool.exe set-gain 0.5
ApoProbeTool.exe status
ApoProbeTool.exe update-dll
ApoProbeTool.exe selftest
ApoProbeTool.exe uninstall
```

DLLだけ差し替えたいとき（インストール済みの場合のみ）:
新しい `ApoProbe.dll` と `ApoProbeTool.exe` を同じフォルダに置き、
管理者として実行して `6) DLL更新`（または `update-dll`）。
コピーに失敗したら（audiodg使用中）、案内どおり
`3) 元に戻す` → PC再起動 → `2) インストール` で入れ直してください。

## v0.1.7 テスト手順（この順で）

前提: v0.1.6の再テスト結果を確認済みで、この版を上げる判断が済んでいること。
新しいArtifact（`ApoProbe-v0.1.7`）の `ApoProbeTool.exe` と `ApoProbe.dll` を
同じフォルダに置き、ツールは右クリック→「管理者として実行」してください。
タイトル表示が `ApoProbeTool v0.1.7` であることを先に確認してください。

**(1) LFXのみで入れる（本命）**
1. `3) 元に戻す`（v0.1.6の登録を外します。すでに外してあれば
   「インストール記録がありません」でOK）
2. PCを再起動（audiodgを確実に作り直すため）
3. `2) インストール` → Voiceの番号（一覧で再確認）→
   スロット選択 `7`（LFXのみ）→ 対象名と「スロット: LFX」を
   確認して `YES`
4. **ゲインは1.0のまま**、Discordを完全終了（トレイ右クリック→終了）→
   開き直し、音声テスト。あわせてWindows設定のマイクテストでも確認。
   **まず「音が出るか」だけ**を見てください（ここで無音なら、
   ゲインではなく生成／採用の段階で失敗しています）
5. `4) 状態` の表示全体（`apo.log` 末尾含む）を報告してください。
   v0.1.7のログ行（`DllGetClassObject entry/result`、
   `CreateInstance entry/result`、`QI FAIL`、
   `GetRegistrationProperties`、`IsInputFormatSupported` 等）の
   `hr=` と `riid=` が切り分けの材料になります
6. 音が出た場合のみ: `5) ゲイン設定` で `0` → Discord完全終了→開き直しで
   無音になるか確認 → ゲインを `1.0` に戻してDiscord完全終了→開き直しで
   通常確認 → もう一度 `4) 状態` を報告

**(2) LFXのみでも無音／失敗する場合**
1. 上の5の `4) 状態` を先に報告してください（ログの `hr=`／`riid=` で
   次の一手が変わるため、闇雲にスロットを変える前に見ます）
2. 指示があった場合のみ: `3) 元に戻す` → PC再起動 →
   `2) インストール` → Voice → スロット選択 `8`（GFXのみ）→ `YES` →
   上の4〜5を繰り返す（GFX側が失敗要因かの切り分け）

**ログの読み方（報告を受けた側の切り分け）**
- `DllGetClassObject result hr=0x00000000` の後に
  `CreateInstance entry` が無い → ファクトリは渡ったが生成に進んでいない
- `CreateInstance entry aggregation=1` で
  `result hr=0x80040110`（CLASS_E_NOAGGREGATION）→ 集約要求が原因
- `QI FAIL riid=… name=unknown` → 未実装インターフェースを要求されている
  （GUIDで特定します）
- `CreateInstance result hr=0x00000000` の後に
  `GetRegistrationProperties` / `Initialize` が無い → 生成後の申告段階
- `IsInputFormatSupported result` の `hr=` が形式拒否コード
  （APOERR_FORMAT_NOT_SUPPORTED）→ 形式交渉で拒否
  （要求形式が `entry` 行に残ります）
- `Initialize` / `LockForProcess` まで出て無音 → 生成は成功していて、
  形式・ゲイン・経路側の問題

## v0.1.3 切り分け手順（参考・実施済み）

**(a) まず現SFXのまま、Discord以外で無音になるか**
1. `5) ゲイン設定` で `0` にする
2. Windows設定 → システム → サウンド → 入力でそのマイク（Voice）を選び、
   マイクテストで喋る。またはボイスレコーダーで録音して再生する
   （入力デバイスがVoiceになっているか確認）
3. **無音になれば** APO自体は動作していて、Discord側のRAW迂回が濃厚です。
   **無音にならなければ** APOが読み込まれていない／形式拒否の可能性が上がります。
   どちらでも結果を報告してください

**(b) ゲインを `1.0` に戻す**（`5) ゲイン設定`）

**(c) EFXへ入れ直す**
1. `3) 元に戻す`
2. `2) インストール` → Voiceの番号（前回は27。番号は一覧で再確認）→
   スロット選択で `6`（EFXのみ）→ 対象名と「スロット: EFX」を確認して `YES`
   - 途中で新しいDLLもコピーされます（v0.1.3のDLLになります）
   - Windows Audioサービスが再起動します（一瞬音が止まります）

**(d) Discordで無音になるか**
1. `5) ゲイン設定` で `0` にする
2. Discordを完全終了（タスクトレイのアイコンを右クリック→終了）→開き直し、
   音声テストで喋る。**無音になればEFX経由で効いています**
   （OBS等、共有モードの全アプリでも無音になるはずです）

**(e) 戻して通常確認＋ログ確認**
1. ゲインを `1.0` に戻し、Discordを完全終了→開き直して普通に聞こえるか確認
2. `4) 状態` の表示全体（`apo.log` 末尾10行を含みます）を報告してください。
   `Initialize v0.1.3 … mode=…` の行があれば、どのモードで呼ばれたか分かります

## 遅延の測り方

APO自体はサンプルを溜めないので、追加遅延は理論上ほぼ0です
（`GetLatency` も0を申告）。ただしWindowsの共有モード経路自体に
エンジンのバッファ遅延があります。測るなら:

1. **前後比較（おすすめ）:** インストール前後で、同じ条件の往復を測る。
   例: スピーカーからクリック音 → マイクで拾って録音 → 波形のずれをDAWで読む。
   APO有無で差が出なければ、APO追加遅延は測定誤差以下です。
2. **ログのmaxFrames:** `LockForProcess` 行の `maxFrames` がエンジンの
   バッファ長です。48kHzで480なら10ms分が1回の処理単位という意味で、
   APOが溜めているわけではありません。
3. Discord経由の体感はネットワーク遅延に埋もれるので、遅延判定には使いません。

## 効かない場合の切り分け

まずこの順で確認してください。どれで止まるかで原因が分かれます。

1. **ゲイン0で無音テスト（一番はっきりします）:**
   `5) ゲイン設定` で `0` にし、Discordを完全終了（トレイから終了）→開き直して
   音声テストで喋る。**無音になればAPOを通っています**（効いています）。
   普通に聞こえるなら、APOを通っていない（読み込まれていない／迂回されている／
   別のマイクを選んでいる）ということです。終わったら必ず `1.0` に戻して
   Discordを完全終了→開き直してください。
2. **Windows設定で「オーディオの拡張機能」がオンか:**
   設定 → システム → サウンド → 入力デバイスでそのマイク（Voice）を選び、
   「オーディオの拡張機能」が**オン**になっているか確認してください。
   オフだとAPOは効きません（`status` の `DisableSysFx` が1でも同じ意味です）。
3. **`status` のスクショを送る:**
   管理者として実行 → `4) 状態` の表示全体のスクリーンショットを報告してください。
   スロット実値・処理モード・DisableSysFx・登録の有無・ログの有無が一度に見えます。
   ※ `status` 自体が `apo.log` を作って書込権限を直すので、
   「ファイルがある」だけではAPOが動いた証拠になりません。
   Discord完全終了→開き直しの後に `Initialize` / `LockForProcess` の行が
   増えるかどうかが証拠です。

- **ログに何も増えない:** APOが読み込まれていないか、ログを書けていません。
  まず管理者として `status` を1回実行（権限修復）→ Discord完全終了→開き直し →
  ログ再確認。それでも増えなければ上の2・3へ。
  `status` で `DisableProtectedAudioDG` の値が1か、スロット実値がApoProbeかも確認。
  ドライバ更新でこれらが消えることがあります。その場合は表示を報告してから
  uninstall→入れ直しを検討してください。
  アプリが排他モードだとAPOを迂回します（OBSのWASAPI排他など）。
  RAWモードのアプリはSFX/MFXを迂回しますが、EFX（エンドポイント常時処理）は
  残るとされています。Discordのノイズ抑制設定とは別物です。
  上の「v0.1.7 テスト手順」で、どちらが原因か分けてください。
- **ログは出るがゲインが変わらない:** Discordを完全終了していない
  （×で閉じただけだとトレイに残って古いゲインのまま）、
  または別のマイクを選んでいる可能性があります。ゲイン0テストで確認してください。
- **音が出なくなった:** まず `uninstall`。直らなければ上の復旧手順へ。
- **ASIOで使うアプリには効きません。** APOはWindows共有モード経路だけです。
  ミキサー本体がASIOでマイクを掴む構成では、Discord側（共有モード）にだけ効きます。
  将来ミキサーの処理済み声をAPOへ渡す場合も、この前提は同じです。

## この試作でやっていないこと

- ミキサーからの音の受け渡し（共有メモリ等）→ 次段階
- 既存ドライバAPOのラッピング（子APO呼び出し）→ スロットが埋まっていたら検討
- CompositeFX（Windows 11の新方式 ,13/,14/,15）への対応
- 署名（配布時は別途検討。未署名＋`DisableProtectedAudioDG` は
  Equalizer APOと同じ割り切りで、公式には非サポートの使い方です）
