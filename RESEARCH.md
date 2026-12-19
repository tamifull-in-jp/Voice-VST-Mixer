# APO方式 調査メモ（2026-12-19）

目的: ミキサーの処理済み声を、仮想デバイスなしでDiscord／ゲームVCへ届ける。
実マイクのキャプチャエンドポイントにAPOを挟み、アプリ側は実マイクを選ぶだけでよい形。

## 仕組み

- APOはCOM DLLで、Windows Audioサービス（audiodg.exe）に読み込まれ、
  エンドポイントの信号処理グラフに入る。必須インターフェースは
  `IAudioProcessingObject` / `IAudioProcessingObjectRT` /
  `IAudioProcessingObjectConfiguration` / `IAudioSystemEffects`。
  Microsoft公式サンプルはSysVAD内のSwapAPO（SFX/MFX、左右入替）。
  ただし `CBaseAudioProcessingObject` はWDK寄りのため、本試作は
  Windows SDKヘッダだけで直接実装した（GitHub Actionsのwindows-latestでビルド可能）。
- スロットは SFX（ストリーム）/ MFX（モード）/ EFX（エンドポイント）の3種。
  FxPropertiesの値名は `{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},5`（SFX）/ `,6`（MFX）/ `,7`（EFX）。
  旧方式は `,1`（LFX）/ `,2`（GFX）で、新方式があると旧は無視される。
  Windows 11ではCompositeFX（`,13`/`,14`/`,15`）を持つデバイスもあり、
  その場合従来スロットが効かない可能性がある（試作は検出して警告・原則拒否）。
- 処理モードは `{d3993a3f-99c2-4402-b5ec-a92a0367664b},5/6/7` に
  DEFAULT / COMMUNICATIONS / MEDIA 等のGUID文字列列を **REG_MULTI_SZ** で書く。
  スロットCLSID自体も **REG_SZ** の `"{...}"` 文字列（PROPVARIANTのバイナリではない）。
  旧方式スロット `,0`〜`,3`（LFX/GFX等）に既存APOがあると、新方式を書いた時点で
  旧方式が無視されるため、試作は検出して原則拒否する。
  EFXはデバイス形式（PCM等）で呼ばれることがあり、float32専用の試作では
  読み込まれない可能性がある（SFX/MFXは通常float32）。
  アプリがRAWモードや排他モードで開くとAPOは迂回される。
- 登録に必要なもの:
  1. `HKLM\SOFTWARE\Classes\CLSID\{CLSID}\InprocServer32`（DLLパス、ThreadingModel=Both）
  2. `HKLM\SOFTWARE\Classes\AudioEngine\AudioProcessingObjects\{CLSID}`
     （FriendlyName、Flags、接続数、APOInterface0=IID_IAudioProcessingObject 等）
  3. 対象エンドポイントの `MMDevices\Audio\Capture\{guid}\FxProperties` にスロットとモード
  4. `DisableSysFx`（`{1da5d803-...},5`）=0（拡張機能オン）

## 署名なしで弾かれる条件

- 本来APOはドライバ同梱・署名済みが前提。未署名DLLは保護された
  audiodgに読み込まれない。
- `HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Audio` の
  `DisableProtectedAudioDG=1` で署名チェックを切ると読み込まれる。
  Equalizer APO、MiniTone等が同じ方式。副作用として保護音声経路
  （DRM再生等）を要求するアプリが音を出さなくなる場合がある。
  ドライバ更新でこの値が消える事例も報告されている。
- つまり「署名なしで配布できる」が「公式サポートの使い方ではない」。
  配布時はこの説明と、元に戻す手段が必須。

## 既存APOとの共存

- スロットは各1つだけ。ドライバAPO（ノイズ抑制等）が入っている場合、
  Equalizer APOは元のCLSIDを保存し、自分のAPOから子APOとして呼び出す
  ラッピングで共存している。
- 本試作は安全側に倒し、**空きスロットだけ**使う。
  埋まっていたら拒否して一覧を報告してもらう。
  たみの実マイク（ZG01/MOTU等）で空きがあるかが最初の判定点。

## v0.1.2実機結果とRAW/EFX仮説（2026-12-20追記）

実機（v0.1.2）: Voice（Yamaha ZG01入力、endpoint
`{7f117934-5371-467a-b85b-d3b12a358274}`）のSFXスロット（pid=5）に登録済み、
`DisableProtectedAudioDG=1`、`DisableSysFx=0`、Windows設定の
「オーディオの強化」=デバイスの既定の効果。にもかかわらずゲイン0でも
Discordの音声テストで音が消えず、`apo.log` は0バイト
（`Initialize` 行なし）。ツールの表示・登録値は正常だった。

以下は**仮説**であり、実機の切り分け（READMEの手順(a)〜(e)）で確認する。

### 仮説1（最有力）: 通話アプリのRAWモードがSFX/MFXを迂回する

- WASAPIの `AUDCLNT_STREAMOPTIONS_RAW`（値1、`IAudioClient2::SetClientProperties`
  で指定）の公式説明は「rawストリームは、APO・ドライバ・ハードウェア内の
  **エンドポイント固有の常時処理（endpoint specific, always-on processing）を
  除く**全ての信号処理を迂回する」。
- Microsoft Q&Aでは、Teams／Discord／Zoom等の通話アプリがRAWを選ぶため
  MFX APOが経路に入らない、という報告・回答がある（下記出典）。
  アプリ内部の実装は公開されていないため、Discordが常にRAWかどうかは
  断定できない（設定やバージョンで変わりうる）。
- スロットの対応付けとして、SFX=ストリーム、MFX=モード、EFX=エンドポイント。
  「エンドポイント固有の常時処理」はEFXに相当すると考えられ、EFXは
  rawストリームでも常に適用されると整理できる。逆にSFX/MFXはRAWで外れる。
  v0.1.2がSFXだったことは、この仮説と矛盾しない。
- 処理モード申告（`{d3993a3f-…},5/6/7` のREG_MULTI_SZ）には従来
  DEFAULT／COMMUNICATIONS／MEDIAだけを書いていた。RAWモード
  （`AUDIO_SIGNALPROCESSINGMODE_RAW` = `{9E90EA20-B493-4FD1-A1A8-7E1361A956CF}`）
  を申告していないと、EFXでもRAW時に外される可能性があるため、
  v0.1.3ではRAWも申告に追加した（効果は実機で確認する）。
- 注意: EFXは全アプリ（OBS等の共有モード含む）に効く。排他モード／ASIOは
  エンジン自体を迂回するのでEFXでも効かない。

### 仮説2（次点）: APO自体が読み込まれていない

- `IAudioSystemEffects2` 未実装だとエフェクト発見（discovery）の対象に
  ならず、経路に入らない可能性がある。v0.1.2はマーカーの
  `IAudioSystemEffects` のみ実装していた。v0.1.3で
  `IAudioSystemEffects2::GetEffectsList`（自前エフェクトGUID 1件を
  CoTaskMemAllocで返す。イベントハンドルは保持しない）を実装し、
  登録（`NumAPOInterfaces=2`、`APOInterface1`）と
  `GetRegistrationProperties` にも追加した。
  `IAudioSystemEffects2` を実装すると `Initialize` には
  `APOInitSystemEffects2` が渡され、`AudioProcessingMode` と
  `InitializeForDiscoveryOnly` が分かる。v0.1.3はこれをログに残す
  （サイズが合わない場合は読まない）。
- 形式拒否: EFXはデバイス形式で呼ばれることがあり、ZG01は24bit/48kHz。
  float32専用だと形式交渉で外れる。v0.1.3はPCM 16bit／24bit packed／
  24bit-in-32bit／32bit整数にも対応し、拒否時は形式詳細をログに残す。
- ZG01固有・ドライバ側の事情も否定できない。切り分けは
  「非RAWアプリ（Windows標準マイクテスト等）でゲイン0」→
  「EFXへ移してDiscordでゲイン0」の順（README手順(a)〜(e)）。

## Stream Gear Mixerの事例

- 「Discordなどに声を送る（Beta）」で仮想ケーブルなしに処理後音声を
  通話アプリへ届け、音量・MUTEも調整できる、と紹介されている。
  内部方式の公式明言は確認できていないが、選んだマイクにAPOを足す方式と
  以前の調査で整理した。少なくとも「仮想ケーブルなしでDiscordへ」は
  個人開発の無料配布で実例がある。

## 遅延

- APOはエンジンが渡すバッファをその場で処理するので、溜めなければ
  追加遅延はほぼ0。本試作は `GetLatency=0`、フレーム数も入出力同一。
- 共有モード経路自体のエンジン遅延（Win10以降は低遅延化、約1.3ms級と
  Microsoftが説明）はAPO有無によらず存在する。
- 実測は「APO有無の前後比較」が正解。クリック音の往復を録音して
  波形ずれを読む方法をREADMEに記載。Discord経由はネットワークに埋もれる。

## 次段階（ミキサー連携）の見通し

- APOが素通しで安定したら、ミキサー→APOの受け渡しを追加する。
  候補は名前付き共有メモリ＋リングバッファ（APOはaudiodg内＝SYSTEM権限、
  ミキサーはユーザー権限のため、共有メモリのACL設計が要る）。
- APO側は入力マイク音を捨てて共有メモリの処理済み声に置き換える。
  ミキサーが止まっている時は素通しに戻すフェイルセーフが必須
  （無音事故防止）。
- クロックずれ（ミキサーのASIO/WASAPIとエンジンの共有モード）は
  リングバッファの溜まり調整で吸収する。ここが本番の難所。
- 対象は実マイク1本だけ。アプリが排他/RAWで開く場合は効かない。
  OBSは直結プラグインの方が確実で、APOはDiscord/VC担当という分担が現実的。

## 出典

- Microsoft Learn: Implementing Audio Processing Objects
  https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/implementing-audio-processing-objects
- Microsoft Learn: Format Negotiation
  https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/format-negotiation
- Microsoft Learn: PKEY_FX_StreamEffectClsid / PKEY_SFX_ProcessingModes_Supported_For_Streaming
  https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/pkey-fx-streameffectclsid
- Microsoft Learn: Low Latency Audio
  https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/low-latency-audio
- Equalizer APO Developer documentation（登録レジストリ、DisableProtectedAudioDG、子APO保存）
  https://sourceforge.net/p/equalizerapo/wiki/Developer%20documentation/
- SysVAD / SwapAPOサンプル
  https://learn.microsoft.com/en-us/samples/microsoft/windows-driver-samples/sysvad-virtual-audio-device-driver-sample
- Stream Gear Mixer紹介（Discord送信Beta）
  https://haishindonya.jp/en/tool/booth-mixer-8177399
- Microsoft Q&A: Why do communication apps (Teams/Discord/Zoom) bypass MFX APO（RAWモードの報告）
  https://learn.microsoft.com/en-us/answers/questions/5783329/why-do-communication-apps-(teams-discord
- Microsoft Learn: AUDCLNT_STREAMOPTIONS enumeration（RAWの公式説明）
  https://learn.microsoft.com/en-us/windows/win32/api/audioclient/ne-audioclient-audclnt_streamoptions
- Microsoft Learn: IAudioSystemEffects2 interface / GetEffectsList method
  https://learn.microsoft.com/en-us/windows/win32/api/audioenginebaseapo/nn-audioenginebaseapo-iaudiosystemeffects2
- Microsoft Learn: APOInitSystemEffects2 structure
  https://learn.microsoft.com/en-us/previous-versions/windows/desktop/legacy/dn280314(v=vs.85)

## v0.1.3実機結果とv0.1.4の対策（2026-12-20追記）

実機（v0.1.3）: Voice（ZG01入力）のEFXスロット（pid=7）に登録済み、
再起動後もゲイン0でDiscord／Windowsマイクテスト両方音が出て、
`apo.log` は0バイト（`CreateInstance` 行なし）。FxProperties全値には
CompositeFX（,13/,14/,15）は無く、UserSelectedEffectPackは不在、
LastSetはバイナリblob。RAW迂回だけでは説明できず、
「グラフに採用されていない／COM生成前に弾かれた」が本命になった。

候補とv0.1.4の対策（いずれも仮説。実機で切り分ける）:

1. **単体スロットでは採用されない**: Equalizer APOの現代的な既定は
   SFX+EFXの2段登録。SwapAPOもSFX+MFX構成でEFX単独ではない。
   → v0.1.4はSFX+EFX同時インストールを既定にした（2スロット分の
   バックアップ／復元対応）。
2. **処理モード申告不足（SPEECH）**: キャプチャ／マイクテスト／
   音声アプリはSPEECHモード（`{FC1CFC9B-B9D6-4CFA-B5E0-4BB2166878B2}`）
   で開くことがあり、申告していないAPOは外れうる。DPDFNet Denoiser
   （キャプチャAPO実例、Win11で動作報告）の手順でも
   `--modes default,communications,speech,raw` とSPEECHを申告している。
   → SPEECHとMOVIEを申告に追加。
3. **DLLの置き場所**: Equalizer APO／DPDFNetはProgram Files等の
   管理者だけが書ける場所にDLLを置く。ProgramData（サービス
   アカウント書込可）だと保護されたaudiodgに拒否される可能性がある。
   → DLLを `C:\Program Files\LatencyProbeApoProbe` へ移し、
   フォルダは管理者書込のみ・Local Serviceは読取/実行のみにした。
   ログはProgramDataのまま。
4. **登録インターフェース一覧**: `IAudioSystemEffects`
   （`{5FA00F27-ADD6-499A-8A9D-6B98521FA75B}`）が一覧に無かった。
   → APOInterface0=IAudioProcessingObject
   （`{FD7F2B29-24D0-4B5C-B177-592C39F9CA10}`、正しい値だった）、
   1=IAudioSystemEffects、2=IAudioSystemEffects2 の3件にした。
   `GetRegistrationProperties` 申告も同じ3件。Flags=15
   （INPLACE|SAMPLES|FRAMES|BITS）は正しい値だった。
5. **埋め込みマニフェスト**: Microsoft指針でAPO DLLはマニフェスト
   無効化が推奨（保護環境で禁止APIを誘発）。→ `/MANIFEST:NO`。
6. **CompositeFX／Effect Pack**: Composite（,13/,14/,15 REG_MULTI_SZ）が
   あると単体スロットは無視される。今回の実機には無かったが、
   `status` に現在値を追加した。Win11のEffect Pack選択
   （UserSelectedEffectPack、既定センチネル
   `{00D5B26C-4D0F-4A83-BB69-C2F12DC5FB10}`）でFxPropertiesが
   再構築される場合もあるため、引き続き実値を報告してもらう。
7. **DLL自体の切り分け**: `selftest`（メニュー7）でDLLを
   その場で読み込み、COM生成・QI・登録申告・Initialize・
   GetEffectsListを確認できるようにした。`DllGetClassObject` でも
   ログを残すようにした（DllMainでは書かない）。

出典追加:
- Equalizer APO discussion: Composite entries take priority
  https://sourceforge.net/p/equalizerapo/discussion/general/thread/c30fd40dfc/
- DPDFNet Denoiser（キャプチャAPO、EFX+SPEECH申告の実例）
  https://github.com/Mindal1ka/dpdfnet-denoiser
- Windows 11 Effect Packs解析（UserSelectedEffectPack等）
  https://www.vacuumbreather.com/writing/windows-11-audio-enhancements-dolby-effect-packs/

## v0.1.5実機結果とv0.1.6の対策（2026-12-20追記）

実機（v0.1.5）: Voice（ZG01入力）にSFX+EFX同時登録、SPEECH/MOVIE含む
全モード申告、DLL自己診断OK（LoadLibrary/CreateInstance/QI/
GetRegistrationProperties/Initialize/GetEffectsList全て成功）、
DisableProtectedAudioDG=1、DisableSysFx=0、CompositeFXなし、
UserSelectedEffectPackなし、LastSetあり。ゲイン0でもDiscordで音が出て、
`apo.log` は自己診断分のみ（audiodgがDLLを読んでいない）。

LastSetのblob（`41000000010000006cb2d5000f4d834a...`）を解読すると
bytes 8..23 のGUIDは `{00D5B26C-4D0F-4A83-BB69-...}` で、これは
audiosrvの `DRIVER_APO_EFFECTPACK_ID` センチネル＝「Device Default
Effects（ドライバ既定）」が有効という意味。UserSelectedEffectPackが
無いことと合わせ、Effect Packに乗っ取られている状態ではなさそう。
v0.1.6の `status` はこの解読と、登録済みEffect Pack一覧
（AudioProcessingObjectクラスのEffectPackRegistration）、
メモリ整合性（HVCI）の状態を表示する。

次に疑う本命はスロット方式そのもの。Windows 11 24H2以降、
**キャプチャ（マイク）デバイスではSFX/EFXが効かず、旧方式LFX/GFX
（pid=1/2）でインストールしないとAPOが経路に入らない**という報告が
Equalizer APO利用者から複数ある（下記出典）。再生側はSFX/EFXで効くのに
マイクだけ効かない、という形。v0.1.2〜v0.1.5で試したのは
SFX単体／EFX単体／SFX+EFXで、LFX/GFXとSFX+MFXは未試行だった。

v0.1.6の対策:
- インストール選択に **LFX+GFX**（対話メニュー3、コマンド `--slot lfx+gfx`）を追加。
  LFX（pid=1）/GFX（pid=2）にCLSIDを書く。処理モード値は
  SFX/MFX/EFX専用のため旧方式には書かない（バックアップ／復元は従来通り）。
- SFX+MFX（対話メニュー2）も未試行のまま残してある。LFX+GFXが駄目なら次はこれ。
- `status` にLastSet解読・登録Effect Pack一覧・HVCI状態を追加。

DisableProtectedAudioDGの位置・値・型
（`HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Audio`、REG_DWORD=1）は
Equalizer APO／MiniTone（Win11 25H2で動作報告）と同じで正しい。
26H2（build 26300）でこの仕組み自体が廃止されたという情報は見つかっていない。
ZG01ドライバ固有でAPO不可という事例も見つかっていない。
署名については、未署名＋DisableProtectedAudioDGが現行Win11でも
使われている実例（Equalizer APO 1.4.2、MiniTone）があるため、
署名必須化が主因とは考えにくい。

出典追加:
- Equalizer APOマイク手順（Win11 24H2以降マイクはLFX/GFXで効く報告）
  https://equalizer-apo.app/guides/equalizer-apo-microphone/
- Equalizer APO Discord手順（同上、LFX/GFX）
  https://equalizer-apo.app/guides/equalizer-apo-discord/
- Peace/Equalizer APO not working（Install asをSFX/EFX→SFX/MFX→LFX/GFXの順に試す）
  https://sourceforge.net/p/peace-equalizer-apo-extension/discussion/general/thread/e7c2ac2925/
- Windows 11 Effect Packs解析（LastSet blob形式、DRIVER_APO_EFFECTPACK_ID）
  https://www.vacuumbreather.com/writing/windows-11-audio-enhancements-dolby-effect-packs/
- MiniTone（Win11 25H2、未署名APO＋DisableProtectedAudioDG実例）
  https://github.com/akiraak/minitone

追加仮説（調査子エージェント、2026-12-20）:
- MicrosoftはSFX/MFX/EFXごとに別クラスを作るよう明記しており、
  同一CLSIDをSFX+EFX両方に入れる構成自体が採用除外の原因になりうる。
  ただしEFX単体（v0.1.3）でも効かなかったため、これだけでは説明できない。
  LFX+GFXでも同一CLSIDを使うため、駄目ならスロット別CLSID化が次の候補。
- Association（,0）が特定KSノードタイプだとピンのCategoryと合わず
  除外される可能性。実機ではAssociationなしだった。
- 判別実験としてEqualizer APO 1.4.2をZG01 Voiceに入れる方法がある
  （効けばエンドポイント側は正常で自APO登録の問題、LFX/GFXでのみ
  効けば採用経路が旧スロット側、どちらも効かなければドライバ/
  Effect Pack側）。ただし他ソフト導入はたみの判断待ちとし、
  v0.1.6の手順には入れていない。

## v0.1.6実機結果とv0.1.7の診断（2026-12-20追記）

実機（v0.1.6）: Voice（ZG01入力、キャプチャ）にLFX+GFXで登録し再起動。
ゲイン1.0時点の `status` で `apo.log` 末尾は audiodg のpidで
`DllGetClassObject v0.1.6 (our CLSID)` の繰り返しのみで、
CreateInstance成功・Initialize・LockForProcess の行なし。ゲイン0で無音、
1.0に戻しても無音（Discord再起動2回）。`status`（ゲイン1.0）でも
DllGetClassObject の連打（283行）。`3) 元に戻す` でマイク復旧確認済み。
その後、同じv0.1.6を入れ直して「インストール直後ゲイン1.0で音が出るか」
を再テスト中（このv0.1.7はその結果を見てから上げる）。

読み: SFX/EFXではDLLすら読まれなかった（v0.1.5まで）のに対し、
LFX+GFXではグラフがAPO採用を試みている。ただし生成成功前に失敗して
再試行を繰り返し、経路が無音になっている可能性が高い。
v0.1.6のログは要求riidも失敗hrも記録しないため、失敗箇所は不明。

v0.1.7の対策（診断のみ、音の挙動は不変）:
- DllGetClassObject entry/result（rclsid・riid・hr）、
  ClassFactory/ApoProbe QI失敗（riid）、CreateInstance entry
  （riid・aggregation有無）/result（hr、成功・失敗とも）、
  GetRegistrationProperties entry/result、
  IsInput/IsOutputFormatSupported entry/result（成功含む）を記録。
  全て非リアルタイム経路のみで、APOProcess内ではI/Oしない。
- 同一内容の繰り返しは抑制（seen=1,2,3,10,100,…のみ出力、
  suppressed=に飛ばした数を記録）。再試行ループでログが溢れて
  最初の証拠がstatus末尾から押し出されるのを防ぐ。
- スロット選択に LFXのみ（メニュー7）／GFXのみ（メニュー8）を追加
  （既存1〜6は不変。--slot lfx/gfx は従来から受理、単一スロットの
  バックアップ／復元も従来経路）。キャプチャではLFXのみが本来の形
  という説の検証と、GFX側が失敗要因かの切り分けのため。
  手順はまずLFXのみ・ゲイン1.0のまま音が出るか→status報告。

ログからの切り分け（次に分かること）:
- DllGetClassObject result成功後にCreateInstance entryが無い
  → ファクトリ取得後に生成へ進んでいない（エンジン側の採用条件）。
- CreateInstance entry aggregation=1 かつ hr=CLASS_E_NOAGGREGATION
  → 集約要求への未対応が原因（現行は集約を一律拒否）。
- QI FAIL（unknown riid）→ 未実装インターフェース要求。GUIDで特定。
- CreateInstance成功後にGetRegistrationProperties/Initializeが無い
  → 生成後の申告・初期化段階の問題。
- Is*FormatSupported result が形式拒否 → 要求形式（entry行）が材料。
- Initialize/LockForProcessまで進んで無音 → 生成は成功、形式・
  ゲイン・経路側の問題に絞れる。
