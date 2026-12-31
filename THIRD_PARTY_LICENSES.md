# Third-Party Licenses / 第三者コンポーネント表示

TVVSM 本体は GNU Affero General Public License v3.0（AGPLv3）です
（全文は同梱の `LICENSE`。取得元: https://www.gnu.org/licenses/agpl-3.0.txt ）。

TVVSM は以下の第三者コンポーネントを利用しています。各コンポーネントは
それぞれのライセンスの下にあり、著作権は各権利者に帰属します。
本書は表示のための一覧です。ライセンス全文は各コンポーネントの上流配布物・
同梱ライセンスファイルを確認してください（末尾の「要最終確認」も参照）。

## 一覧

| コンポーネント | バージョン | 選択したライセンス | 用途・備考 |
|---|---|---|---|
| JUCE | 8.0.12 | AGPLv3（JUCEのAGPLv3選択） | アプリの土台。TVVSM本体のAGPLv3表記はこの選択に基づく |
| Steinberg ASIO SDK | （JUCE経由） | GPLv3（GPLv3選択） | ASIO対応。商標表記は下記。個別のASIOライセンス契約は結ばず、GPLv3側の条件で利用する |
| Steinberg VST 3 SDK | （JUCE経由） | MIT | VST3プラグインの読み込み（ホスト側）。著作権表示とMITライセンス文を残す |
| Rubber Band Library | v4.0.0 | GPLv3（GPL選択） | 速度・音程変換（プレイヤー部） |
| KissFFT | （Rubber Band同梱） | BSD系 | Rubber Band内で使うFFT |
| OBS Studio（obs-studio）ヘッダ | 30.2.3 | GPLv2以降（GPL系として扱う） | OBSプラグイン（配信バス受け口）のビルドに公式ヘッダを利用。プラグインDLLはOBSプロセス内で動作するため、GPL系の条件が及ぶものとして厚めに表示する（要最終確認） |
| MP3再生部 | （JUCE同梱） | JUCEのライセンス下（AGPLv3選択に含む） | MP3ファイル再生。関連特許は期限切れとされるが、表示は厚めに残す（要最終確認） |
| FLAC | （JUCE同梱） | BSD系 | FLACファイル再生 |
| Ogg Vorbis | （JUCE同梱） | BSD系 | Ogg Vorbisファイル再生 |
| zlib | （JUCE同梱） | zlibライセンス | 圧縮 |
| libpng | （JUCE同梱） | libpngライセンス | PNG画像 |
| libjpeg | （JUCE同梱） | Independent JPEG Groupライセンス | JPEG画像 |
| HarfBuzz | （JUCE同梱） | Old MIT系 | 文字表示（シェーピング） |
| SheenBidi | （JUCE同梱） | Apache License 2.0 | 文字方向処理 |

上記のほか、JUCE同梱の細部コンポーネント（画像・フォント・音声まわり等）が
JUCE経由で含まれる場合があります。それらはJUCEの配布物に含まれる
ライセンス表示に従います。

Windows API / WASAPI / COM はWindows標準機能の利用であり、Microsoftの
コードを配布物に同梱するものではありません。

利用者が読み込むVST3プラグイン自体はTVVSMが配布するものではなく、
各プラグインのメーカー・配布元の条件に従います。

## 商標表示

ASIO is a registered trademark of Steinberg Media Technologies GmbH.
VST is a registered trademark of Steinberg Media Technologies GmbH.

TVVSM は Steinberg Media Technologies GmbH とは関係ありません。
「VST3プラグイン対応」は対応規格の説明であり、製品名・ロゴとしての
使用ではありません。

## OBSプラグイン部について（厚めの表示）

OBSプラグイン（「TVVSM 配信バス」ソース）は、obs-studio 30.2.3 の
公式ヘッダを用いてビルドされ、OBS Studio のプロセス内で動作します。
obs-studio は GPLv2以降（GPL系）のライセンスです。そのため本プラグイン部は
GPL系の条件が及ぶものとして扱い、ソースはTVVSM本体とあわせて
AGPLv3／GPL系の条件で公開します。最終的な表記の形は公開前に再確認します
（要最終確認）。

## MP3再生部について（厚めの表示）

MP3再生はJUCE同梱の実装を有効化して利用しており、JUCEのライセンス
（本プロジェクトではAGPLv3選択）の下にあります。MP3関連特許は
期限切れとされていますが、念のため本表示を残します。
同梱実装の正確な表示文は公開前に再確認します（要最終確認）。

## 配布サイト表記用文面（コピペ用）

### 短い版（BOOTH概要・Discord案内の末尾など）

```text
TVVSM は AGPLv3 のオープンソースです。JUCE（AGPLv3）、ASIO SDK（GPLv3）、
VST 3 SDK（MIT）、Rubber Band（GPLv3）、OBS Studioヘッダ（GPL系）等を
利用しています。詳細は同梱の THIRD_PARTY_LICENSES.md をご覧ください。
ASIO is a registered trademark of Steinberg Media Technologies GmbH.
VST is a registered trademark of Steinberg Media Technologies GmbH.
```

### 長い版（GitHub Releases・BOOTH説明の詳細欄など）

```text
ライセンス: TVVSM 本体は GNU Affero General Public License v3.0（AGPLv3）です。
改造・派生版・改良版の商用販売は、AGPLv3の条件に従う範囲で歓迎します。
公式を装った配布はしないでください。

第三者コンポーネント: JUCE 8.0.12（AGPLv3選択）、Steinberg ASIO SDK（GPLv3選択）、
Steinberg VST 3 SDK（MIT）、Rubber Band Library v4.0.0（GPLv3選択）＋KissFFT（BSD系）、
OBS Studio 30.2.3 ヘッダ（GPLv2以降。OBSプラグインはOBSプロセス内で動作するため
GPL系として扱います）、MP3再生部（JUCE同梱、JUCEのライセンス下）、
FLAC／Ogg Vorbis（BSD系）、zlib／libpng／libjpeg／HarfBuzz／SheenBidi 等
（JUCE同梱分）。詳細と要最終確認事項は同梱の THIRD_PARTY_LICENSES.md をご覧ください。

ASIO is a registered trademark of Steinberg Media Technologies GmbH.
VST is a registered trademark of Steinberg Media Technologies GmbH.
```

## 要最終確認（公開前に潰す項目）

- OBSプラグイン部のライセンス表記の最終形（GPLv2以降のヘッダ利用＋
  OBSプロセス内動作という形での表示の厚さ・置き場所）。
- MP3再生部（JUCE同梱実装）の正確な表示文。
- ASIO SDK／VST 3 SDK の正確なバージョン（JUCE 8.0.12 同梱分）と、
  各ライセンス全文ファイルのリポジトリ同梱要否。
- JUCE同梱の細部コンポーネント一覧（zlib／libpng／libjpeg／HarfBuzz／
  SheenBidi 以外の同梱分がないか）を、最新版ソースの有効化フラグで再確認。
- 同梱フォント・画像・音声素材の有無と権利。


## VST®／ASIO®ロゴ素材（v0.64.19）

About窓・README・MANUALに表示するロゴは、Steinberg公式SDK配布物から
取得した公式artworkを無改変で使用しています（等比拡縮のみ）。

- `Assets/VST_Compatible_Logo_Steinberg_with_TM.png`
  SHA-256: `fdf4f96b7a8bc1f53f0d2c167a27ac5fac00f29ff4a7bc3eaad851ad4be10f35`
- `Assets/ASIO-compatible-logo-Steinberg-TM-BW.png`
  SHA-256: `5b5c4aae4baeaed70da70966713e1dbd255977649f37df4c503752f2207a5c86`

VST is a registered trademark of Steinberg Media Technologies GmbH.
ASIO is a registered trademark of Steinberg Media Technologies GmbH.
