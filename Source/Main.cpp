// Windowsのmin/maxマクロがstd::min/std::maxを壊すのを防ぐ(v0.46.1)。
// objidl.h等を後からincludeするため、JUCEヘッダより前に定義する。
#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <JuceHeader.h>
#include <atomic>
#include <functional>
#include <thread>
#include <map>
#include <set>
#include <tuple>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <rubberband/RubberBandStretcher.h> // v0.49 速度/音程変換

// バージョン表示の正(v0.49)。以前はgetApplicationVersion()に
// 0.45.1が固定されたまま更新されず、CMakeを上げてもタイトルが
// 古いままだった。ここ1か所だけを更新すれば全窓に反映される。
static constexpr const char* kAppVersion = "0.64.12";

// ===== UIテーマ(v0.29、v0.38で洗練): 濃紺+シアン/紫、ポップだが
// チープでない質感。色の意味は全画面で統一する:
//   M=赤 / SOLO=アンバー / DIRECT=ティール / 警告=黄・赤
//   フェーダーレイヤー: 耳=シアン / 配=紫 / VC=緑(選択中ボタン・
//   ストリップ上端が同じ色になり、今どの量を触って
//   いるか一目で分かる)。補助操作は控えめ、主操作だけ明るく。
namespace ui
{
    // 色テーマ(v0.57 たみ指定): 現状(濃紺)/黄緑/オレンジ/桜ピンクの
    // 4種。基調色と汎用アクセントだけを切り替え、ON/状態の色分け
    // (耳=シアン/配=紫/VC=緑/M=赤/SOLO=アンバー/DIRECT=ティール/
    // 警告=黄)は全テーマで今のまま固定する。テーマを変えても
    // 「何がONか」の読み方は変わらないようにするため。
    // 基調色はapplyTheme()で書き換えるのでconstにしない。
    inline juce::Colour bg       { 0xff0e1728 }; // ベース
    inline juce::Colour bgDeep   { 0xff081020 };
    inline juce::Colour panel    { 0xff182740 }; // カード
    inline juce::Colour panelHi  { 0xff21365a };
    inline juce::Colour panelSoft{ 0xff131f36 }; // 補助カード(控えめ)
    inline juce::Colour inset    { 0xff0a1322 }; // メーター等の凹み
    inline juce::Colour border   { 0xff2e4a6e };
    inline juce::Colour borderSoft{ 0xff223857 };
    inline juce::Colour text     { 0xffeaf3fd };
    inline juce::Colour muted    { 0xffa3b9d1 };
    inline juce::Colour button   { 0xff263d5c };
    inline juce::Colour buttonOn { 0xff1d86c4 }; // 汎用ON(状態色でないもの)
    inline juce::Colour accent   { 0xff38c6ee }; // 汎用アクセント(選択枠/フォーカス等)
    // 状態色(全テーマ固定)
    inline const juce::Colour cyan     { 0xff38c6ee }; // 耳レイヤー
    inline const juce::Colour violet   { 0xffa07dff }; // 配レイヤー
    inline const juce::Colour green    { 0xff3ddc8e }; // VCレイヤー
    inline const juce::Colour teal     { 0xff2dd4bf }; // DIRECT
    inline const juce::Colour amber    { 0xffffa726 }; // SOLO
    inline const juce::Colour red      { 0xffe5484d }; // ミュート/危険
    inline const juce::Colour yellow   { 0xffffd54a }; // 警告
    inline constexpr int themeCount = 4;
    inline const char* themeNames[themeCount] = {
        "現状（濃紺）", "黄緑", "オレンジ", "桜ピンク" };
    struct ThemePalette
    {
        juce::uint32 bg, bgDeep, panel, panelHi, panelSoft, inset;
        juce::uint32 border, borderSoft, text, muted;
        juce::uint32 button, buttonOn, accent;
    };
    inline const ThemePalette themePalettes[themeCount] = {
        // 0 現状(濃紺+シアン): v0.56までの色そのまま
        { 0xff0e1728, 0xff081020, 0xff182740, 0xff21365a, 0xff131f36, 0xff0a1322,
          0xff2e4a6e, 0xff223857, 0xffeaf3fd, 0xffa3b9d1,
          0xff263d5c, 0xff1d86c4, 0xff38c6ee },
        // 1 黄緑: ダークグレー基調+黄緑アクセント少量(文字全部は黄緑にしない)
        { 0xff16191b, 0xff0e1012, 0xff23282b, 0xff30373b, 0xff1c2023, 0xff101315,
          0xff4c5a4c, 0xff37413a, 0xfff2f5ec, 0xffb9c4ad,
          0xff303a32, 0xff5c9440, 0xffa8e063 },
        // 2 オレンジ: 暖かいダークブラウン基調+オレンジ
        { 0xff1b1410, 0xff120d0a, 0xff2b2119, 0xff3b2d21, 0xff231b15, 0xff150f0b,
          0xff5f4832, 0xff443527, 0xfffdf3e7, 0xffd9c0a6,
          0xff3e3023, 0xffc96a1e, 0xffff9f43 },
        // 3 桜ピンク: 暗いプラム基調+桜色(白ベースだと目が痛く
        // チープになりやすいため、桜色はアクセントと面の色味で出す)
        { 0xff24161e, 0xff180e14, 0xff36212d, 0xff472f3d, 0xff2c1b25, 0xff1a1016,
          0xff6b465a, 0xff4e3342, 0xfffdeef5, 0xffe4b8cb,
          0xff48303e, 0xffc75b8a, 0xffff9ec7 },
    };
    inline int clampTheme (int idx)
    { return idx < 0 ? 0 : idx >= themeCount ? themeCount - 1 : idx; }
    inline void applyTheme (int idx)
    {
        const auto& t = themePalettes[clampTheme (idx)];
        bg = juce::Colour (t.bg);           bgDeep = juce::Colour (t.bgDeep);
        panel = juce::Colour (t.panel);     panelHi = juce::Colour (t.panelHi);
        panelSoft = juce::Colour (t.panelSoft); inset = juce::Colour (t.inset);
        border = juce::Colour (t.border);   borderSoft = juce::Colour (t.borderSoft);
        text = juce::Colour (t.text);       muted = juce::Colour (t.muted);
        button = juce::Colour (t.button);   buttonOn = juce::Colour (t.buttonOn);
        accent = juce::Colour (t.accent);
    }
    inline const float cardRadius = 12.0f;    // カードの角丸(統一)
    inline const float controlRadius = 8.0f;  // 部品の角丸(統一)
    // 文字階層(v0.38): サイズ/太さはこの6段だけを使う。1080p/24インチ/
    // 60cmで読める下限を本文17ptとし、名前入力・数値・ラベル・ボタンで
    // 同じ段は同じ大きさにする(部品ごとに勝手な大きさにしない)。
    inline juce::FontOptions fontTitle()     { return { 20.0f, juce::Font::bold }; }
    inline juce::FontOptions fontDevice()    { return { 22.0f, juce::Font::bold }; } // v0.41 デバイス名は一番大きく
    inline juce::FontOptions fontChannelName() { return { 26.0f, juce::Font::bold }; } // v0.55 名前欄は一番大きく(たみ指定)
    inline juce::FontOptions fontHeading()   { return { 18.0f, juce::Font::bold }; }
    inline juce::FontOptions fontBody()      { return juce::FontOptions (17.0f); }
    inline juce::FontOptions fontBodyBold()  { return { 17.0f, juce::Font::bold }; }
    inline juce::FontOptions fontSmall()     { return juce::FontOptions (15.0f); }
    inline juce::FontOptions fontSmallBold() { return { 15.0f, juce::Font::bold }; }
    inline juce::FontOptions fontCaption()   { return juce::FontOptions (13.0f); }
    inline juce::FontOptions fontCaptionBold(){ return { 13.0f, juce::Font::bold }; }
    inline juce::FontOptions fontNote()      { return juce::FontOptions (20.0f); } // v0.45 説明文は大きく
    // レイヤー色(0=耳 1=配 2=VC)
    inline juce::Colour layerColour (int layer)
    { return layer == 0 ? cyan : layer == 2 ? green : violet; }
    // 影+グラデーション+上端ハイライト付きカード。質感を全画面で揃える
    inline void drawCard (juce::Graphics& g, juce::Rectangle<float> r,
                          juce::Colour top, juce::Colour bottom,
                          juce::Colour edge, float edgeWidth = 1.0f)
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f), cardRadius);
        juce::ColourGradient grad (top, r.getX(), r.getY(),
                                   bottom, r.getX(), r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (r, cardRadius);
        g.setColour (juce::Colours::white.withAlpha (0.06f)); // 上端の光
        g.fillRoundedRectangle (r.withHeight (juce::jmin (18.0f, r.getHeight() * 0.3f))
                                    .reduced (2.0f, 1.0f), cardRadius - 2.0f);
        g.setColour (edge);
        g.drawRoundedRectangle (r.reduced (0.5f), cardRadius, edgeWidth);
    }
}

class MixerLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MixerLookAndFeel() { refreshThemeColours(); }
    // テーマ切替時にLookAndFeel側の色を貼り直す(v0.57)。
    // 描画コードはui::の現在値を直接読むが、setColourで部品へ
    // 渡した分はここを呼び直さないと古い色のまま残る。
    void refreshThemeColours()
    {
        setColour (juce::ResizableWindow::backgroundColourId, ui::bg);
        setColour (juce::DocumentWindow::textColourId, ui::text);
        setColour (juce::Label::textColourId, ui::text);
        setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::TextButton::buttonColourId, ui::button);
        setColour (juce::TextButton::buttonOnColourId, ui::buttonOn);
        setColour (juce::TextButton::textColourOffId, ui::text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        setColour (juce::ToggleButton::textColourId, ui::text);
        setColour (juce::ToggleButton::tickColourId, ui::accent);
        setColour (juce::ToggleButton::tickDisabledColourId, ui::muted);
        setColour (juce::Slider::backgroundColourId, ui::inset);
        setColour (juce::Slider::trackColourId, ui::accent);
        setColour (juce::Slider::thumbColourId, juce::Colours::white);
        setColour (juce::Slider::textBoxTextColourId, ui::text);
        setColour (juce::Slider::textBoxBackgroundColourId, ui::inset);
        setColour (juce::Slider::textBoxHighlightColourId, ui::accent.withAlpha (0.45f));
        setColour (juce::Slider::textBoxOutlineColourId, ui::border);
        setColour (juce::ComboBox::backgroundColourId, ui::inset);
        setColour (juce::ComboBox::textColourId, ui::text);
        setColour (juce::ComboBox::outlineColourId, ui::border);
        setColour (juce::ComboBox::buttonColourId, ui::button);
        setColour (juce::ComboBox::arrowColourId, ui::accent);
        setColour (juce::ComboBox::focusedOutlineColourId, ui::accent);
        setColour (juce::TextEditor::backgroundColourId, ui::inset);
        setColour (juce::TextEditor::textColourId, ui::text);
        setColour (juce::TextEditor::highlightColourId, ui::accent.withAlpha (0.45f));
        setColour (juce::TextEditor::highlightedTextColourId, juce::Colours::white);
        setColour (juce::TextEditor::outlineColourId, ui::border);
        setColour (juce::TextEditor::focusedOutlineColourId, ui::accent);
        setColour (juce::TextEditor::shadowColourId, juce::Colours::transparentBlack);
        setColour (juce::ListBox::backgroundColourId, ui::inset);
        setColour (juce::ListBox::outlineColourId, ui::border);
        setColour (juce::ListBox::textColourId, ui::text);
        setColour (juce::PopupMenu::backgroundColourId, ui::panel);
        setColour (juce::PopupMenu::textColourId, ui::text);
        setColour (juce::PopupMenu::headerTextColourId, ui::accent);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, ui::buttonOn);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::ScrollBar::backgroundColourId, ui::inset);
        setColour (juce::ScrollBar::thumbColourId, ui::border);
        setColour (juce::ScrollBar::trackColourId, ui::inset);
        setColour (juce::AlertWindow::backgroundColourId, ui::panel);
        setColour (juce::AlertWindow::textColourId, ui::text);
        setColour (juce::AlertWindow::outlineColourId, ui::border);
        setColour (juce::CaretComponent::caretColourId, ui::accent);
        setColour (juce::TabbedComponent::backgroundColourId, ui::bg);
        setColour (juce::TabbedComponent::outlineColourId, ui::border);
        setColour (juce::TabbedButtonBar::tabOutlineColourId, ui::border);
        setColour (juce::TabbedButtonBar::frontOutlineColourId, ui::accent);
        setColour (juce::TabbedButtonBar::tabTextColourId, ui::muted);
        setColour (juce::TabbedButtonBar::frontTextColourId, ui::text);
        // アイコン説明(ツールチップ v0.60.1): テーマに合わせる
        setColour (juce::TooltipWindow::backgroundColourId, ui::panel);
        setColour (juce::TooltipWindow::textColourId, ui::text);
        setColour (juce::TooltipWindow::outlineColourId, ui::border);
    }

    // アイコン説明の文字(v0.60.1 たみ指定): マウスを0.5秒静止させると
    // 出る説明文。既定の13ptは小さいため15pt太字にし、長い説明は
    // 440pxで折り返す。表示位置は既定と同じ考え方(カーソルの反対側)。
    juce::TextLayout createTooltipText (const juce::String& tip,
                                        juce::Colour colour) const
    {
        juce::AttributedString text;
        text.setJustification (juce::Justification::centredLeft);
        text.append (tip, juce::Font (juce::FontOptions (15.0f, juce::Font::bold)),
                     colour);
        juce::TextLayout layout;
        layout.createLayout (text, 440.0f);
        return layout;
    }
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText,
                                           juce::Point<int> screenPos,
                                           juce::Rectangle<int> parentArea) override
    {
        const auto layout = createTooltipText (tipText, juce::Colours::black);
        const int w = (int) (layout.getWidth() + 18.0f);
        const int h = (int) (layout.getHeight() + 10.0f);
        return juce::Rectangle<int> (
                   screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12)
                                                         : screenPos.x + 24,
                   screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6)
                                                         : screenPos.y + 6,
                   w, h)
                   .constrainedWithin (parentArea);
    }
    void drawTooltip (juce::Graphics& g, const juce::String& text,
                      int width, int height) override
    {
        const juce::Rectangle<float> bounds (0.0f, 0.0f,
                                             (float) width, (float) height);
        g.setColour (findColour (juce::TooltipWindow::backgroundColourId));
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (findColour (juce::TooltipWindow::outlineColourId));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);
        createTooltipText (text,
                           findColour (juce::TooltipWindow::textColourId))
            .draw (g, bounds.reduced (9.0f, 5.0f));
    }

    // ボタン文字も階層に合わせる(v0.38)。以前は高さ比例で最大32ptまで
    // 膨らみ、ラベルや名前入力と大きさがばらついていた。
    juce::Font getTextButtonFont (juce::TextButton& button, int buttonHeight) override
    {
        // アイコンボタン(v0.41): ボタンに対してアイコンを大きく出す
        if (button.getComponentID() == "icon")
            return juce::FontOptions (juce::jlimit (22.0f, 30.0f,
                                                    buttonHeight * 0.62f),
                                      juce::Font::bold);
        // 表下部プレイヤー(v0.50で約2/3、v0.51でA/Bは大きく)。
        // miniIconの文字はA/Bだけ(他は図形描画)なので大きくてよい。
        // A/B(v0.52.2 たみ指定): 一時停止アイコンくらいの大きさに。
        // アイコン高はボタン高の約6割で、文字はキャップ高がその
        // くらいになるようフォント高をボタン高の8割強にする。
        if (button.getComponentID() == "abButton")
            return juce::FontOptions (juce::jlimit (24.0f, 36.0f,
                                                    buttonHeight * 0.86f),
                                      juce::Font::bold);
        // レイヤー名(v0.58.1): 自分で付けた名前が細いレール
        // (ボタン幅約68px)で切れないよう、文字幅を測って縮める。
        if (button.getComponentID() == "layerName")
        {
            float size = juce::jlimit (15.0f, 22.0f, buttonHeight * 0.50f);
            const float avail = juce::jmax (20.0f, button.getWidth() - 14.0f);
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText (juce::Font (juce::FontOptions (size, juce::Font::bold)),
                                  button.getButtonText(), 0.0f, 0.0f);
            const float w = glyphs.getBoundingBox (0, glyphs.getNumGlyphs(), true)
                                .getWidth();
            if (w > avail && w > 0.0f)
                size = juce::jmax (11.0f, size * avail / w);
            return juce::FontOptions (size, juce::Font::bold);
        }
        // FX+(v0.55): 3文字あるため幅基準で縮め、"F..."と
        // 省略表示にならないようにする(高さ基準だと切れていた)。
        if (button.getComponentID() == "stripFx")
            return juce::FontOptions (juce::jlimit (15.0f, 20.0f,
                                                    button.getWidth() * 0.36f),
                                      juce::Font::bold);
        // ストリップのアイコンボタン(v0.54): 細い列でも読める大きさ
        if (button.getComponentID() == "stripIcon")
            return juce::FontOptions (juce::jlimit (17.0f, 24.0f,
                                                    buttonHeight * 0.52f),
                                      juce::Font::bold);
        if (button.getComponentID() == "miniIcon")
            return juce::FontOptions (juce::jlimit (16.0f, 22.0f,
                                                    buttonHeight * 0.58f),
                                      juce::Font::bold);
        return juce::FontOptions (juce::jlimit (15.0f, 18.0f, buttonHeight * 0.42f),
                                  juce::Font::bold);
    }
    juce::Font getLabelFont (juce::Label& label) override
    {
        // v0.38: 明示フォントはそのまま使う(以前の+3pt上乗せが、
        // ラベルだけ大きく見えるばらつきの原因だった)。
        const auto f = label.getFont();
        if (f.getHeight() > 0.0f
            && f.getHeight() != juce::FontOptions().getHeight())
            return f;
        return ui::fontBody();
    }
    juce::Font getComboBoxFont (juce::ComboBox& box) override
    {
        // デバイス選択欄(v0.41)は一番大きい段。他のコンボは本文太字段。
        if (box.getComponentID() == "device") return ui::fontDevice();
        return ui::fontBodyBold();
    }
    // コンボの文字を垂直中央に(v0.40。既定だと上寄りに見えた)
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (1, 1, box.getWidth() - 30, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
        label.setJustificationType (juce::Justification::centredLeft);
    }
    juce::Font getPopupMenuFont() override { return ui::fontBody(); }
    juce::Font getMenuBarFont (juce::MenuBarComponent&, int, const juce::String&) override
    { return ui::fontBodyBold(); }
    juce::Font getTabButtonFont (juce::TabBarButton&, float) override
    { return ui::fontBodyBold(); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return ui::fontBody(); }
    // スライダーの数値欄も同じ段に揃える(v0.38)
    juce::Label* createSliderTextBox (juce::Slider& slider) override
    {
        auto* box = juce::LookAndFeel_V4::createSliderTextBox (slider);
        box->setFont (ui::fontSmallBold());
        box->setJustificationType (juce::Justification::centred);
        return box;
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool highlighted, bool down) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        const float radius = juce::jmin (ui::controlRadius, bounds.getHeight() * 0.30f);
        auto base = backgroundColour;
        if (! button.isEnabled()) base = base.withMultipliedSaturation (0.30f).darker (0.40f);
        else if (down)            base = base.darker (0.16f);
        else if (highlighted)     base = base.brighter (0.14f);
        if (! down && button.isEnabled()) // 影で浮かせる(押下時は沈む)
        {
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (bounds.translated (0.0f, 1.5f), radius);
        }
        juce::ColourGradient grad (base.brighter (0.16f), bounds.getX(), bounds.getY(),
                                   base.darker (0.16f), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bounds, radius);
        // 上端ハイライト(ガラスっぽい質感。やり過ぎない薄さ)
        g.setColour (juce::Colours::white.withAlpha (button.getToggleState() ? 0.20f : 0.09f));
        g.fillRoundedRectangle (bounds.withHeight (bounds.getHeight() * 0.42f)
                                        .reduced (1.5f, 1.0f), radius - 1.0f);
        // 点灯中の枠はボタン自身の点灯色で光らせる(M赤/SOLO黄/DIRECT等)。
        // 通常ボタンは白の薄枠、ホバーで少し明るく。
        const bool lit = button.getToggleState() && button.isEnabled();
        g.setColour (lit ? backgroundColour.brighter (0.55f).withAlpha (0.95f)
                         : down ? ui::accent.withAlpha (0.85f)
                         : juce::Colours::white.withAlpha (highlighted ? 0.32f : 0.14f));
        g.drawRoundedRectangle (bounds, radius, lit || down ? 1.8f : 1.0f);
        if (button.hasKeyboardFocus (false) && button.isEnabled())
        {
            g.setColour (ui::accent.withAlpha (0.9f));
            g.drawRoundedRectangle (bounds.expanded (1.5f), radius + 1.5f, 1.4f);
        }
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                           bool highlighted, bool /*down*/) override
    {
        const float boxSize = juce::jmin (20.0f, (float) button.getHeight() - 6.0f);
        auto box = juce::Rectangle<float> (2.0f, (button.getHeight() - boxSize) * 0.5f,
                                           boxSize, boxSize);
        g.setColour (button.getToggleState() ? ui::buttonOn : ui::inset);
        g.fillRoundedRectangle (box, 5.0f);
        g.setColour (button.getToggleState() ? ui::accent
                                             : (highlighted ? ui::muted : ui::border));
        g.drawRoundedRectangle (box.reduced (0.5f), 5.0f, 1.4f);
        if (button.getToggleState())
        {
            juce::Path tick;
            tick.startNewSubPath (box.getX() + boxSize * 0.24f, box.getCentreY());
            tick.lineTo (box.getX() + boxSize * 0.44f, box.getY() + boxSize * 0.72f);
            tick.lineTo (box.getX() + boxSize * 0.78f, box.getY() + boxSize * 0.28f);
            g.setColour (juce::Colours::white);
            g.strokePath (tick, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
        }
        g.setColour (button.isEnabled() ? ui::text : ui::muted);
        g.setFont (ui::fontBodyBold()); // v0.38 文字階層に統一
        g.drawText (button.getButtonText(),
                    button.getLocalBounds().withTrimmedLeft ((int) boxSize + 8),
                    juce::Justification::centredLeft);
    }

    // つまみをフェーダー枠の外へ出さない(v0.56 たみ指定)。
    // 従来はつまみ中心が枠の端まで行くため、最下部/最上部(横は
    // 左右端)が枠からはみ出していた。枠の長さ自体は変えず、
    // JUCE側の可動範囲(sliderBounds)を両端でつまみ半径分だけ
    // 内側へ寄せる。描画側は枠をその分だけ外へ戻して描くので、
    // つまみの端が枠の端とぴったり合う。ドラッグ位置とつまみ
    // 位置も一致したままになる。
    // v0.56.1: v0.56.0は直径分寄せていて、つまみ中心線が端の
    // 目盛り線より内側にずれていた(たみ実機指摘)。半径分に
    // 直し、目盛りはつまみ中心の可動端に置くので、中心線と
    // 目盛り線が一直線になり、つまみ端も枠端で止まる。
    juce::Slider::SliderLayout getSliderLayout (juce::Slider& slider) override
    {
        auto layout = juce::LookAndFeel_V4::getSliderLayout (slider);
        if (! slider.isBar() && (slider.isHorizontal() || slider.isVertical()))
        {
            auto& b = layout.sliderBounds;
            const float cross = (float) (slider.isVertical() ? b.getWidth()
                                                             : b.getHeight());
            const float r = juce::jmin (11.0f, cross * 0.42f);
            const int length = slider.isVertical() ? b.getHeight() : b.getWidth();
            // 極端に短いスライダーでも可動範囲が消えないようにする
            const int inset = juce::jmax (0, juce::jmin ((int) std::ceil (r),
                                                         (length - 10) / 2));
            if (slider.isVertical()) b.reduce (0, inset);
            else                     b.reduce (inset, 0);
        }
        return layout;
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        const bool vertical = style == juce::Slider::LinearVertical
                              || style == juce::Slider::LinearBarVertical;
        auto area = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
        const float track = 12.0f; // どこまで動かせるか分かる太さにする(v0.30.2)
        const float thumbR = juce::jmin (11.0f, (vertical ? width : height) * 0.42f);
        // トラックは min/maxSliderPos ではなく描画領域から引く(v0.30.2)。
        // 実機でつまみだけ見えてトラックが消えていたため、始点・終点を
        // 明示的に描く。
        juce::ignoreUnused (minSliderPos, maxSliderPos);
        // areaはつまみ中心の可動範囲(getSliderLayoutで内側へ寄せ済み)。
        // 枠はその両端からつまみ半径分だけ外まで描き、つまみの
        // 最上部/最下部(横は左右端)が枠の端で止まるようにする(v0.56)。
        const float loPos = vertical ? area.getY() - thumbR : area.getX() - thumbR;
        const float hiPos = vertical ? area.getBottom() + thumbR : area.getRight() + thumbR;
        auto trackRect = vertical
            ? juce::Rectangle<float> (area.getCentreX() - track * 0.5f, loPos,
                                      track, juce::jmax (1.0f, hiPos - loPos))
            : juce::Rectangle<float> (loPos, area.getCentreY() - track * 0.5f,
                                      juce::jmax (1.0f, hiPos - loPos), track);
        // 溝: 明るい下地→暗い内側→明るい縁、の順で背景から浮かせる
        g.setColour (ui::muted.withAlpha (0.55f));
        g.fillRoundedRectangle (trackRect.expanded (1.5f), track * 0.5f + 1.5f);
        g.setColour (ui::bgDeep);
        g.fillRoundedRectangle (trackRect, track * 0.5f);
        g.setColour (ui::muted); // トラックの縁をはっきり出す
        g.drawRoundedRectangle (trackRect.reduced (0.5f), track * 0.5f, 2.0f);
        // 速度スライダー(v0.51 たみ指定): 目盛りは付けず、1.00xの
        // 位置だけ白線を引く。範囲0.25〜2.0なので1.00xは42.857%の所。
        const bool speedSlider = slider.getComponentID() == "playerSpeed";
        // 始点・終点の目盛り（0/25/50/75/100%）。端は長く太くする。
        // 目盛りは枠の端ではなく、つまみ中心が実際に止まる位置
        // (areaの両端)に置く(v0.56.1)。端では目盛り線とつまみの
        // 中心線が一直線になる。
        for (int i = 0; ! speedSlider && i <= 4; ++i)
        {
            const float t = (float) i / 4.0f;
            const bool endTick = i == 0 || i == 4;
            const float tickLen = endTick ? 9.0f : 5.0f;
            g.setColour (endTick ? ui::text : ui::muted.withAlpha (0.8f));
            if (vertical)
            {
                const float ty = area.getBottom() - area.getHeight() * t;
                g.fillRect (juce::Rectangle<float> (trackRect.getX() - tickLen - 2.0f,
                                                    ty - (endTick ? 1.5f : 1.0f),
                                                    tickLen, endTick ? 3.0f : 2.0f));
                g.fillRect (juce::Rectangle<float> (trackRect.getRight() + 2.0f,
                                                    ty - (endTick ? 1.5f : 1.0f),
                                                    tickLen, endTick ? 3.0f : 2.0f));
            }
            else
            {
                const float tx = area.getX() + area.getWidth() * t;
                g.fillRect (juce::Rectangle<float> (tx - (endTick ? 1.5f : 1.0f),
                                                    trackRect.getY() - tickLen - 2.0f,
                                                    endTick ? 3.0f : 2.0f, tickLen));
                g.fillRect (juce::Rectangle<float> (tx - (endTick ? 1.5f : 1.0f),
                                                    trackRect.getBottom() + 2.0f,
                                                    endTick ? 3.0f : 2.0f, tickLen));
            }
        }
        // 値の範囲をシアン→紫グラデーションで塗る（最小側=シアン、最大側=紫）
        auto fill = trackRect;
        if (vertical)
            fill = fill.withTop (juce::jlimit (trackRect.getY(), trackRect.getBottom(), sliderPos));
        else
            fill = fill.withRight (juce::jlimit (trackRect.getX(), trackRect.getRight(), sliderPos));
        if (hiPos > loPos && fill.getWidth() > 0.5f && fill.getHeight() > 0.5f)
        {
            // 縦は下(最小)=シアン→上(最大)=紫。始点=終点にすると単色になる(v0.29.1)
            juce::ColourGradient grad (ui::accent,
                                       vertical ? trackRect.getCentreX() : trackRect.getX(),
                                       vertical ? trackRect.getBottom() : trackRect.getCentreY(),
                                       ui::violet,
                                       vertical ? trackRect.getCentreX() : trackRect.getRight(),
                                       vertical ? trackRect.getY() : trackRect.getCentreY(),
                                       false);
            g.saveState();
            g.reduceClipRegion (fill.toNearestInt());
            g.setGradientFill (grad);
            g.fillRoundedRectangle (trackRect, track * 0.5f);
            g.restoreState();
        }
        if (speedSlider && ! vertical)
        {
            // つまみ中心が1.00xで重なる位置。min/maxSliderPosは
            // 範囲の端ではなく二値スライダー用の値位置で、通常の
            // スライダーでは両方とも左端を指すため使えない(v0.51で
            // 白線が左端へ逃げた原因)。つまみ中心sliderPosと同じ
            // 基準(sliderRectの左端+割合×幅)で計算する。
            // つまみより先に描くので、1.00xでは上下にはみ出した
            // 部分だけ見える。
            const float cx = area.getX() + area.getWidth()
                * (float) slider.valueToProportionOfLength (1.0);
            g.setColour (juce::Colours::white);
            g.fillRect (juce::Rectangle<float> (cx - 1.25f,
                                                trackRect.getY() - 6.0f,
                                                2.5f, track + 12.0f));
        }
        if (style != juce::Slider::LinearBar && style != juce::Slider::LinearBarVertical)
        {
            const float r = juce::jmin (11.0f, (vertical ? width : height) * 0.42f);
            auto thumb = juce::Rectangle<float> (r * 2.0f, r * 2.0f)
                             .withCentre (vertical
                                              ? juce::Point<float> (area.getCentreX(), sliderPos)
                                              : juce::Point<float> (sliderPos, area.getCentreY()));
            // つまみの縁(v0.30): 影→暗い外縁→白い面→シアンの内縁→中心の溝。
            // 白丸だけだと背景に溶けて縁が消えて見えたため、輪郭を二重にする。
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            {   // 影も枠の端を越えないように切る(v0.56)
                juce::Graphics::ScopedSaveState shadowClip (g);
                g.reduceClipRegion ((vertical
                    ? juce::Rectangle<float> (thumb.getX() - 2.0f, loPos,
                                              thumb.getWidth() + 4.0f, hiPos - loPos)
                    : juce::Rectangle<float> (loPos, thumb.getY() - 2.0f,
                                              hiPos - loPos, thumb.getHeight() + 4.0f))
                                        .toNearestInt());
                g.fillEllipse (thumb.translated (0.0f, 1.5f));
            }
            juce::ColourGradient thumbGrad (juce::Colours::white,
                                            thumb.getCentreX(), thumb.getY(),
                                            juce::Colour (0xffc9d8ea),
                                            thumb.getCentreX(), thumb.getBottom(), false);
            g.setGradientFill (thumbGrad);
            if (! slider.isEnabled()) g.setColour (ui::muted);
            g.fillEllipse (thumb);
            g.setColour (ui::bgDeep); // 外縁（暗い輪郭）
            g.drawEllipse (thumb.reduced (1.0f), 2.6f);
            g.setColour (ui::accent);   // 内縁
            g.drawEllipse (thumb.reduced (3.2f), 1.8f);
            g.setColour (ui::border); // 中心の溝（フェーダーの目印）
            if (vertical)
                g.fillRect (juce::Rectangle<float> (thumb.getX() + 3.0f,
                                                    thumb.getCentreY() - 1.0f,
                                                    thumb.getWidth() - 6.0f, 2.0f));
            else
                g.fillRect (juce::Rectangle<float> (thumb.getCentreX() - 1.0f,
                                                    thumb.getY() + 3.0f,
                                                    2.0f, thumb.getHeight() - 6.0f));
        }
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox& box) override
    {
        auto bounds = juce::Rectangle<float> (0.5f, 0.5f, width - 1.0f, height - 1.0f);
        juce::ColourGradient grad (ui::panelHi, 0.0f, 0.0f,
                                   ui::inset, 0.0f, (float) height, false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bounds, ui::controlRadius);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRoundedRectangle (bounds.withHeight (bounds.getHeight() * 0.45f)
                                        .reduced (1.5f, 1.0f), ui::controlRadius - 1.0f);
        g.setColour (box.hasKeyboardFocus (true) ? ui::accent : ui::border);
        g.drawRoundedRectangle (bounds, ui::controlRadius,
                                box.hasKeyboardFocus (true) ? 1.8f : 1.1f);
        auto arrowArea = juce::Rectangle<float> ((float) buttonX, (float) buttonY,
                                                 (float) buttonW, (float) buttonH)
                             .reduced (buttonW * 0.30f, buttonH * 0.36f);
        juce::Path arrow;
        arrow.addTriangle (arrowArea.getX(), arrowArea.getY(),
                           arrowArea.getRight(), arrowArea.getY(),
                           arrowArea.getCentreX(), arrowArea.getBottom());
        g.setColour (isButtonDown ? ui::accent.darker (0.25f) : ui::accent);
        g.fillPath (arrow);
    }

    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
    {
        auto bounds = juce::Rectangle<float> (0.5f, 0.5f, width - 1.0f, height - 1.0f);
        juce::ColourGradient grad (ui::panelHi, 0.0f, 0.0f,
                                   ui::panel, 0.0f, (float) height, false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bounds, 10.0f);
        g.setColour (ui::border);
        g.drawRoundedRectangle (bounds, 10.0f, 1.2f);
    }

    void fillTextEditorBackground (juce::Graphics& g, int width, int height,
                                   juce::TextEditor&) override
    {
        juce::ColourGradient grad (ui::inset.brighter (0.25f), 0.0f, 0.0f,
                                   ui::inset, 0.0f, (float) height, false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (juce::Rectangle<float> (0.0f, 0.0f,
                                                        (float) width, (float) height),
                                ui::controlRadius);
    }
    void drawTextEditorOutline (juce::Graphics& g, int width, int height,
                                juce::TextEditor& editor) override
    {
        if (editor.isEnabled())
        {
            g.setColour (editor.hasKeyboardFocus (true) ? ui::accent : ui::border);
            g.drawRoundedRectangle (juce::Rectangle<float> (0.5f, 0.5f,
                                                            width - 1.0f, height - 1.0f),
                                    ui::controlRadius,
                                    editor.hasKeyboardFocus (true) ? 1.8f : 1.1f);
        }
    }

    // タブ(v0.38): 選択中だけ明るく下にシアンの線。非選択は控えめ。
    void drawTabButton (juce::TabBarButton& button, juce::Graphics& g,
                        bool isMouseOver, bool /*isMouseDown*/) override
    {
        auto area = button.getLocalBounds().toFloat().reduced (2.0f, 3.0f);
        const bool front = button.isFrontTab();
        if (front || isMouseOver)
        {
            juce::ColourGradient grad (front ? ui::panelHi : ui::panelSoft,
                                       area.getX(), area.getY(),
                                       front ? ui::panel : ui::panelSoft.darker (0.2f),
                                       area.getX(), area.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (area, ui::controlRadius);
            g.setColour (front ? ui::border : ui::borderSoft);
            g.drawRoundedRectangle (area.reduced (0.5f), ui::controlRadius, 1.0f);
        }
        if (front)
        {
            g.setColour (ui::accent);
            g.fillRoundedRectangle (juce::Rectangle<float> (area.getX() + 8.0f,
                                        area.getBottom() - 3.0f,
                                        area.getWidth() - 16.0f, 3.0f), 1.5f);
        }
        drawTabButtonText (button, g, isMouseOver, false);
    }
    void drawTabButtonText (juce::TabBarButton& button, juce::Graphics& g,
                            bool isMouseOver, bool /*isMouseDown*/) override
    {
        g.setColour (button.isFrontTab() ? ui::text
                     : isMouseOver ? ui::text.withAlpha (0.85f) : ui::muted);
        g.setFont (getTabButtonFont (button, (float) button.getHeight()));
        g.drawText (button.getButtonText(), button.getLocalBounds(),
                    juce::Justification::centred);
    }
    // メニューバー(v0.38): 背景は一段沈め、開いている項目だけ浮かせる
    void drawMenuBarBackground (juce::Graphics& g, int width, int height,
                                bool, juce::MenuBarComponent&) override
    {
        juce::ColourGradient grad (ui::panelSoft, 0.0f, 0.0f,
                                   ui::bgDeep, 0.0f, (float) height, false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (juce::Rectangle<float> (0.0f, 0.0f,
                                    (float) width, (float) height), ui::controlRadius);
        g.setColour (ui::borderSoft);
        g.drawRoundedRectangle (juce::Rectangle<float> (0.5f, 0.5f,
                                    width - 1.0f, height - 1.0f), ui::controlRadius, 1.0f);
    }
    void drawMenuBarItem (juce::Graphics& g, int width, int height,
                          int, const juce::String& itemText,
                          bool isMouseOverItem, bool isMenuOpen, bool,
                          juce::MenuBarComponent& bar) override
    {
        auto area = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height)
                        .reduced (3.0f, 4.0f);
        if (isMenuOpen || isMouseOverItem)
        {
            g.setColour (isMenuOpen ? ui::buttonOn.withAlpha (0.85f)
                                    : ui::button.withAlpha (0.8f));
            g.fillRoundedRectangle (area, ui::controlRadius - 2.0f);
        }
        g.setColour (isMenuOpen ? juce::Colours::white : ui::text);
        g.setFont (getMenuBarFont (bar, 0, itemText));
        g.drawText (itemText, area.toNearestInt(), juce::Justification::centred);
    }
};


// 汎用アイコンボタン(v0.57 たみ指定): アイコンにできるボタンは
// 図形描画でアイコン化し、意味はツールチップで補う。絵文字/記号
// グリフ(⚙✕＋↑↓等)は環境フォントで欠けたりチープに見えるため
// 使わない(v0.42の教訓)。FX+だけは初見配慮で文字のまま残す。
class IconButton : public juce::TextButton
{
public:
    enum class Kind { gear, mute, solo, direct, close, minus,
                      plus, refresh, sync, trash, clearAll, openWindow, power,
                      up, down, save, swap, copy, gridPlus, grid, help,
                      musicPlus, ear, stream, vc };
    explicit IconButton (Kind k) : kind (k) { setComponentID ("icon"); }
    void setKind (Kind k) { if (kind != k) { kind = k; repaint(); } }
    // 右クリックではボタンを押したことにしない(v0.64.2監査)。
    // ストリップ右クリックメニューと、削除等のボタン動作を競合させない。
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { swallowRightUp = true; return; }
        juce::TextButton::mouseDown (e);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (swallowRightUp) { swallowRightUp = false; return; }
        juce::TextButton::mouseUp (e);
    }
    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto& lf = getLookAndFeel();
        lf.drawButtonBackground (g, *this,
            findColour (getToggleState() ? buttonOnColourId : buttonColourId),
            highlighted, down);
        const auto area = getLocalBounds().toFloat();
        // フェーダーレイヤー(v0.60.1 たみ指定): アイコン+名前の二段表示。
        // 名前は自分で決められる(v0.58.1)ため文字も残す。背が低い時は
        // アイコン左・名前右の横並びにして、どちらも潰さない。
        const bool layerKind = kind == Kind::ear || kind == Kind::stream
                            || kind == Kind::vc;
        // 表/PADへ出す(v0.64.5 たみ指定): 3x3マス+文字。アイコンだけでは
        // 場所が分からなかったため、幅がある時は文字も並べる。
        const bool labelledGrid = kind == Kind::gridPlus
                               && getButtonText().isNotEmpty()
                               && area.getWidth() >= 100.0f;
        const bool layerTall = layerKind && area.getHeight() >= 42.0f;
        juce::Rectangle<float> layerNameArea;
        float cx = area.getCentreX(), cy = area.getCentreY();
        float r = juce::jmin (area.getWidth(), area.getHeight()) * 0.30f;
        if (layerTall)
        {
            const float iconH = area.getHeight() - 22.0f; // 下22pxが名前
            cy = area.getY() + iconH * 0.52f;
            r = juce::jmin (area.getWidth(), iconH) * 0.34f;
            layerNameArea = { area.getX() + 2.0f, area.getBottom() - 22.0f,
                              area.getWidth() - 4.0f, 20.0f };
        }
        else if (labelledGrid)
        {
            cx = area.getX() + 23.0f;
            r = juce::jmin (40.0f, area.getHeight()) * 0.36f;
        }
        else if (layerKind)
        {
            cx = area.getX() + 17.0f;
            r = juce::jmin (32.0f, area.getHeight()) * 0.32f;
            layerNameArea = { area.getX() + 31.0f, area.getY(),
                              area.getWidth() - 33.0f, area.getHeight() };
        }
        const float lw = juce::jmax (2.0f, r * 0.30f); // 線の太さ
        // レイヤーはOFFでも状態色(耳シアン/配紫/VC緑)で描く。
        // 色はボタンへ貼ったtextColourOffIdを読む(refreshFaderLayer)。
        const auto col = isEnabled()
            ? (getToggleState() ? juce::Colours::white
                                : layerKind ? findColour (textColourOffId)
                                            : ui::text)
            : ui::muted.withAlpha (0.6f);
        g.setColour (col);
        auto line = [&] (float x1, float y1, float x2, float y2)
        {
            g.drawLine (x1, y1, x2, y2, lw);
        };
        auto arrowHead = [&] (float x, float y, float dirX, float dirY, float sz)
        {
            juce::Path path;
            path.startNewSubPath (x, y);
            path.lineTo (x - dirX * sz - dirY * sz * 0.55f,
                         y - dirY * sz + dirX * sz * 0.55f);
            path.lineTo (x - dirX * sz + dirY * sz * 0.55f,
                         y - dirY * sz - dirX * sz * 0.55f);
            path.closeSubPath();
            g.fillPath (path);
        };
        auto arcArrow = [&] (float fromDeg, float toDeg)
        {
            juce::Path arc;
            arc.addArc (cx - r, cy - r, r * 2.0f, r * 2.0f,
                        juce::degreesToRadians (fromDeg),
                        juce::degreesToRadians (toDeg), true);
            g.strokePath (arc, juce::PathStrokeType (lw,
                juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const float a = juce::degreesToRadians (toDeg);
            const float ex = cx + r * std::sin (a), ey = cy - r * std::cos (a);
            // 接線方向(時計回り)
            arrowHead (ex, ey, std::cos (a), std::sin (a), r * 0.62f);
        };
        auto trashCan = [&] (bool withX)
        {
            line (cx - r * 1.05f, cy - r * 0.72f, cx + r * 1.05f, cy - r * 0.72f); // 蓋
            line (cx - r * 0.42f, cy - r * 1.08f, cx + r * 0.42f, cy - r * 1.08f); // 取っ手
            juce::Path body;
            body.startNewSubPath (cx - r * 0.82f, cy - r * 0.48f);
            body.lineTo (cx - r * 0.62f, cy + r * 1.05f);
            body.lineTo (cx + r * 0.62f, cy + r * 1.05f);
            body.lineTo (cx + r * 0.82f, cy - r * 0.48f);
            g.strokePath (body, juce::PathStrokeType (lw,
                juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (withX)
            {
                line (cx - r * 0.34f, cy - r * 0.05f, cx + r * 0.34f, cy + r * 0.62f);
                line (cx + r * 0.34f, cy - r * 0.05f, cx - r * 0.34f, cy + r * 0.62f);
            }
            else
            {
                line (cx - r * 0.34f, cy - r * 0.12f, cx - r * 0.28f, cy + r * 0.72f);
                line (cx + r * 0.34f, cy - r * 0.12f, cx + r * 0.28f, cy + r * 0.72f);
            }
        };
        switch (kind)
        {
            case Kind::gear:
            {
                // 設定の歯車(v0.58 たみ指定): デバイス図形(v0.57.1)は
                // 何か分からなかったため、記号文字ではなく図形描画の
                // 歯車に戻す。8枚歯+中央の穴(偶奇塗りで背景を透かす)。
                juce::Path gearPath;
                gearPath.setUsingNonZeroWinding (false);
                for (int i = 0; i < 8; ++i)
                {
                    const float a = (float) i * juce::MathConstants<float>::pi * 0.25f;
                    const float offs[6] = { -0.30f, -0.16f, -0.13f,
                                             0.13f,  0.16f,  0.30f };
                    const float rads[6] = { 0.78f, 0.78f, 1.08f,
                                            1.08f, 0.78f, 0.78f };
                    for (int j = 0; j < 6; ++j)
                    {
                        const float ang = a + offs[j];
                        const float px = cx + r * rads[j] * std::sin (ang);
                        const float py = cy - r * rads[j] * std::cos (ang);
                        if (i == 0 && j == 0) gearPath.startNewSubPath (px, py);
                        else                  gearPath.lineTo (px, py);
                    }
                }
                gearPath.closeSubPath();
                gearPath.addEllipse (cx - r * 0.38f, cy - r * 0.38f,
                                     r * 0.76f, r * 0.76f);
                g.fillPath (gearPath);
                break;
            }
            case Kind::mute:
            {
                // スピーカー+斜め線(v0.57.1 たみ指定)
                juce::Path speaker;
                speaker.startNewSubPath (cx - r * 1.05f, cy - r * 0.34f);
                speaker.lineTo (cx - r * 0.58f, cy - r * 0.34f);
                speaker.lineTo (cx + r * 0.18f, cy - r * 0.92f);
                speaker.lineTo (cx + r * 0.18f, cy + r * 0.92f);
                speaker.lineTo (cx - r * 0.58f, cy + r * 0.34f);
                speaker.lineTo (cx - r * 1.05f, cy + r * 0.34f);
                speaker.closeSubPath();
                g.fillPath (speaker);
                g.setColour (getToggleState() ? juce::Colours::white : ui::red);
                g.drawLine (cx - r * 0.92f, cy + r * 1.02f,
                            cx + r * 1.02f, cy - r * 1.02f, lw * 1.25f);
                break;
            }
            case Kind::solo:
            {
                // SOLO(v0.57.2 たみ指定): スペアナの棒グラフ風。
                // 中央の1本だけ高く明るくし「このチャンネルだけ」を示す。
                const float baseY = cy + r * 0.95f;
                const float barW = r * 0.32f, gap = r * 0.15f;
                const float heights[5] = { 0.70f, 1.20f, 1.90f, 1.35f, 0.85f };
                const float x0 = cx - (barW * 5.0f + gap * 4.0f) * 0.5f;
                for (int i = 0; i < 5; ++i)
                {
                    const float h = r * heights[i];
                    g.setColour (i == 2 ? col : col.withAlpha (0.45f));
                    g.fillRoundedRectangle (x0 + i * (barW + gap), baseY - h,
                                            barW, h, barW * 0.35f);
                }
                g.setColour (col.withAlpha (0.7f));
                g.drawLine (cx - r * 1.18f, baseY + r * 0.12f,
                            cx + r * 1.18f, baseY + r * 0.12f, lw * 0.7f);
                break;
            }
            case Kind::direct:
            {
                // DIRECT(v0.58 たみ指定): 並列回路のバイパス図。
                // 下のまっすぐな矢印が素の声の経路で、上の箱(FX)には
                // ×が付く。箱が潰れないようこのアイコンだけ1.25倍で描く。
                const float rr = r * 1.25f;
                const float bw = lw * 0.7f;
                auto pt = [&] (float x, float y)
                { return juce::Point<float> (cx + x * rr, cy + y * rr); };
                auto seg = [&] (float x1, float y1, float x2, float y2, float w)
                { g.drawLine (juce::Line<float> (pt (x1, y1), pt (x2, y2)), w); };
                // 上の分岐(FXを通る経路)
                seg (-0.85f, 0.55f, -0.85f, -0.55f, bw);
                seg (-0.85f, -0.55f, -0.5f, -0.55f, bw);
                seg ( 0.5f,  -0.55f,  0.85f, -0.55f, bw);
                seg ( 0.85f, -0.55f,  0.85f,  0.55f, bw);
                g.drawRoundedRectangle (cx - rr * 0.5f, cy - rr * 1.05f,
                                        rr * 1.0f, rr * 1.0f, rr * 0.12f, bw);
                g.setColour (getToggleState() ? juce::Colours::white : ui::red);
                seg (-0.27f, -0.82f, 0.27f, -0.28f, lw * 0.8f);
                seg ( 0.27f, -0.82f, -0.27f, -0.28f, lw * 0.8f);
                g.setColour (col);
                // 下のまっすぐな矢印(素の声)
                seg (-1.18f, 0.55f, 0.85f, 0.55f, lw * 0.9f);
                arrowHead (cx + rr * 1.22f, cy + rr * 0.55f,
                           1.0f, 0.0f, rr * 0.42f);
                for (float jx : { -0.85f, 0.85f })
                    g.fillEllipse (cx + jx * rr - rr * 0.12f,
                                   cy + rr * 0.43f, rr * 0.24f, rr * 0.24f);
                break;
            }
            case Kind::close:
                line (cx - r * 0.78f, cy - r * 0.78f, cx + r * 0.78f, cy + r * 0.78f);
                line (cx + r * 0.78f, cy - r * 0.78f, cx - r * 0.78f, cy + r * 0.78f);
                break;
            case Kind::minus:
                line (cx - r * 0.9f, cy, cx + r * 0.9f, cy);
                break;
            case Kind::plus:
                line (cx - r * 0.9f, cy, cx + r * 0.9f, cy);
                line (cx, cy - r * 0.9f, cx, cy + r * 0.9f);
                break;
            case Kind::refresh:
                arcArrow (40.0f, 330.0f);
                break;
            case Kind::sync:
            {
                // 同期(v0.58.2 たみ指定): x/yグラフのような細かい格子線の
                // 上に、少しずれた太い波を2つ重ねる(=タイミングのずれを
                // 合わせる)。ずれた方は薄く描いて主の波と区別する。
                const float gx0 = cx - r * 1.45f, gx1 = cx + r * 1.45f;
                const float gy0 = cy - r * 1.12f, gy1 = cy + r * 1.12f;
                g.setColour (col.withAlpha (0.22f));
                for (int i = 0; i <= 6; ++i)
                {
                    const float x = gx0 + (gx1 - gx0) * (float) i / 6.0f;
                    g.drawLine (x, gy0, x, gy1, lw * 0.22f);
                }
                for (int i = 0; i <= 4; ++i)
                {
                    const float y = gy0 + (gy1 - gy0) * (float) i / 4.0f;
                    g.drawLine (gx0, y, gx1, y, lw * 0.22f);
                }
                // 軸(x軸・y軸)も格子と同じ細い線(v0.58.2 たみ指定:
                // 左と下の軸線は太くしない)。波だけを太く描く。
                g.setColour (col.withAlpha (0.55f));
                g.drawLine (gx0, gy0, gx0, gy1, lw * 0.22f);
                g.drawLine (gx0, gy1, gx1, gy1, lw * 0.22f);
                // 波2つ: 同じ形で右へ0.30rずれた薄い方を先に描く
                for (int w = 0; w < 2; ++w)
                {
                    const float shift = w == 0 ? 0.30f : 0.0f;
                    juce::Path wave;
                    for (int i = 0; i <= 48; ++i)
                    {
                        const float t = (float) i / 48.0f;
                        const float px = cx + (-1.30f + 2.30f * t + shift) * r;
                        const float py = cy - std::sin (t * juce::MathConstants<float>::pi * 3.0f)
                                               * r * 0.62f;
                        if (i == 0) wave.startNewSubPath (px, py);
                        else        wave.lineTo (px, py);
                    }
                    g.setColour (w == 0 ? col.withAlpha (0.45f) : col);
                    g.strokePath (wave, juce::PathStrokeType (lw * 0.85f,
                        juce::PathStrokeType::curved,
                        juce::PathStrokeType::rounded));
                }
                break;
            }
            case Kind::trash:    trashCan (false); break;
            case Kind::clearAll: trashCan (true);  break;
            case Kind::openWindow:
            {
                g.drawRoundedRectangle (cx - r * 1.05f, cy - r * 0.55f,
                                        r * 1.65f, r * 1.55f, r * 0.22f, lw);
                line (cx - r * 0.05f, cy + r * 0.35f, cx + r * 1.05f, cy - r * 1.05f);
                arrowHead (cx + r * 1.12f, cy - r * 1.12f, 0.707f, -0.707f, r * 0.66f);
                break;
            }
            case Kind::power:
            {
                juce::Path arc;
                arc.addArc (cx - r * 0.92f, cy - r * 0.82f, r * 1.84f, r * 1.84f,
                            juce::degreesToRadians (35.0f),
                            juce::degreesToRadians (325.0f), true);
                g.strokePath (arc, juce::PathStrokeType (lw,
                    juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                line (cx, cy - r * 1.18f, cx, cy - r * 0.18f);
                break;
            }
            case Kind::up:
                line (cx - r * 0.85f, cy + r * 0.42f, cx, cy - r * 0.55f);
                line (cx, cy - r * 0.55f, cx + r * 0.85f, cy + r * 0.42f);
                break;
            case Kind::down:
                line (cx - r * 0.85f, cy - r * 0.42f, cx, cy + r * 0.55f);
                line (cx, cy + r * 0.55f, cx + r * 0.85f, cy - r * 0.42f);
                break;
            case Kind::save:
            {
                juce::Path floppy;
                floppy.startNewSubPath (cx - r, cy - r);
                floppy.lineTo (cx + r * 0.55f, cy - r);
                floppy.lineTo (cx + r, cy - r * 0.55f);
                floppy.lineTo (cx + r, cy + r);
                floppy.lineTo (cx - r, cy + r);
                floppy.closeSubPath();
                g.strokePath (floppy, juce::PathStrokeType (lw,
                    juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.drawRect (cx - r * 0.52f, cy - r, r * 1.04f, r * 0.72f, lw * 0.8f);
                g.fillRect (cx - r * 0.58f, cy + r * 0.28f, r * 1.16f, r * 0.72f);
                break;
            }
            case Kind::swap:
                line (cx - r * 1.05f, cy - r * 0.48f, cx + r * 0.82f, cy - r * 0.48f);
                arrowHead (cx + r * 1.12f, cy - r * 0.48f, 1.0f, 0.0f, r * 0.62f);
                line (cx + r * 1.05f, cy + r * 0.48f, cx - r * 0.82f, cy + r * 0.48f);
                arrowHead (cx - r * 1.12f, cy + r * 0.48f, -1.0f, 0.0f, r * 0.62f);
                break;
            case Kind::copy:
                g.drawRoundedRectangle (cx - r * 0.35f, cy - r * 1.05f,
                                        r * 1.35f, r * 1.65f, r * 0.2f, lw);
                g.drawRoundedRectangle (cx - r * 1.0f, cy - r * 0.55f,
                                        r * 1.35f, r * 1.65f, r * 0.2f, lw);
                break;
            case Kind::grid:
            case Kind::gridPlus:
            {
                // 3x3マス(v0.64.5 たみ指定): PADのマス目そのもの。
                const float cell = r * 0.58f, gap = r * 0.20f;
                const float total = cell * 3.0f + gap * 2.0f;
                for (int gy = 0; gy < 3; ++gy)
                    for (int gx = 0; gx < 3; ++gx)
                    {
                        // gridPlusは右下マスをアクセント色にして
                        // 「ここへ足す」を示す(+バッジは3x3を隠すため廃止)
                        g.setColour (kind == Kind::gridPlus && gx == 2 && gy == 2
                                         ? ui::accent : col);
                        g.fillRoundedRectangle (
                            cx - total * 0.5f + gx * (cell + gap),
                            cy - total * 0.5f + gy * (cell + gap),
                            cell, cell, r * 0.12f);
                    }
                break;
            }
            case Kind::help:
                g.setFont (juce::FontOptions (r * 2.5f, juce::Font::bold));
                g.drawText ("?", area, juce::Justification::centred);
                break;
            case Kind::musicPlus:
            {
                // 音符+プラス(曲を追加)
                line (cx + r * 0.18f, cy - r * 1.05f, cx + r * 0.18f, cy + r * 0.55f);
                juce::Path beam;
                beam.startNewSubPath (cx + r * 0.18f, cy - r * 1.05f);
                beam.quadraticTo (cx + r * 0.95f, cy - r * 0.85f,
                                  cx + r * 0.88f, cy - r * 0.18f);
                beam.quadraticTo (cx + r * 0.62f, cy - r * 0.55f,
                                  cx + r * 0.18f, cy - r * 0.55f);
                beam.closeSubPath();
                g.fillPath (beam);
                g.fillEllipse (cx - r * 0.72f, cy + r * 0.38f, r * 0.95f, r * 0.72f);
                g.setColour (ui::accent);
                const float px = cx - r * 0.95f, py = cy - r * 0.72f;
                g.drawLine (px - r * 0.34f, py, px + r * 0.34f, py, lw);
                g.drawLine (px, py - r * 0.34f, px, py + r * 0.34f, lw);
                break;
            }
            case Kind::ear:
            {
                // 耳(v0.60.1): 外側のC字と内側のうずまき。名前と
                // 説明文(0.5秒静止)でも補う。
                auto pt = [&] (float x, float y)
                { return juce::Point<float> (cx + x * r, cy + y * r); };
                juce::Path outer;
                outer.startNewSubPath (pt (0.55f, -0.78f));
                outer.cubicTo (pt (-0.15f, -1.25f), pt (-1.05f, -0.55f),
                               pt (-0.88f, 0.25f));
                outer.cubicTo (pt (-0.78f, 0.85f), pt (-0.05f, 0.72f),
                               pt (0.18f, 1.08f));
                g.strokePath (outer, juce::PathStrokeType (lw,
                    juce::PathStrokeType::curved,
                    juce::PathStrokeType::rounded));
                juce::Path inner;
                inner.startNewSubPath (pt (0.28f, -0.45f));
                inner.cubicTo (pt (-0.25f, -0.72f), pt (-0.58f, -0.28f),
                               pt (-0.42f, 0.18f));
                inner.cubicTo (pt (-0.32f, 0.48f), pt (0.12f, 0.42f),
                               pt (0.02f, 0.72f));
                g.strokePath (inner, juce::PathStrokeType (lw * 0.85f,
                    juce::PathStrokeType::curved,
                    juce::PathStrokeType::rounded));
                break;
            }
            case Kind::stream:
            {
                // 配信(v0.60.1): 配信画面+再生三角+スタンド
                g.drawRoundedRectangle (cx - r * 1.25f, cy - r * 0.92f,
                                        r * 2.5f, r * 1.7f, r * 0.25f, lw);
                juce::Path play;
                play.startNewSubPath (cx - r * 0.32f, cy - r * 0.55f);
                play.lineTo (cx - r * 0.32f, cy + r * 0.31f);
                play.lineTo (cx + r * 0.48f, cy - r * 0.12f);
                play.closeSubPath();
                g.fillPath (play);
                line (cx, cy + r * 0.78f, cx, cy + r * 1.02f);
                line (cx - r * 0.55f, cy + r * 1.08f,
                      cx + r * 0.55f, cy + r * 1.08f);
                break;
            }
            case Kind::vc:
            {
                // VC(v0.60.1): 吹き出し2つ(奥は薄く、手前は点3つ)
                g.setColour (col.withAlpha (0.5f));
                g.drawRoundedRectangle (cx - r * 0.15f, cy - r * 1.05f,
                                        r * 1.4f, r * 1.0f, r * 0.35f,
                                        lw * 0.85f);
                g.setColour (col);
                const juce::Rectangle<float> front (cx - r * 1.25f,
                                                    cy - r * 0.55f,
                                                    r * 1.8f, r * 1.17f);
                // 奥の吹き出しと重なる部分を背景色で隠してから描く
                g.setColour (findColour (getToggleState() ? buttonOnColourId
                                                           : buttonColourId));
                g.fillRoundedRectangle (front, r * 0.35f);
                g.setColour (col);
                g.drawRoundedRectangle (front, r * 0.35f, lw);
                juce::Path tail;
                tail.startNewSubPath (cx - r * 0.75f, cy + r * 0.60f);
                tail.lineTo (cx - r * 0.85f, cy + r * 1.08f);
                tail.lineTo (cx - r * 0.25f, cy + r * 0.62f);
                tail.closeSubPath();
                g.fillPath (tail);
                for (float dx : { -0.72f, -0.35f, 0.02f })
                    g.fillEllipse (cx + dx * r - r * 0.13f,
                                   cy - r * 0.02f - r * 0.13f,
                                   r * 0.26f, r * 0.26f);
                break;
            }
        }
        if (labelledGrid)
        {
            g.setColour (col);
            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            g.drawText (getButtonText(),
                        juce::Rectangle<float> (area.getX() + 42.0f, area.getY(),
                                                area.getWidth() - 44.0f,
                                                area.getHeight()).toNearestInt(),
                        juce::Justification::centredLeft, true);
        }
        if (layerKind)
        {
            // 名前(自分で決めた名前 v0.58.1)。長い名前は幅に合わせて
            // 縮める(8文字上限)。既定名は17pt太字で読める大きさ。
            const auto name = getButtonText();
            float size = layerTall ? 17.0f : 15.0f;
            const float avail = juce::jmax (16.0f, layerNameArea.getWidth());
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText (
                juce::Font (juce::FontOptions (size, juce::Font::bold)),
                name, 0.0f, 0.0f);
            const float w = glyphs.getBoundingBox (0, glyphs.getNumGlyphs(),
                                                   true).getWidth();
            if (w > avail && w > 0.0f)
                size = juce::jmax (8.0f, size * avail / w); // 8文字でも切らない
            g.setColour (col);
            g.setFont (juce::FontOptions (size, juce::Font::bold));
            g.drawText (name, layerNameArea.toNearestInt(),
                        juce::Justification::centred, true);
        }
    }
private:
    Kind kind;
    bool swallowRightUp = false;
};

// FX+等の文字ボタン用。右クリックでは押したことにしない(v0.64.2監査)。
class StripTextButton : public juce::TextButton
{
public:
    explicit StripTextButton (const juce::String& text) : juce::TextButton (text) {}
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { swallowRightUp = true; return; }
        juce::TextButton::mouseDown (e);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (swallowRightUp) { swallowRightUp = false; return; }
        juce::TextButton::mouseUp (e);
    }
private:
    bool swallowRightUp = false;
};

// フェーダーレイヤーボタン(v0.60.1 たみ指定): アイコン+名前の二段
// 表示にし、名前は自分で決められるままにする(v0.58.1)。右クリックは
// レイヤー切替に使わず、名前変更メニューを開く(左クリックだけ切替)。
class LayerNameButton : public IconButton
{
public:
    explicit LayerNameButton (IconButton::Kind k) : IconButton (k)
    { setComponentID ("layerName"); }
    std::function<void (juce::Point<int>)> onRightClick;
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            swallowUp = true;
            if (onRightClick) onRightClick (e.getScreenPosition());
            return; // 右クリックでレイヤーを切り替えない
        }
        IconButton::mouseDown (e);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (swallowUp) { swallowUp = false; return; }
        IconButton::mouseUp (e);
    }
private:
    bool swallowUp = false;
};

class PluginEditorWindow : public juce::DocumentWindow
{
public:
    // エフェクト窓からも表/PADへ出せる(v0.64.5 たみ指定)。後から
    // PADに入れたくなった時にFX+一覧へ戻らなくて済むよう、下部に
    // 3x3マスのボタンを付ける。戻り値は結果メッセージ。
    PluginEditorWindow (juce::AudioPluginInstance& plugin,
                        std::function<juce::String()> onAddToPad)
        : DocumentWindow (plugin.getName(), ui::bg, DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        struct Content : public juce::Component
        {
            std::unique_ptr<juce::AudioProcessorEditor> editor;
            IconButton padButton { IconButton::Kind::gridPlus };
            juce::Label statusLabel;
            Content (juce::AudioProcessorEditor* ed,
                     std::function<juce::String()> onAdd)
                : editor (ed)
            {
                if (editor != nullptr) addAndMakeVisible (*editor);
                padButton.setButtonText (juce::String::fromUTF8 ("表/PADへ出す"));
                padButton.setTooltip (juce::String::fromUTF8 (
                    "このFXのON/OFFボタンを表のクイックボタンとPADへ出す"));
                padButton.onClick = [this, onAdd]
                {
                    if (onAdd) statusLabel.setText (onAdd(),
                                                    juce::dontSendNotification);
                };
                addAndMakeVisible (padButton);
                addAndMakeVisible (statusLabel);
                const int w = editor != nullptr ? juce::jmax (460, editor->getWidth()) : 460;
                const int h = (editor != nullptr ? editor->getHeight() : 60) + 44;
                setSize (w, h);
            }
            void resized() override
            {
                auto area = getLocalBounds();
                auto bar = area.removeFromBottom (44).reduced (6, 4);
                padButton.setBounds (bar.removeFromLeft (160));
                statusLabel.setBounds (bar);
                if (editor != nullptr) editor->setBounds (area);
            }
        };
        auto* editor = plugin.createEditorIfNeeded();
        const bool resizable = editor != nullptr && editor->isResizable();
        setContentOwned (new Content (editor, std::move (onAddToPad)), true);
        setResizable (resizable, false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }
};

enum class SlotKind { vst, gain, gate, eq, comp, limiter, noise, deesser, reverb, delay,
                      saturation, telephone, expander, beep, pitch, popguard, monoPhase,
                      chorus, robot, tremolo };
struct PluginSlot
{
    int id = 0; // クイックボタンの対象特定用（並び替え・削除に影響されない）
    SlotKind kind = SlotKind::vst;
    juce::String builtinName;
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    std::unique_ptr<PluginEditorWindow> editor;
    std::unique_ptr<juce::DocumentWindow> builtinEditor;
    std::atomic<bool> bypassed { false };
    std::atomic<bool> clearPending { false }; // OFF時に残響/遅延バッファを消す予約（音声スレッドで実行）
    std::atomic<bool> beepRestartPending { false }; // BEEP押下開始: 音声スレッドで立ち上がりランプを0からやり直す予約(v0.28.1)
    void setBypassed (bool b)
    {
        if (b && ! bypassed.load()
            && (kind == SlotKind::delay || kind == SlotKind::reverb
                || kind == SlotKind::chorus || kind == SlotKind::pitch))
            clearPending.store (true); // 止めたら途中の音も消す（再度ONで古い音が鳴らない）
        if (! b && bypassed.load() && kind == SlotKind::beep)
            beepRestartPending.store (true); // 押すたびに5msランプが効くようにする
        bypassed.store (b);
    }
    void clearTailBuffers() // 音声スレッド専用
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            std::fill (delayBuf[ch].begin(), delayBuf[ch].end(), 0.0f);
            for (int i = 0; i < 8; ++i)
            { std::fill (combBuf[ch][i].begin(), combBuf[ch][i].end(), 0.0f); combLp[ch][i] = 0.0f; }
            for (int i = 0; i < 4; ++i)
                std::fill (apBuf[ch][i].begin(), apBuf[ch][i].end(), 0.0f);
            wetLp[ch] = 0.0f;
        }
    }
    std::atomic<bool> momentary { false }; // true=アンラッチ(押している間だけ有効) false=ラッチ
    // 行き先パターン(v0.64.8 たみ指定): 耳/配信/VCの複数に掛けるFXは
    // バスごとの連携コピーとして置き、同じlinkIdで束ねる(0=単独/共通)。
    // 1つの実体を複数バスで使い回すとディレイ等の状態がバス数分進んで
    // しまうため、コピー同士の設定・ON/OFFを同期する方式にした。
    // PADは連携コピー全部を対象にした1ボタンになる。
    int linkId = 0;
    // 連携同期の前回値(UIスレッド専用)。どれか1つのコピーが前回値と
    // 違ったら、その値を他のコピーへ写す。
    // EQプリセット(v0.64.2): ゲーム別などにEQ設定(params[0..32])を
    // 名前付きで複数持ち、EQ窓/クイックボタンで切り替える。UIスレッド
    // だけが触る(音声側はparamsのatomicだけを読む)。
    struct EqPreset { juce::String name; std::array<float, 33> values {}; };
    std::vector<EqPreset> eqPresets; // kind==eqの時だけ使う(最大32件)
    int eqPresetIndex = -1; // 適用中プリセット。-1=手動調整/未選択
    // 開いているEQ窓への同期通知(v0.64.2監査)。クイック/ホットキー/
    // スマホで切り替えた時、EQ窓の古い表示で上書き・削除させない。
    std::function<void()> eqEditorSync;
    std::function<void()> builtinEditorSync; // 再表示時に表示を合わせる(v0.64.8監査)
    // 連携同期の前回値(UIスレッド専用、v0.64.8)。どれか1つのコピーが
    // 前回値と違ったら、その値を他のコピーへ写す。
    bool linkSnapshotValid = false;
    std::array<float, 40> linkParams {};
    bool linkBypassed = false, linkMomentary = false;
    int linkEqPresetIndex = -2;
    std::vector<EqPreset> linkEqPresets;
    juce::MemoryBlock linkVstState;
    juce::MemoryBlock linkPendingVstState; // 安定確認中のVST状態(v0.64.8監査)
    int linkPendingVstCount = 0;
    // 標準FXパラメータ (kindごとに意味が変わる)
    std::array<std::atomic<float>, 40> params {};
    float env = 0.0f;
    float smoothedGain = 1.0f;
    struct BQState { float x1=0,x2=0,y1=0,y2=0; };
    std::array<std::array<BQState, 30>, 2> bqState {};
    float noiseFloor = 0.001f;
    std::vector<float> delayBuf[2];
    int delayPos = 0;
    std::vector<float> combBuf[2][8];
    int combPos[2][8] = {};
    float combLp[2][8] = {};
    std::vector<float> apBuf[2][4];
    int apPos[2][4] = {};
    float lfoPhase = 0.0f;
    float wetLp[2] = {};
    float pitchPhase = 0.0f; // pitch変更のタップ位置 0..1
    float formantPhase = 0.0f; // フォルマント側タップ位置 0..1
    float popLp[2] = {}; float midLp[2] = {}; // 破裂音・息の抑制の帯域分割用
    float auxEnv = 0.0f; float auxGain = 1.0f; float auxGain2 = 1.0f;
    juce::String displayName() const
    { return kind == SlotKind::vst && plugin != nullptr ? plugin->getName() : builtinName; }
    int latencySamples() const
    { return kind == SlotKind::vst && plugin != nullptr ? plugin->getLatencySamples()
           : kind == SlotKind::pitch ? 1024 : 0; } // pitchは窓の半分ほど遅れる
};


class SpectrumComponent : public juce::Component, private juce::Timer
{
public:
    SpectrumComponent() { bandDb.fill (-60.0f); peakDb.fill (-60.0f); startTimerHz (30); }
    void pushSamples (const float* data, int num)
    {
        if (! active.load()) return; // v0.33: 非表示時は音声側でも触らない
        for (int i = 0; i < num; ++i)
        {
            fifo[(size_t) fifoIndex++] = data[i];
            if (fifoIndex >= fftSize) { fifoIndex = 0; ready.store (true); }
        }
    }
    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.fillAll (ui::bgDeep);
        const float labelW = 34.0f;
        auto plot = bounds.withTrimmedLeft (labelW).withTrimmedBottom (16.0f);
        auto yFor = [&] (float db) { return plot.getY() + (5.0f - db) / 65.0f * plot.getHeight(); };
        const struct { float db; juce::Colour c; } lines[] = {
            { 5.0f, ui::muted }, { 0.0f, ui::red },
            { -10.0f, ui::yellow }, { -20.0f, ui::border },
            { -40.0f, ui::border }, { -60.0f, ui::border } };
        g.setFont (ui::fontCaption()); // v0.38
        for (auto& l : lines)
        {
            g.setColour (l.c.withAlpha (0.7f));
            g.drawHorizontalLine ((int) yFor (l.db), plot.getX(), plot.getRight());
            g.setColour (ui::muted);
            g.drawText (juce::String ((int) l.db), 0, (int) yFor (l.db) - 7, (int) labelW - 4, 14,
                        juce::Justification::centredRight);
        }
        g.setColour (ui::muted);
        const struct { double f; const char* t; } freqs[] = {
            {20,"20"},{100,"100"},{1000,"1k"},{10000,"10k"},{20000,"20kHz"} };
        for (auto& fr : freqs)
        {
            const float x = plot.getX() + (float) (std::log10 (fr.f / 20.0) / 3.0) * plot.getWidth();
            g.drawText (fr.t, (int) x - 20, (int) plot.getBottom() + 2, 40, 12,
                        juce::Justification::centred);
        }
        const int bands = 31;
        const float bw = plot.getWidth() / bands;
        for (int b = 0; b < bands; ++b)
        {
            const float db = bandDb[(size_t) b];
            const float x = plot.getX() + b * bw;
            g.setColour (db > 0.0f ? ui::red
                         : ui::accent.interpolatedWith (ui::violet, (float) b / 30.0f));
            g.fillRect (x + 1.0f, yFor (juce::jmax (db, -60.0f)), bw - 2.0f,
                        yFor (-60.0f) - yFor (juce::jmax (db, -60.0f)));
            g.setColour (juce::Colours::white);
            g.fillRect (x + 1.0f, yFor (peakDb[(size_t) b]) - 1.0f, bw - 2.0f, 2.0f);
        }
    }
private:

    void timerCallback() override
    {
        // v0.33.1: FX+窓を開く前は親がメイン窓でサイズ0のため、
        // isShowing()だけではtrueになってしまう。サイズも見る。
        const bool showing = isShowing() && getWidth() > 0 && getHeight() > 0;
        active.store (showing);
        if (! showing) return; // v0.33: 非表示時はFFT/再描画を止める
        if (ready.exchange (false))
        {
            std::copy (fifo.begin(), fifo.end(), fftData.begin());
            window.multiplyWithWindowingTable (fftData.data(), fftSize);
            fft.performFrequencyOnlyForwardTransform (fftData.data());
            const double sr = sampleRate.load();
            for (int b = 0; b < 31; ++b)
            {
                const double f0 = 20.0 * std::pow (1000.0, b / 31.0);
                const double f1 = 20.0 * std::pow (1000.0, (b + 1) / 31.0);
                int i0 = juce::jmax (1, (int) (f0 * fftSize / sr));
                int i1 = juce::jmax (i0 + 1, (int) (f1 * fftSize / sr));
                float mag = 0.0f;
                for (int i = i0; i < juce::jmin (i1, fftSize / 2); ++i)
                    mag = juce::jmax (mag, fftData[(size_t) i]);
                const float db = juce::Decibels::gainToDecibels (mag / (fftSize * 0.125f), -60.0f);
                bandDb[(size_t) b] = juce::jlimit (-60.0f, 5.0f, db);
                if (bandDb[(size_t) b] >= peakDb[(size_t) b])
                { peakDb[(size_t) b] = bandDb[(size_t) b]; peakHold[(size_t) b] = 60; }
            }
        }
        for (int b = 0; b < 31; ++b)
        {
            if (peakHold[(size_t) b] > 0) --peakHold[(size_t) b];
            else peakDb[(size_t) b] = juce::jmax (bandDb[(size_t) b], peakDb[(size_t) b] - 10.0f / 30.0f);
        }
        repaint();
    }
public:
    std::atomic<double> sampleRate { 48000.0 };
private:
    static constexpr int fftOrder = 11;
    static constexpr int fftSize = 1 << fftOrder;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, fftSize> fifo {};
    std::array<float, fftSize * 2> fftData {};
    int fifoIndex = 0;
    std::atomic<bool> ready { false };
    std::atomic<bool> active { false };
    std::array<float, 31> bandDb {};
    std::array<float, 31> peakDb {};
    std::array<int, 31> peakHold {};
};

struct BiquadCoeffs { float b0=1,b1=0,b2=0,a1=0,a2=0; };
// クイックボタン定義: 名前自由・対象スロット複数可（グループON/OFF）
// colourArgb=0 は初期色（青）。それ以外はプリセット色のARGB
// ===== QRコード生成(v0.38): スマホPADのURL表示用。外部送信なし・
// 自前実装。バイトモード・誤り訂正M・バージョン1〜10(URL長で自動選択)。
namespace qr
{
    struct Code { int size = 0; std::vector<std::vector<bool>> dark; };

    inline int gfMul (int x, int y)
    {
        int z = 0;
        for (int i = 7; i >= 0; --i)
        {
            z = (z << 1) ^ ((z >> 7) * 0x11d);
            if (((y >> i) & 1) != 0) z ^= x;
        }
        return z;
    }
    inline std::vector<int> rsRemainder (const std::vector<int>& data, int degree)
    {
        std::vector<int> gen ((size_t) degree, 0);
        gen.back() = 1;
        int root = 1;
        for (int i = 0; i < degree; ++i)
        {
            for (int j = 0; j < degree; ++j)
            {
                gen[(size_t) j] = gfMul (gen[(size_t) j], root);
                if (j + 1 < degree) gen[(size_t) j] ^= gen[(size_t) j + 1];
            }
            root = gfMul (root, 0x02);
        }
        std::vector<int> rem ((size_t) degree, 0);
        for (int b : data)
        {
            const int factor = b ^ rem[0];
            rem.erase (rem.begin());
            rem.push_back (0);
            for (int i = 0; i < degree; ++i)
                rem[(size_t) i] ^= gfMul (gen[(size_t) i], factor);
        }
        return rem;
    }
    inline bool maskBit (int mask, int x, int y)
    {
        switch (mask)
        {
            case 0: return (x + y) % 2 == 0;
            case 1: return y % 2 == 0;
            case 2: return x % 3 == 0;
            case 3: return (x + y) % 3 == 0;
            case 4: return (x / 3 + y / 2) % 2 == 0;
            case 5: { const int p = x * y; return p % 2 + p % 3 == 0; }
            case 6: { const int p = x * y; return (p % 2 + p % 3) % 2 == 0; }
            default:{ const int p = x * y; return ((x + y) % 2 + p % 3) % 2 == 0; }
        }
    }
    inline int penalty (const std::vector<std::vector<bool>>& m)
    {
        const int n = (int) m.size();
        int score = 0, dark = 0;
        auto runPenalty = [&score] (const std::vector<bool>& line)
        {
            int run = 1;
            for (size_t i = 1; i <= line.size(); ++i)
            {
                if (i < line.size() && line[i] == line[i - 1]) { ++run; continue; }
                if (run >= 5) score += 3 + (run - 5);
                run = 1;
            }
        };
        for (int y = 0; y < n; ++y)
        {
            runPenalty (m[(size_t) y]);
            std::vector<bool> col ((size_t) n);
            for (int x = 0; x < n; ++x)
            {
                col[(size_t) x] = m[(size_t) x][(size_t) y]; // 列(v0.38.1: 行の二重数えだった)
                if (m[(size_t) y][(size_t) x]) ++dark;
                if (x + 1 < n && y + 1 < n
                    && m[(size_t) y][(size_t) x] == m[(size_t) y][(size_t) x + 1]
                    && m[(size_t) y][(size_t) x] == m[(size_t) y + 1][(size_t) x]
                    && m[(size_t) y][(size_t) x] == m[(size_t) y + 1][(size_t) x + 1])
                    score += 3;
            }
            runPenalty (col);
        }
        // 暗モジュール比率が50%から離れるほど加点
        const int total = n * n;
        const int k = (std::abs (dark * 20 - total * 10) + total - 1) / total - 1;
        if (k > 0) score += k * 10;
        return score;
    }

    inline Code encode (const std::string& text)
    {
        // 誤り訂正Mのブロック構成 {個数, 全体, データ} (バージョン1〜10)
        struct Group { int count, total, data; };
        static const std::vector<std::vector<Group>> table = {
            {{1,26,16}}, {{1,44,28}}, {{1,70,44}}, {{2,50,32}}, {{2,67,43}},
            {{4,43,27}}, {{4,49,31}}, {{2,60,38},{2,61,39}},
            {{3,58,36},{2,59,37}}, {{4,69,43},{1,70,44}} };
        static const std::vector<std::vector<int>> align = {
            {}, {6,18}, {6,22}, {6,26}, {6,30}, {6,34},
            {6,22,38}, {6,24,42}, {6,26,46}, {6,28,50} };
        int version = 0, dataCapacity = 0;
        for (int v = 1; v <= 10 && version == 0; ++v)
        {
            int cap = 0;
            for (auto& g : table[(size_t) v - 1]) cap += g.count * g.data;
            const int needBits = 4 + (v <= 9 ? 8 : 16) + (int) text.size() * 8;
            if (needBits <= cap * 8) { version = v; dataCapacity = cap; }
        }
        if (version == 0) return {}; // 長すぎる(URL用途では起きない)
        // ビット列: モード(0100) + 長さ + データ + 終端 + パディング
        std::vector<bool> bits;
        auto push = [&bits] (int value, int len)
        { for (int i = len - 1; i >= 0; --i) bits.push_back (((value >> i) & 1) != 0); };
        push (0x4, 4);
        push ((int) text.size(), version <= 9 ? 8 : 16);
        for (unsigned char c : text) push (c, 8);
        const int capBits = dataCapacity * 8;
        for (int i = 0; i < 4 && (int) bits.size() < capBits; ++i) bits.push_back (false);
        while (bits.size() % 8 != 0) bits.push_back (false);
        for (int pad = 0xec; (int) bits.size() < capBits; pad ^= 0xec ^ 0x11)
            push (pad, 8);
        std::vector<int> dataBytes;
        for (size_t i = 0; i < bits.size(); i += 8)
        {
            int b = 0;
            for (int j = 0; j < 8; ++j) b = (b << 1) | (bits[i + (size_t) j] ? 1 : 0);
            dataBytes.push_back (b);
        }
        // ブロック分割・誤り訂正・インターリーブ
        std::vector<std::vector<int>> blocks, eccs;
        size_t pos = 0;
        for (auto& g : table[(size_t) version - 1])
            for (int i = 0; i < g.count; ++i)
            {
                std::vector<int> block (dataBytes.begin() + (long) pos,
                                        dataBytes.begin() + (long) pos + g.data);
                pos += (size_t) g.data;
                eccs.push_back (rsRemainder (block, g.total - g.data));
                blocks.push_back (std::move (block));
            }
        std::vector<bool> finalBits;
        auto pushByte = [&finalBits] (int b)
        { for (int i = 7; i >= 0; --i) finalBits.push_back (((b >> i) & 1) != 0); };
        size_t maxData = 0, maxEcc = 0;
        for (auto& b : blocks) maxData = (std::max) (maxData, b.size());
        for (auto& e : eccs)   maxEcc  = (std::max) (maxEcc, e.size());
        for (size_t i = 0; i < maxData; ++i)
            for (auto& b : blocks) if (i < b.size()) pushByte (b[i]);
        for (size_t i = 0; i < maxEcc; ++i)
            for (auto& e : eccs) if (i < e.size()) pushByte (e[i]);
        const int remainderBits = (version >= 2 && version <= 6) ? 7 : 0;
        for (int i = 0; i < remainderBits; ++i) finalBits.push_back (false);

        const int n = version * 4 + 17;
        // 機能パターンを置き、データ配置可否を記録する
        auto buildBase = [&] (std::vector<std::vector<bool>>& m,
                              std::vector<std::vector<bool>>& fn)
        {
            m.assign ((size_t) n, std::vector<bool> ((size_t) n, false));
            fn.assign ((size_t) n, std::vector<bool> ((size_t) n, false));
            auto set = [&] (int x, int y, bool dark)
            {
                if (x < 0 || y < 0 || x >= n || y >= n) return;
                m[(size_t) y][(size_t) x] = dark;
                fn[(size_t) y][(size_t) x] = true;
            };
            for (int i = 0; i < n; ++i) // タイミング
            { set (i, 6, i % 2 == 0); set (6, i, i % 2 == 0); }
            auto finder = [&] (int cx, int cy)
            {
                for (int dy = -4; dy <= 4; ++dy)
                    for (int dx = -4; dx <= 4; ++dx)
                    {
                        const int d = (std::max) (std::abs (dx), std::abs (dy));
                        set (cx + dx, cy + dy, d != 2 && d != 4);
                    }
            };
            finder (3, 3); finder (n - 4, 3); finder (3, n - 4);
            for (int cy : align[(size_t) version - 1]) // アライメント
                for (int cx : align[(size_t) version - 1])
                {
                    if ((cx == 6 && cy == 6) || (cx == 6 && cy == n - 7)
                        || (cx == n - 7 && cy == 6)) continue;
                    for (int dy = -2; dy <= 2; ++dy)
                        for (int dx = -2; dx <= 2; ++dx)
                            set (cx + dx, cy + dy,
                                 (std::max) (std::abs (dx), std::abs (dy)) != 1);
                }
            // 形式情報の予約(値はマスク決定後に書く)
            for (int i = 0; i <= 5; ++i) set (8, i, false);
            set (8, 7, false); set (8, 8, false); set (7, 8, false);
            for (int i = 9; i < 15; ++i) set (14 - i, 8, false);
            for (int i = 0; i < 8; ++i) set (n - 1 - i, 8, false);
            for (int i = 8; i < 15; ++i) set (8, n - 15 + i, false);
            set (8, n - 8, true); // 常に暗のモジュール
            if (version >= 7) // バージョン情報
            {
                int rem = version;
                for (int i = 0; i < 12; ++i)
                    rem = (rem << 1) ^ (((rem >> 11) & 1) * 0x1f25);
                const int info = (version << 12) | rem;
                for (int i = 0; i < 18; ++i)
                {
                    const bool bit = ((info >> i) & 1) != 0;
                    set (n - 11 + i % 3, i / 3, bit);
                    set (i / 3, n - 11 + i % 3, bit);
                }
            }
        };
        Code best;
        int bestPenalty = -1;
        for (int mask = 0; mask < 8; ++mask)
        {
            std::vector<std::vector<bool>> m, fn;
            buildBase (m, fn);
            // データ配置: 右下から2列ずつ上へ、列6は飛ばす
            size_t bitPos = 0;
            for (int right = n - 1; right >= 1; right -= 2)
            {
                if (right == 6) right = 5;
                for (int vert = 0; vert < n; ++vert)
                    for (int j = 0; j < 2; ++j)
                    {
                        const int x = right - j;
                        const bool upward = ((right + 1) & 2) == 0;
                        const int y = upward ? n - 1 - vert : vert;
                        if (fn[(size_t) y][(size_t) x]) continue;
                        bool bit = bitPos < finalBits.size()
                                       ? finalBits[bitPos++] : false;
                        if (maskBit (mask, x, y)) bit = ! bit;
                        m[(size_t) y][(size_t) x] = bit;
                    }
            }
            // 形式情報: 誤り訂正M(00) + マスク、BCH+マスク0x5412
            const int data = mask; // M=00 を上位2bitに置いた値
            int rem = data;
            for (int i = 0; i < 10; ++i)
                rem = (rem << 1) ^ (((rem >> 9) & 1) * 0x537);
            const int format = ((data << 10) | rem) ^ 0x5412;
            auto bitAt = [&format] (int i) { return ((format >> i) & 1) != 0; };
            for (int i = 0; i <= 5; ++i) m[(size_t) i][8] = bitAt (i);
            m[7][8] = bitAt (6); m[8][8] = bitAt (7); m[8][7] = bitAt (8);
            for (int i = 9; i < 15; ++i) m[8][(size_t) (14 - i)] = bitAt (i);
            for (int i = 0; i < 8; ++i) m[8][(size_t) (n - 1 - i)] = bitAt (i);
            for (int i = 8; i < 15; ++i) m[(size_t) (n - 15 + i)][8] = bitAt (i);
            m[(size_t) (n - 8)][8] = true;
            const int pen = penalty (m);
            if (bestPenalty < 0 || pen < bestPenalty)
            { bestPenalty = pen; best = { n, m }; }
        }
        return best;
    }
}

struct QuickButtonDef
{
    juce::String name; std::vector<int> targetIds; juce::uint32 colourArgb = 0;
    bool empty = false; juce::String hotkey;
    // EQプリセット切替ボタン(v0.64.2): eqPresetSlotId>0なら押下で
    // そのEQへeqPresetNameのプリセットを適用する(ON/OFF切替ではない)。
    // プリセットは名前で引くので、削除されれば「対象なし」になる。
    int eqPresetSlotId = 0; juce::String eqPresetName;
}; // empty=PADの空きマス（位置を保つための穴） hotkey=キー割り当て(v0.36, KeyPressの文字列表現)
// クイックボタンのプリセット色（編集窓の選択肢。先頭は初期色に戻す）
struct QuickColourPreset { const char* name; juce::uint32 argb; };
static const QuickColourPreset quickColourPresets[] = {
    { "初期色（青）", 0 },          { "赤", 0xffd64545 },     { "オレンジ", 0xffe07b2a },
    { "黄", 0xffd9b62a },           { "緑", 0xff3fae5a },     { "水色", 0xff2ab7ca },
    { "紫", 0xff8b5cf6 },           { "ピンク", 0xffd65a9e }, { "グレー", 0xff8a94a6 },
};
// 標準FX一覧（追加メニュー・保存復元の共通定義）
static const char* builtinFxNames[19] = {
    "標準: ゲイン", "標準: ゲート", "標準: EQ", "標準: コンプ", "標準: リミッター",
    "標準: ノイズ抑制", "標準: ディエッサー", "標準: リバーブ", "標準: ディレイ",
    "標準: サチュレーション", "標準: 電話ボイス", "標準: エキスパンダー",
    "標準: BEEP音", "標準: pitch変更", "標準: 破裂音・息の抑制", "標準: モノ化・位相",
    "標準: コーラス", "標準: ロボットボイス", "標準: トレモロ" };
static const SlotKind builtinFxKinds[19] = {
    SlotKind::gain, SlotKind::gate, SlotKind::eq, SlotKind::comp, SlotKind::limiter,
    SlotKind::noise, SlotKind::deesser, SlotKind::reverb, SlotKind::delay,
    SlotKind::saturation, SlotKind::telephone, SlotKind::expander,
    SlotKind::beep, SlotKind::pitch, SlotKind::popguard, SlotKind::monoPhase,
    SlotKind::chorus, SlotKind::robot, SlotKind::tremolo };
// 別デバイス経路用リサンプラ(v0.64.12): 窓付きsinc。
// 旧Lagrange(5点)は同一SRでも常時補間を通るため、分数オフセットが
// 0.5付近で高域歪みが大きい(実測THD+N: 5kHz -59dB、8kHz -39dB、
// 10kHz -30dB、16kHz -12dB)。ギター高音のジジジの一因になりうる
// ため、Kaiser窓(beta=8.6)+1024位相テーブル(位相間は線形補間、
// DC利得正規化)へ替えた。実測THD+Nは5〜16kHzで-90〜-101dB、
// 20kHzで-72dB。遅延は出力換算16サンプル(約0.33ms)。
// SR不一致のダウンサンプル(例: MOTU 96k/192kHz→メイン48kHz)では
// タップ数を比率に応じて32→64→128→256へ増やしカットオフを
// 1/2、1/4、1/8へ寄せる(タップ固定だと192k→48kで10kHz THD+N
// -52dBまで劣化し、係数をその場でsin計算すると負荷も跳ねるため
// レベル別テーブルにした)。実測: 96k→48kで10kHz -94dB、
// 192k→48kで10kHz -92dB/16kHz -96dB。負荷は2ch/512で
// 比率1:約34us、2:約63us、4:約121us/ブロック(VM実測、
// ブロック周期10.7msの約0.3〜1.1%/フィード)。
// JUCE WindowedSinc(201タップ/遅延100サンプル)は遅延と負荷が
// 大きく、Catmull-RomはLagrangeより高域歪みが大きいため不採用。
struct FeedSincInterpolator
{
    static constexpr int phases = 1024, maxTaps = 256;
    FeedSincInterpolator() { (void) tables(); reset(); }
    void reset() noexcept
    {
        for (auto& v : history) v = 0.0f;
        index = 0; subSamplePos = 1.0;
    }
    // juce::GenericInterpolatorと同じ契約: ratio=入力/出力サンプル比、
    // 使った入力サンプル数を返す。不足分はゼロを詰める。
    int process (double ratio, const float* input, float* output,
                 int numOutput, int numInputAvailable) noexcept
    {
        const int level = levelForRatio (ratio);
        int used = 0;
        for (int i = 0; i < numOutput; ++i)
        {
            while (subSamplePos >= 1.0)
            {
                history[index] = used < numInputAvailable
                    ? input[used++] : 0.0f;
                if (++index == maxTaps) index = 0;
                subSamplePos -= 1.0;
            }
            output[i] = valueAtOffset (subSamplePos, level);
            subSamplePos += ratio;
        }
        return used;
    }
private:
    // ratioに近いカットオフのテーブルを選ぶ(v0.64.12監査)。
    // 旧4レベルは48k->44.1k(ratio1.088)でカットオフ半減=12kHz落ち
    // だったため、中間レベルを足して高域を残す。
    static int levelForRatio (double ratio) noexcept
    {
        if (ratio <= 1.01) return 0;
        const double want = 1.02 / ratio;
        const auto& t = tables();
        for (int i = 1; i < Tables::numLevels; ++i)
            if (t.cutoffs[i] <= want) return i;
        return Tables::numLevels - 1;
    }
    struct Tables
    {
        static constexpr int numLevels = 10;
        static constexpr int tapsArr[numLevels] =
            { 32, 48, 64, 64, 64, 96, 128, 128, 192, 256 };
        static constexpr double cutoffs[numLevels] =
            { 1.0, 0.88, 0.72, 0.64, 0.5, 0.44, 0.32, 0.25, 0.16, 0.125 };
        std::vector<float> data[numLevels];
        Tables()
        {
            for (int i = 0; i < numLevels; ++i)
            {
                data[i].assign ((phases + 1) * tapsArr[i], 0.0f);
                build (data[i].data(), tapsArr[i], cutoffs[i]);
            }
        }
        static double besselI0 (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 30; ++k)
            {
                term *= (x / 2) * (x / 2) / (k * k);
                sum += term;
            }
            return sum;
        }
        static void build (float* tbl, int taps, double cutoff)
        {
            const int half = taps / 2;
            const double beta = 8.6, denom = besselI0 (beta);
            const double pi = juce::MathConstants<double>::pi;
            for (int p = 0; p <= phases; ++p)
            {
                const double frac = (double) p / phases;
                double sum = 0.0;
                for (int k = -half + 1; k <= half; ++k)
                {
                    const double d = frac - k;
                    const double w = besselI0 (beta * std::sqrt (
                        juce::jmax (0.0, 1.0 - (d / half) * (d / half))))
                        / denom;
                    const double cd = cutoff * d;
                    const double c = cutoff * (std::abs (cd) < 1.0e-9 ? 1.0
                        : std::sin (pi * cd) / (pi * cd)) * w;
                    tbl[p * taps + k + half - 1] = (float) c;
                    sum += c;
                }
                for (int j = 0; j < taps; ++j)
                    tbl[p * taps + j] = (float) (tbl[p * taps + j] / sum);
            }
        }
    };
    static const Tables& tables()
    {
        static const Tables t; // 初回構築はフィード生成時(音声開始前)
        return t;
    }
    float valueAtOffset (double frac, int level) const noexcept
    {
        const int taps = Tables::tapsArr[level];
        const float* base = tables().data[level].data();
        const double pf = frac * phases;
        const int p = juce::jmin (phases - 1, (int) pf);
        const float alpha = (float) (pf - p);
        const float* c0 = base + p * taps;
        const float* c1 = c0 + taps;
        int start = index - taps;
        if (start < 0) start += maxTaps;
        float sum = 0.0f;
        // 剰余を避けて2区間で回す(RT負荷対策)
        const int first = juce::jmin (taps, maxTaps - start);
        for (int j = 0; j < first; ++j)
            sum += (c0[j] + alpha * (c1[j] - c0[j])) * history[start + j];
        for (int j = first; j < taps; ++j)
            sum += (c0[j] + alpha * (c1[j] - c0[j]))
                * history[start + j - maxTaps];
        return sum;
    }
    float history[maxTaps] {};
    int index = 0;
    double subSamplePos = 1.0;
};

// 2チャンネル化(v0.24): チャンネルごとのFXチェーンとストリップ部品。
// 音声スレッドはatomicの値だけを読む（スライダー等UI部品には触らない）。
// 別デバイス入力(v0.26): 入力専用デバイスのコールバックでリングバッファへ書き、
// メイン(出力)側の音声スレッドがリサンプリングしながら読む。
// クロックが別々なので、バッファ量を見て読み速度を最大±0.2%だけ微調整し、
// 溜まり過ぎ/枯渇を防ぐ。溜まる分だけ遅延が増える(目安: 1〜2ブロック分)。
struct InputFeed : public juce::AudioIODeviceCallback
{
    static constexpr int ringSize = 1 << 15; // 32768サンプル
    juce::AbstractFifo fifo { ringSize };
    juce::AudioBuffer<float> ring { 2, ringSize };
    std::atomic<double> sampleRate { 0.0 };
    std::atomic<int> blockSize { 0 };
    std::atomic<bool> running { false };
    std::atomic<bool> flushPending { true };
    // 溜まり目標(v0.31): 出力ブロック何個分を溜めるか。既定1.0(旧1.5)。
    // 小さいほど低遅延だが、入力が大きな塊で届くデバイスでは途切れやすい。
    std::atomic<float> targetFactor { 1.0f };
    // 溜まり目標の下限(フレーム, v0.64.11)。再生APO吸収のように
    // 書き側の塊+ワーカー起床の揺れが大きい入力で、スライダーが
    // 小さくても周期枯渇(パチパチ)しないための下限。通常は0。
    std::atomic<int> minTargetFrames { 0 };
    // Active channelsの並び(昇順)からL/Rへ引く位置(v0.64.4)。
    // 例: In2/In1を選ぶとactive順はIn1,In2なのでL=1,R=0。
    std::atomic<int> sourceMap[2] { 0, 1 };

    void audioDeviceAboutToStart (juce::AudioIODevice* device) override
    {
        sampleRate.store (device->getCurrentSampleRate());
        blockSize.store (device->getCurrentBufferSizeSamples());
        flushPending.store (true); // 古い音を捨てて溜め直す(読み側で実行)
        running.store (true);
    }
    void audioDeviceStopped() override { running.store (false); }
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                           int numInputChannels,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        for (int ch = 0; ch < numOutputChannels; ++ch)
            if (outputChannelData[ch] != nullptr)
                juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);
        blockSize.store (numSamples);
        int s1, n1, s2, n2;
        fifo.prepareToWrite (numSamples, s1, n1, s2, n2);
        const int total = n1 + n2;
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* src = nullptr;
            if (numInputChannels > 0)
                src = inputChannelData[juce::jlimit (0, numInputChannels - 1,
                                                     sourceMap[ch].load())];
            auto* dst = ring.getWritePointer (ch);
            if (src == nullptr)
            {
                juce::FloatVectorOperations::clear (dst + s1, n1);
                juce::FloatVectorOperations::clear (dst + s2, n2);
            }
            else
            {
                juce::FloatVectorOperations::copy (dst + s1, src, n1);
                juce::FloatVectorOperations::copy (dst + s2, src + n1, n2);
            }
        }
        fifo.finishedWrite (total);
    }

    // アプリ音声キャプチャ用(v0.30): インターリーブ(float)をリングへ書く。
    // silent時はゼロを書いてタイミングを保つ。
    void pushInterleaved (const float* data, int numFrames, int numChannels, bool silent)
    {
        if (numFrames <= 0) return;
        int s1, n1, s2, n2;
        fifo.prepareToWrite (numFrames, s1, n1, s2, n2);
        const int total = n1 + n2;
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* dst = ring.getWritePointer (ch);
            if (silent || data == nullptr)
            {
                juce::FloatVectorOperations::clear (dst + s1, n1);
                juce::FloatVectorOperations::clear (dst + s2, n2);
            }
            else
            {
                const int srcCh = juce::jmin (ch, numChannels - 1);
                for (int i = 0; i < n1; ++i) dst[s1 + i] = data[i * numChannels + srcCh];
                for (int i = 0; i < n2; ++i) dst[s2 + i] = data[(n1 + i) * numChannels + srcCh];
            }
        }
        fifo.finishedWrite (total);
    }

    // メイン音声スレッド専用: outへnumサンプル(ステレオ, outSR)書く
    void readInto (juce::AudioBuffer<float>& out, int num, double outSR)
    {
        if (flushPending.exchange (false))
        {
            int s1, n1, s2, n2;
            fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
            fifo.finishedRead (n1 + n2);
            primed = false; smoothedReady = 0.0; fade = 0.0f;
            adaptiveBoost = 0.0; lastFactorSeen = -1.0f;
            interp[0].reset(); interp[1].reset();
        }
        const double inSR = sampleRate.load();
        if (! running.load() || inSR <= 0.0 || outSR <= 0.0)
        { out.clear (0, 0, num); out.clear (1, 0, num); primed = false; fade = 0.0f; return; }
        int ready = fifo.getNumReady();
        const double factor = juce::jlimit (0.5, 2.0, (double) targetFactor.load());
        // スライダーを下げた時だけ適応底上げを半分戻す(v0.64.12監査)。
        // 全リセットだと安定が壊れて再び枯渇し、保持し続けると下げた
        // 意味がなくなるため、部分的に戻して目標自体も実際に下げる
        // (下の割り当て)。上げた時は底上げを保持し上限で再クランプする。
        if (lastFactorSeen >= 0.0f && factor < (double) lastFactorSeen)
            adaptiveBoost *= 0.5;
        // スライダーを上げたら溜め直して即反映(v0.64.12監査。
        // ドリフト経由だと余裕が増えるまで数秒かかる)。
        if (lastFactorSeen >= 0.0f && factor > (double) lastFactorSeen + 0.05)
            primed = false;
        lastFactorSeen = (float) factor;
        // 目標の溜まり量(v0.64.12で位相補正): 読み直前のreadyは書き塊の
        // 到着位相で山/谷が変わる。旧版は目標=出力1ブロック分(512)を
        // 読み直前readyの平均目標として制御したため、山側位相では
        // 消費後の残りがほぼ0まで削られ、塊の到着が読みを跨ぐたび
        // (クロックずれ・コールバックの揺れ)部分枯渇してパチパチした
        // (ch2別ASIO入力で実機確認)。目標は「読み直前readyの平均」と
        // 定義し直し、消費後も残る余裕(margin)と、サンプルされる
        // readyの振れ幅(range)の半分を下限に含める。
        // rangeは塊Cと消費needの最大公約数から見積もる: readyの列は
        // needずつ減ってCずつ跳ねるため、振れ幅はC-gcd(C,need)になる
        // (C=needなら0、C=480/need=512なら448、C=512/need=471[44.1k]
        // なら511)。平均目標から谷がrange/2下がる分を先に積む。
        const int need = juce::jmax (1, (int) std::ceil (num * inSR / outSR));
        const int writerChunk = blockSize.load() > 0 ? blockSize.load() : need;
        const int chunkFloor = juce::jmin (writerChunk * 3 / 4, 4096);
        // 再生APO吸収等の下限は塊+消費量にも追随させる
        // (v0.64.11監査: 固定768だと塊960/ブロック512で谷が割れる。
        // v0.64.12監査で出力ブロック数num基準から消費need基準へ寄せた。
        // APOは48kHz固定なので同レートでは従来と同値で回帰なし)。
        const int apoFloor = minTargetFrames.load() > 0
            ? juce::jmax (minTargetFrames.load(), writerChunk + need) : 0;
        int gcdA = writerChunk, gcdB = need;
        while (gcdB != 0) { const int t = gcdA % gcdB; gcdA = gcdB; gcdB = t; }
        const int range = juce::jmax (0, writerChunk - gcdA);
        // 小さい塊でもコールバック揺れ(時間)分の余裕を確保する
        // (v0.64.12監査: marginに48kHz換算192フレーム=4msの下限、
        // 入力SRでスケール)。塊64でも余裕が痩せない。
        const int marginFloor = (int) std::llround (192.0 * inSR / 48000.0);
        const int margin = juce::jmax (juce::jmin (writerChunk, need) / 2,
                                       marginFloor) + 16;
        const int base = juce::jmax (chunkFloor, need);
        // 低遅延側の目標(スライダー0.5): 位相補正済みの下限のみ。
        // 塊の到着が読みを跨ぐと1回枯渇しうるが、適応底上げで止まる。
        const int lowTarget = juce::jmax (base + margin, apoFloor,
                                          need + margin + range / 2);
        // 跨ぎ耐性目標(スライダー1.0=既定): 塊1個分が丸ごと遅れて
        // 読みを跨いでも割れない量を初期目標にする(v0.64.12監査。
        // 適応底上げ任せだと必ず1回パチッと鳴るため)。小さい塊では
        // 揺れ時間分(48kHz換算256フレーム=約5.3ms)を塊の代わりに使う。
        // 再生APO吸収は受信ワーカーが小刻みに流すため塊480の跨ぎは
        // 起きず、v0.64.11で実機確認済みのapoFloorをそのまま使う
        // (遅延を増やさない)。
        const int jitterFloor = (int) std::llround (256.0 * inSR / 48000.0);
        const int crossingTarget = apoFloor > 0 ? apoFloor
            : need + juce::jmax (writerChunk, jitterFloor) + 64;
        // スライダー割り当て(v0.64.12監査): 0.5=低遅延目標、
        // 1.0=跨ぎ耐性目標、間は補間、1.0超は消費量分を上乗せ。
        // 0.5〜1.0が無効だった旧割り当てを直し、下げれば実際に下がる。
        double sliderTarget;
        if (factor <= 1.0)
            sliderTarget = lowTarget + (crossingTarget - lowTarget)
                * ((factor - 0.5) / 0.5);
        else
            sliderTarget = crossingTarget + need * (factor - 1.0);
        const int target0 = juce::jlimit (64, 8192,
            juce::jmax (lowTarget, (int) std::llround (sliderTarget)));
        // 適応底上げの上限は跨ぎ耐性+64到達分まで。塊やスライダーが
        // 変わって上限が下がった場合に備え、毎ブロック再クランプする
        // (v0.64.12監査。古い底上げが残って遅延だけ増えるのを防ぐ)。
        // 上限は跨ぎ耐性+消費1回分まで(v0.64.12監査: +64だけだと
        // 繰り返すストールを学習できず偶発パチパチが止まらない)。
        const double boostCap = juce::jmax (0.0,
            (double) (juce::jmax (crossingTarget, lowTarget) + need - target0));
        adaptiveBoost = juce::jmin (adaptiveBoost, boostCap);
        const int target = juce::jmin (8192,
            target0 + (int) std::llround (adaptiveBoost));
        if (! primed)
        {
            // 再開時は山の位置(平均目標+振れ幅/2)まで溜めてから始める。
            // 平均目標ちょうどで捨てて始めると、山で捨てた分だけ谷が
            // 割れて周期枯渇する(v0.33.1の教訓をrange見積もりで継続)。
            const int primeTarget = juce::jmin (ringSize / 2,
                                                target + range / 2);
            if (ready < primeTarget) // 溜まるまで無音(途切れより先に溜める)
            { out.clear (0, 0, num); out.clear (1, 0, num); return; }
            // 枯渇後の再開で古い音が溜まったまま遅延が増え続けないよう、
            // 山の位置を超えた分だけ捨ててから再開する(v0.33)。
            if (ready > primeTarget)
            {
                int d1, dn1, d2, dn2;
                fifo.prepareToRead (ready - primeTarget, d1, dn1, d2, dn2);
                fifo.finishedRead (dn1 + dn2);
            }
            primed = true; smoothedReady = target; fade = 0.0f;
        }
        // 過剰に溜まったら山の位置まで捨てる(v0.64.12監査。読み停止
        // 明けに0.68秒分の遅延が居座るのを防ぐ)。
        if (ready > juce::jmax (target + range / 2 + need, target * 2))
        {
            const int keep = target + range / 2;
            int d1, dn1, d2, dn2;
            fifo.prepareToRead (ready - keep, d1, dn1, d2, dn2);
            fifo.finishedRead (dn1 + dn2);
            interp[0].reset(); interp[1].reset();
            fade = 0.0f; smoothedReady = keep; ready = keep;
        }
        smoothedReady = smoothedReady * 0.92 + ready * 0.08;
        // 補正は弱く長く効かせる(強くするとピッチが揺れる)。不足側は
        // 速めに戻す(v0.64.12監査: 対称だと枯渇後の余裕回復に約9秒)。
        const double driftGain = smoothedReady < target ? 60.0 : 500.0;
        const double drift = juce::jlimit (-0.002, 0.002,
                                           (smoothedReady - target) / (target * driftGain));
        const double ratio = (inSR / outSR) * (1.0 + drift); // 入力サンプル/出力サンプル
        const int needNow = (int) std::ceil (num * ratio);
        const bool underrun = ready < needNow;
        int done = 0;
        while (done < num)
        {
            const int chunk = juce::jmin (num - done,
                                          juce::jmax (64, (int) (16000.0 / ratio)));
            const int needIn = (int) std::ceil (chunk * ratio) + 8;
            const int avail = juce::jmin (fifo.getNumReady(), needIn);
            int s1, n1, s2, n2;
            fifo.prepareToRead (avail, s1, n1, s2, n2);
            const int copied = n1 + n2;
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* dst = scratch.getWritePointer (ch);
                juce::FloatVectorOperations::copy (dst, ring.getReadPointer (ch) + s1, n1);
                juce::FloatVectorOperations::copy (dst + n1, ring.getReadPointer (ch) + s2, n2);
                if (needIn > copied)
                    juce::FloatVectorOperations::clear (dst + copied, needIn - copied);
            }
            int used = 0;
            for (int ch = 0; ch < 2; ++ch)
                used = juce::jmax (used, interp[ch].process (ratio, scratch.getReadPointer (ch),
                                                             out.getWritePointer (ch) + done,
                                                             chunk, copied));
            fifo.finishedRead (juce::jlimit (0, copied, used));
            done += chunk;
        }
        // 開始・枯渇時は短いフェード(最大64サンプル=約1.3ms)で
        // バチッを避ける(v0.64.12)。旧版は再開フェードインが
        // ブロック全体(512で約10.7ms)にかかり音量変調になった。
        // 部分枯渇でも音がある範囲の末尾で落とす(v0.64.11)。
        // fade==0のまま部分枯渇した時も末尾を落とす(旧版はfade>0の
        // 時だけ落としており、開始直後の枯渇でぶつ切りが残った)。
        const int valid = underrun
            ? juce::jlimit (0, num, (int) (ready / ratio)) : num;
        if (fade == 0.0f && valid > 0)
        {
            const int ramp = juce::jmin (64, valid);
            out.applyGainRamp (0, 0, ramp, 0.0f, 1.0f);
            out.applyGainRamp (1, 0, ramp, 0.0f, 1.0f);
        }
        if (underrun)
        {
            const int ramp = juce::jmin (64, valid);
            if (ramp > 0)
            {
                out.applyGainRamp (0, valid - ramp, ramp, 1.0f, 0.0f);
                out.applyGainRamp (1, valid - ramp, ramp, 1.0f, 0.0f);
            }
            if (valid < num)
            {
                out.clear (0, valid, num - valid);
                out.clear (1, valid, num - valid);
            }
            fade = 0.0f;
            // 適応底上げ(v0.64.12): 既定(スライダー1.0)では初期目標が
            // 跨ぎ耐性を持つため通常は発動せず、ストール等の想定外で
            // 枯渇した時と、低遅延側(0.5寄り)で跨いだ時の保険。
            // 大きい不足では溜め直してから再開し、パチパチの繰り返しを
            // 1回の短い途切れに変える。小さい不足はフェードで隠して
            // ドリフト補正で溜め戻す。底上げはデバイス再開(flush)まで
            // 保持し、スライダーを下げた時だけ半分戻す(上記)。
            const int shortfall = needNow - ready;
            adaptiveBoost = juce::jmin (boostCap, adaptiveBoost + shortfall
                + juce::jmax (64, juce::jmin (writerChunk, need) / 4));
            // 不足量によらず溜め直す(v0.64.12監査: 小不足で再開すると
            // 余裕ゼロから即再枯渇し数秒パチパチが続く。1回の短い
            // 途切れに変える)。interp履歴の古い断片も消す。
            primed = false;
            interp[0].reset(); interp[1].reset();
        }
        else
            fade = 1.0f;
    }

private:
    FeedSincInterpolator interp[2];
    juce::AudioBuffer<float> scratch { 2, 16384 };
    bool primed = false;
    double smoothedReady = 0.0;
    float fade = 0.0f;
    double adaptiveBoost = 0.0; // 枯渇時の適応底上げ(読み側専用, v0.64.12)
    float lastFactorSeen = -1.0f;
};


// ===== 別デバイス出力(v0.34 出力分け) =====
// メイン音声スレッドがバス(耳/配信/VC)のミックスをリングへ書き、
// 別デバイス側コールバックがリサンプリングしながら読む。
// 溜まり分だけ遅延が増える(目安: 出力1ブロック+入力1ブロック程度)。
struct OutputFeed : public juce::AudioIODeviceCallback
{
    static constexpr int ringSize = 1 << 15;
    juce::AbstractFifo fifo { ringSize };
    juce::AudioBuffer<float> ring { 2, ringSize };
    std::atomic<double> sourceRate { 0.0 };   // 書き側(メイン)のSR
    std::atomic<double> deviceRate { 0.0 };   // 読み側(このデバイス)のSR
    std::atomic<int> deviceBlock { 0 };
    std::atomic<int> writerBlock { 0 }; // 書き側(メイン)の塊サイズ(v0.34.1)
    std::atomic<bool> running { false };
    std::atomic<bool> flushPending { true };
    std::atomic<int> destMap[2] { 0, 1 }; // Active順へのL/R配置(v0.64.4)

    void audioDeviceAboutToStart (juce::AudioIODevice* device) override
    {
        deviceRate.store (device->getCurrentSampleRate());
        deviceBlock.store (device->getCurrentBufferSizeSamples());
        flushPending.store (true);
        running.store (true);
    }
    void audioDeviceStopped() override { running.store (false); }

    // メイン音声スレッド専用: バスのミックスを書く
    void push (const juce::AudioBuffer<float>& buf, int num, double srcSR)
    {
        sourceRate.store (srcSR);
        writerBlock.store (num); // 塊の大きさを読み側の溜まり計算へ渡す(v0.34.1)
        if (! running.load()) return;
        int s1, n1, s2, n2;
        fifo.prepareToWrite (num, s1, n1, s2, n2);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* dst = ring.getWritePointer (ch);
            const float* src = buf.getReadPointer (ch);
            juce::FloatVectorOperations::copy (dst + s1, src, n1);
            juce::FloatVectorOperations::copy (dst + s2, src + n1, n2);
        }
        fifo.finishedWrite (n1 + n2);
    }

    void audioDeviceIOCallbackWithContext (const float* const*, int,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        deviceBlock.store (numSamples);
        for (int ch = 0; ch < numOutputChannels; ++ch)
            if (outputChannelData[ch] != nullptr)
                juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);
        if (flushPending.exchange (false))
        {
            int s1, n1, s2, n2;
            fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
            fifo.finishedRead (n1 + n2);
            primed = false; smoothedReady = 0.0; fade = 0.0f;
            adaptiveBoost = 0.0;
            interp[0].reset(); interp[1].reset();
        }
        const double srcSR = sourceRate.load();
        const double outSR = deviceRate.load();
        if (srcSR <= 0.0 || outSR <= 0.0 || numOutputChannels <= 0) return;
        const double ratio0 = srcSR / outSR; // 入力サンプル/出力サンプル
        int ready = fifo.getNumReady();
        // 目標の溜まり量(v0.34.1): 入力側(v0.33.1)と同じ考え方。
        // 溜まりは「書き側の塊で跳ね上がり、読みで減る」ノコギリ波で、
        // 目標はその平均。書き側(メイン480等)より読み側(このデバイスは
        // 128で開く)が小さいと、出力1ブロック分だけでは谷が0を割って
        // 周期的に枯渇・無音再開を繰り返す。塊の3/4を下限にし、再開時は
        // 平均+振幅/2(山)まで溜めてから始める。
        const int outInSrc = (int) std::ceil (numSamples * ratio0);
        const int chunkFloor = juce::jmin (writerBlock.load() * 3 / 4, 4096);
        // v0.36.1: 目標は平均なので、振幅/2の余裕を定常目標にも足す。
        // 足さないと谷の溜まりが消費量ちょうどになり、クロックずれで
        // 周期的に枯渇する（再開時だけ山まで溜めてもドリフト補正が
        // 平均を目標まで下げてしまう）。
        // v0.64.12監査: 入力側と同じく跨ぎ耐性を初期目標へ入れる。
        // 旧目標(振幅/2込み)だけでは塊の到着が読みを跨ぐと1回枯渇
        // しうるため、消費+塊+64(小さい塊では揺れ時間分256相当)を
        // 下限にする。書き512/読み512で768→1088。
        const int writer = writerBlock.load() > 0
            ? writerBlock.load() : outInSrc;
        const int jitterFloor = (int) std::llround (256.0 * srcSR / 48000.0);
        const int crossingTarget = outInSrc
            + juce::jmax (writer, jitterFloor) + 64;
        const int target0 = juce::jlimit (64, 8192,
            juce::jmax (juce::jmax (outInSrc, chunkFloor)
                            + juce::jmax (writer, outInSrc) / 2,
                        crossingTarget));
        // 適応底上げ上限は跨ぎ耐性+64到達分まで。初期目標で既に
        // 足りる組み合わせでは上限が小さく/0になるが、それでよい
        // (初期目標自体が跨ぎ耐性を持つ)。毎ブロック再クランプする。
        const double boostCap = juce::jmax (0.0,
            (double) (crossingTarget + outInSrc - target0));
        adaptiveBoost = juce::jmin (adaptiveBoost, boostCap);
        const int target = juce::jmin (8192,
            target0 + (int) std::llround (adaptiveBoost));
        if (! primed)
        {
            const int primeTarget = target; // 余裕込みが定常目標(v0.36.1)
            if (ready < primeTarget) return; // 溜まるまで無音
            if (ready > primeTarget)
            {
                int d1, dn1, d2, dn2;
                fifo.prepareToRead (ready - primeTarget, d1, dn1, d2, dn2);
                fifo.finishedRead (dn1 + dn2);
            }
            primed = true; smoothedReady = target; fade = 0.0f;
        }
        if (ready > juce::jmax (target + outInSrc, target * 2))
        {
            int d1, dn1, d2, dn2;
            fifo.prepareToRead (ready - target, d1, dn1, d2, dn2);
            fifo.finishedRead (dn1 + dn2);
            interp[0].reset(); interp[1].reset();
            fade = 0.0f; smoothedReady = target; ready = target;
        }
        smoothedReady = smoothedReady * 0.92 + ready * 0.08;
        const double driftGain = smoothedReady < target ? 60.0 : 500.0;
        const double drift = juce::jlimit (-0.002, 0.002,
                                           (smoothedReady - target) / (target * driftGain));
        const double ratio = ratio0 * (1.0 + drift);
        const int needNow = (int) std::ceil (numSamples * ratio);
        const bool underrun = ready < needNow;
        int done = 0;
        while (done < numSamples)
        {
            const int chunk = juce::jmin (8192, juce::jmin (numSamples - done,
                                          juce::jmax (64, (int) (16000.0 / ratio))));
            const int needIn = (int) std::ceil (chunk * ratio) + 8;
            const int avail = juce::jmin (fifo.getNumReady(), needIn);
            int s1, n1, s2, n2;
            fifo.prepareToRead (avail, s1, n1, s2, n2);
            const int copied = n1 + n2;
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* dst = scratch.getWritePointer (ch);
                juce::FloatVectorOperations::copy (dst, ring.getReadPointer (ch) + s1, n1);
                juce::FloatVectorOperations::copy (dst + n1, ring.getReadPointer (ch) + s2, n2);
                if (needIn > copied)
                    juce::FloatVectorOperations::clear (dst + copied, needIn - copied);
            }
            int used = 0;
            for (int ch = 0; ch < 2; ++ch)
            {
                float* outPtr = outputChannelData[juce::jlimit (0, numOutputChannels - 1,
                                                                destMap[ch].load())];
                if (outPtr == nullptr) continue;
                if (ch == 1 && (numOutputChannels == 1
                                || destMap[0].load() == destMap[1].load()))
                {
                    // モノ出力: 左右を平均して足す(v0.34.1: 音声スレッドの
                    // スタックに32KBの配列を置かない)
                    float* mono = monoScratch.getWritePointer (0);
                    used = juce::jmax (used, interp[ch].process (ratio, scratch.getReadPointer (ch),
                                                                 mono, chunk, copied));
                    for (int i = 0; i < chunk; ++i)
                        outPtr[done + i] = (outPtr[done + i] + mono[i]) * 0.5f;
                }
                else
                    used = juce::jmax (used, interp[ch].process (ratio, scratch.getReadPointer (ch),
                                                                 outPtr + done, chunk, copied));
            }
            fifo.finishedRead (juce::jlimit (0, copied, used));
            done += chunk;
        }
        // 開始・枯渇時は短いフェード(最大64サンプル)でバチッを避ける
        // (v0.64.12)。旧版は重度枯渇(<25%)の時だけブロック全体に
        // フェードし、部分枯渇(25〜100%)はゼロ埋めぶつ切りだった。
        const int valid = underrun
            ? juce::jlimit (0, numSamples, (int) (ready / ratio))
            : numSamples;
        if (fade == 0.0f || underrun)
        {
            const int rampUp = juce::jmin (64, valid);
            const int rampDown = juce::jmin (64, valid);
            for (int ch = 0; ch < numOutputChannels; ++ch)
            {
                if (outputChannelData[ch] == nullptr) continue;
                for (int i = 0; i < numSamples; ++i)
                {
                    float g = 1.0f;
                    if (fade == 0.0f && i < rampUp)
                        g *= rampUp > 0 ? (float) i / (float) rampUp : 1.0f;
                    if (underrun && i >= valid - rampDown && i < valid)
                        g *= rampDown > 0
                            ? (float) (valid - i) / (float) rampDown
                            : 0.0f;
                    if (i >= valid) g = 0.0f;
                    outputChannelData[ch][i] *= g;
                }
            }
        }
        if (underrun)
        {
            fade = 0.0f;
            // 適応底上げ+再プライミングは入力側と同じ考え方(v0.64.12)。
            // 初期目標が跨ぎ耐性を持つため通常は発動せず、ストール等
            // 想定外の枯渇時の保険。
            const int shortfall = needNow - ready;
            adaptiveBoost = juce::jmin (boostCap, adaptiveBoost + shortfall
                + juce::jmax (64, juce::jmin (writer, outInSrc) / 4));
            primed = false; // 小不足でも溜め直す(入力側と同じ)
            interp[0].reset(); interp[1].reset();
        }
        else
            fade = 1.0f;
    }
private:
    FeedSincInterpolator interp[2];
    juce::AudioBuffer<float> scratch { 2, 16384 };
    juce::AudioBuffer<float> monoScratch { 1, 8192 }; // モノ出力用(v0.34.1)
    bool primed = false;
    double smoothedReady = 0.0;
    float fade = 0.0f;
    double adaptiveBoost = 0.0; // 枯渇時の適応底上げ(読み側専用, v0.64.12)
};

// ===== バス→共有メモリ送信(v0.61 VC→APO、v0.63 配信→OBS) =====
// VCバスのミックスを共有メモリ Global\LatencyProbeApoProbeSharedV1
// へ書き、実マイクに挟んだAPO(ApoProbe v0.2.0、LFX)がDiscord/
// ゲームVC側のマイク音声を差し替える。仮想ケーブルなしで
// 「同じ声をゲームにも配信にも」届けるための送信側。
// 契約は apo-probe/Source/ApoShared.h と同一(レイアウト・magic・
// 48kHzステレオfloat32・リング48000フレーム・writePos/heartbeat/
// enabled/senderPid)。ここでは送信に必要な分だけを写している。
// 安全側の作り:
//  - 既定OFF。ONの時だけワーカースレッドがマッピングを開き、
//    送信権(ミューテックス+senderPid)を取る。enabledは音声が
//    溜まってから立てる(デバイス停止中に無音で差し替えない)。
//  - ApoSender等の別送信側が生きている間は競合として送らない。
//  - 音声ブロック途絶300msまでは無音を書いてheartbeatを維持し
//    (素の声の漏れ防止)、超えたらenabled=0で実マイクへ戻す。
//    アプリ終了・クラッシュではheartbeat切れ500msで戻る。
//    終了時はenabled=0も明示する。
//  - マッピングの作成/開放・競合判定・共有メモリ書き込みは
//    ワーカースレッドだけ。音声スレッドは確保済みバッファと
//    内部SPSCリングとatomicだけを触る(確保・ロック・I/Oなし)。
// v0.61.2: 音声ブロック単位のバースト書き込みだと、大きいASIO
// ブロック(2048以上)では次のブロック前にAPO側滞留(目標960、
// 130未満で素通し復帰)が枯れて素の声が一瞬漏れた。音声側は
// 内部リングへ入れるだけにし、ワーカーがQPCペーシングで約2ms
// 刻みに小刻み書き込みして平滑化する。追加遅延は内部滞留の平均
// (ブロック長/2+720フレーム。512で約20ms、2048で約36ms)。
// 注意: 入力がAPOを入れた実マイクと同じ共有モード取得だと、
// 差し替え後の音を自分で受け取るループになる。ASIO・排他・
// 別デバイス入力で使うこと(たみ環境はASIO入力でループなし)。
#if JUCE_WINDOWS
 // v0.61.1: sddl.hやHANDLE/DWORD/Sleep等のWin32宣言はwindows.hが
 // 前提。JuceHeaderはwindows.hを取り込まないため、ここで明示する
 // (v0.61.0はこれが無くMSVCで未宣言エラーになった)。
 // NOMINMAXはファイル冒頭とCMakeで定義済み。
 #include <windows.h>
 #include <sddl.h> // ConvertStringSecurityDescriptorToSecurityDescriptorW
#endif

// 送信先ごとの設定。VC→APOはGlobalマッピング(APOがaudiodg内で
// 作る)、配信→OBSはLocalマッピング(ミキサーが作りOBSが開く)。
struct SharedBusSender
{
    struct Config
    {
        uint32_t magic;
        const wchar_t* mappingName;
        const wchar_t* mutexName;
        bool wideDacl; // APO(audiodg共有)はtrue、OBS(同一ユーザー)はfalse
    };
    const Config config;

    enum Status : int
    {
        statusOff = 0,          // OFF
        statusWaiting = 1,      // APO側マッピング待ち
        statusSending = 2,      // 送信中
        statusWaitingAudio = 3, // 送信権あり・音声ブロック待ち
        statusConflict = 4,     // 別送信側が送信中
        statusError = 5,        // 形式不一致等
        statusUnsupported = 6   // Windows以外
    };

    explicit SharedBusSender (Config cfg) : config (cfg)
    {
       #if JUCE_WINDOWS
        try { worker = std::thread ([this] { workerLoop(); }); }
        catch (...) { status.store (statusError); }
       #else
        status.store (statusUnsupported);
       #endif
    }
    ~SharedBusSender()
    {
        quit.store (true);
        desired.store (false);
        if (worker.joinable()) worker.join();
    }
    SharedBusSender (const SharedBusSender&) = delete;
    SharedBusSender& operator= (const SharedBusSender&) = delete;

    void setDesired (bool on)
    {
       #if JUCE_WINDOWS
        desired.store (on);
        if (! on && state.load() == 0)
            status.store (statusOff);
       #else
        juce::ignoreUnused (on);
        status.store (statusUnsupported);
       #endif
    }
    bool isDesired() const { return desired.load(); }
    int getStatus() const { return status.load(); }
    // prepareToPlayから呼ぶ: 音声スレッドで確保しないよう先に広げる
    void prepare (int samplesPerBlock, double sampleRate)
    {
        const int inNeed = juce::jmax (32768, samplesPerBlock + 16);
        if (inBuf.getNumSamples() < inNeed)
            inBuf.setSize (2, inNeed, false, false, true);
        const int outNeed = sampleRate > 0.0
            ? (int) (samplesPerBlock * 48000.0 / sampleRate) + 16 : 65536;
        if (outBuf.getNumSamples() < juce::jmax (65536, outNeed))
            outBuf.setSize (2, juce::jmax (65536, outNeed),
                            false, false, true);
    }

    // 音声スレッド専用: VCバス(vcBuf、バス音量適用前)を送る。
    // gain=VCバス音量。割当先デバイスへの送りとは独立に働くので、
    // VCバス未割当でもAPOへは届く(仮想ケーブル不要が目的)。
    // v0.61.2: 共有メモリへは直接書かない。48kHzへ変換して内部
    // SPSCリングへ入れるだけ(RT規律: 確保・ロック・I/Oなし)。
    // 共有メモリへの小刻みペーシング書き込みはワーカーが行う。
    void pushBus (const juce::AudioBuffer<float>& vc, int num,
                    double sampleRate, float gain)
    {
       #if JUCE_WINDOWS
        if (num <= 0 || sampleRate <= 0.0 || vc.getNumChannels() < 2)
            return;
        // state/inFlightは既定(seq_cst)。停止側とのすれ違いで
        // 送信権を失った後に古い音を溜めないための定石(Dekker型)。
        if (state.load() != 1) return;
        inFlight.fetch_add (1);
        if (state.load() != 1)
        {
            inFlight.fetch_sub (1);
            return;
        }
        convertAndEnqueue (vc, num, sampleRate, gain);
        // ワーカーが「音声ブロックが来ている」ことを知るための合図。
        // ブロック長(48kHz換算)を先に公開してから通し番号を進める。
        const int block48k = juce::jlimit (
            1, 1 << 20, (int) std::llround (num * 48000.0 / sampleRate));
        lastBlockFrames48k.store (block48k, std::memory_order_release);
        audioBlockSeq.fetch_add (1, std::memory_order_release);
        inFlight.fetch_sub (1);
       #else
        juce::ignoreUnused (vc, num, sampleRate, gain);
       #endif
    }

private:
    static constexpr uint32_t kVersion = 1;
    static constexpr uint32_t kRate = 48000;
    static constexpr uint32_t kChannels = 2;
    static constexpr uint32_t kRingFrames = 48000; // 共有リング1秒
    static constexpr uint64_t kHeartbeatTimeoutMs = 500;
    // 内部SPSCリング(v0.61.2): 16384フレーム=約341ms。ASIOブロック
    // 4096のバースト+ワーカーの瞬断を吸収して余る大きさ。
    static constexpr uint32_t kInternalCap = 16384;
    static constexpr uint32_t kInternalMask = kInternalCap - 1;
    // 内部滞留の最低余裕(15ms)。ブロック長Bのバーストを平滑化すると
    // 滞留は B/2+余裕 を中心に±B/2で振れるため、平均目標を
    // B/2+720、開始(プライミング)条件を B+720 とする。追加遅延は
    // 平均で B/2+720フレーム(例: B=512で約20ms、B=2048で約36ms)。
    static constexpr int kMarginFrames = 720;
    // 音声ブロックが途絶えてもこの間は無音を書いてheartbeatを維持し、
    // APOを素通し(実マイク)へ落とさない(素の声の漏れ防止)。
    // 超えたらenabled=0にして従来通り実マイクへフェイルセーフ復帰。
    static constexpr uint64_t kStallSilenceMs = 300;
    static constexpr int kMaxChunkFrames = 2400; // 1回の書き込み上限50ms
    static constexpr double kMaxDueFrames = 4800.0; // 遅れの繰り越し上限

    struct SharedMemory
    {
        std::atomic<uint32_t> magic;
        uint32_t version;
        uint32_t sampleRate;
        uint32_t channels;
        std::atomic<uint64_t> writePos;
        std::atomic<uint64_t> heartbeatTick;
        std::atomic<uint32_t> enabled;
        std::atomic<uint32_t> senderPid;
        float ring[kRingFrames * kChannels];
    };
    static_assert (std::atomic<uint32_t>::is_always_lock_free,
                   "shared-memory atomics must be lock-free");
    static_assert (std::atomic<uint64_t>::is_always_lock_free,
                   "shared-memory atomics must be lock-free");
    // ApoShared.hとのレイアウト一致を固定する(契約変更時の無言ずれ防止)
    static_assert (offsetof (SharedMemory, writePos) == 16, "layout");
    static_assert (offsetof (SharedMemory, heartbeatTick) == 24, "layout");
    static_assert (offsetof (SharedMemory, enabled) == 32, "layout");
    static_assert (offsetof (SharedMemory, senderPid) == 36, "layout");
    static_assert (offsetof (SharedMemory, ring) == 40, "layout");

    std::atomic<bool> desired { false }, quit { false };
    std::atomic<int> status { statusOff };
    std::atomic<int> state { 0 }; // 0=停止 1=送信権あり 2=停止処理中
    std::atomic<int> inFlight { 0 };
    std::atomic<bool> resetPending { true };
    std::thread worker;
    SharedMemory* sharedPtr = nullptr; // ワーカー専用(音声側は触らない)
    uint32_t senderPidValue = 0;       // ワーカー専用

    // 内部SPSCリング: 書き手=音声スレッド、読み手=ワーカー。
    // ringWritePosは音声側だけ、ringReadPosはワーカーだけが進める。
    std::atomic<uint64_t> ringWritePos { 0 };
    std::atomic<uint64_t> ringReadPos { 0 };
    float internalRing[kInternalCap * kChannels] {};
    std::atomic<uint64_t> audioBlockSeq { 0 };
    std::atomic<int> lastBlockFrames48k { 0 };
    std::atomic<uint64_t> droppedFrames { 0 }; // 診断用(満杯/過剰滞留)

    // 音声スレッド専用の変換状態
    juce::AudioBuffer<float> inBuf { 2, 32768 };  // 持ち越し+今ブロック(事前確保)
    juce::AudioBuffer<float> outBuf { 2, 65536 }; // 48kHz変換後(事前確保)
    juce::LagrangeInterpolator interp[2];
    int carryFrames = 0;
    double lastSampleRate = 0.0;
    float lastGain = 1.0f;

   #if JUCE_WINDOWS
    static float sanitize (float x)
    {
        if (! std::isfinite (x)) return 0.0f;
        return juce::jlimit (-1.0f, 1.0f, x);
    }
    static float softClip (float x)
    {
        const float ax = std::abs (x);
        if (ax > 0.95f)
            return std::copysign (
                0.95f + 0.05f * std::tanh ((ax - 0.95f) / 0.05f), x);
        return x;
    }

    // 音声スレッド専用: 変換済み48kHzを内部リングへ入れる。
    // 満杯なら新しい方を捨てる(読み位置はワーカー専用のため
    // 音声側から古い方を追い越せない。満杯はワーカーの長期停止
    // 時のみで、その場合は過剰滞留の破棄でワーカーが鮮度を戻す)。
    void enqueue48k (const float* left, const float* right, int frames)
    {
        if (frames <= 0) return;
        const uint64_t w = ringWritePos.load (std::memory_order_relaxed);
        const uint64_t r = ringReadPos.load (std::memory_order_acquire);
        const uint64_t used = w >= r ? w - r : 0;
        const uint64_t space = used < kInternalCap
                                   ? kInternalCap - used : 0;
        const int n = (int) juce::jmin<uint64_t> ((uint64_t) frames, space);
        for (int i = 0; i < n; ++i)
        {
            const uint32_t slot =
                (uint32_t) ((w + (uint64_t) i) & kInternalMask) * kChannels;
            internalRing[slot] = sanitize (left[i]);
            internalRing[slot + 1] = sanitize (right[i]);
        }
        if (n < frames)
            droppedFrames.fetch_add ((uint64_t) (frames - n),
                                     std::memory_order_relaxed);
        ringWritePos.store (w + (uint64_t) n, std::memory_order_release);
    }

    // 音声スレッド専用: バス音量・ソフトクリップ・48kHz変換をして
    // 内部リングへ。事前確保済みバッファに収まるスライス単位で
    // 処理するので、想定より大きいブロックでも確保は起きない。
    void convertAndEnqueue (const juce::AudioBuffer<float>& vc, int num,
                            double sampleRate, float gain)
    {
        if (resetPending.exchange (false)
            || sampleRate != lastSampleRate)
        {
            interp[0].reset(); interp[1].reset();
            carryFrames = 0;
            lastSampleRate = sampleRate;
            lastGain = gain; // 開始直後に旧ゲインから跳ねない
        }
        // 1スライスの上限: 入力側は持ち越し分を除いた空き、
        // 出力側は48kHz換算でoutBufに収まる量。
        const int inCap = inBuf.getNumSamples();
        const int outCap = outBuf.getNumSamples();
        int sliceCap = (int) (outCap * sampleRate / (double) kRate);
        sliceCap = juce::jlimit (256, juce::jmax (256, inCap - 64),
                                 sliceCap);
        int offset = 0;
        while (offset < num)
        {
            const int room = inCap - carryFrames;
            if (room <= 0) { carryFrames = 0; continue; } // 安全弁
            const int slice = juce::jmin (num - offset,
                                          juce::jmin (sliceCap, room));
            for (int ch = 0; ch < 2; ++ch)
                inBuf.copyFrom (ch, carryFrames, vc, ch, offset, slice);
            // VCバス音量はブロック全体でランプ(持ち越し分は適用済み)。
            // 合算の爆音防止に別デバイス送りと同じソフトクリップ。
            const float gainStart = lastGain + (gain - lastGain)
                * (float) offset / (float) num;
            const float gainEnd = lastGain + (gain - lastGain)
                * (float) (offset + slice) / (float) num;
            for (int ch = 0; ch < 2; ++ch)
            {
                if (gainStart != gainEnd)
                    inBuf.applyGainRamp (ch, carryFrames, slice,
                                         gainStart, gainEnd);
                else if (gainStart != 1.0f)
                    inBuf.applyGain (ch, carryFrames, slice, gainStart);
                auto* d = inBuf.getWritePointer (ch) + carryFrames;
                for (int i = 0; i < slice; ++i)
                    d[i] = sanitize (softClip (d[i]));
            }
            const int total = carryFrames + slice;
            if (sampleRate == (double) kRate)
            {
                enqueue48k (inBuf.getReadPointer (0),
                            inBuf.getReadPointer (1), total);
                carryFrames = 0;
            }
            else
            {
                // 48kHzへ変換。補間の先読み分を次へ持ち越す。
                const double ratio = sampleRate / (double) kRate;
                int outFrames = total > 4
                    ? (int) ((total - 4) / ratio) : 0;
                outFrames = juce::jmin (outFrames, outCap);
                int used = 0;
                if (outFrames > 0)
                    for (int ch = 0; ch < 2; ++ch)
                        used = juce::jmax (used, interp[ch].process (
                            ratio, inBuf.getReadPointer (ch),
                            outBuf.getWritePointer (ch), outFrames,
                            total, 0));
                used = juce::jlimit (0, total, used);
                carryFrames = total - used;
                for (int ch = 0; ch < 2; ++ch)
                {
                    auto* d = inBuf.getWritePointer (ch);
                    for (int i = 0; i < carryFrames; ++i)
                        d[i] = d[used + i];
                }
                enqueue48k (outBuf.getReadPointer (0),
                            outBuf.getReadPointer (1), outFrames);
            }
            offset += slice;
        }
        lastGain = gain;
    }

    bool sharedReady (const SharedMemory* shared) const
    {
        return shared != nullptr
            && shared->magic.load (std::memory_order_acquire) == config.magic
            && shared->version == kVersion
            && shared->sampleRate == kRate
            && shared->channels == kChannels;
    }
    bool senderAlive (const SharedMemory* shared, uint64_t now) const
    {
        if (! sharedReady (shared)) return false;
        if (shared->enabled.load (std::memory_order_acquire) != 1)
            return false;
        const uint64_t hb =
            shared->heartbeatTick.load (std::memory_order_acquire);
        return hb != 0 && hb <= now && now - hb <= kHeartbeatTimeoutMs;
    }

    // ワーカー専用のペーシング状態
    struct PacingState
    {
        bool episodeActive = false; // enabled=1で共有へ書いている
        bool audioSeen = false;     // 今の送信権で音声ブロック受信済み
        uint64_t lastSeenSeq = 0;
        uint64_t lastAudioTick = 0;
        uint64_t sharedWritePos = 0;
        int peakBlock48k = 0;       // 直近の最大ブロック長(48kHz換算)
        uint64_t peakBlockTick = 0;
        double dueAccum = 0.0;      // 書くべきフレーム数の繰り越し
        double lastQpcSec = 0.0;
        double backlogEma = 0.0;    // 内部滞留の平滑値(速度調整用)
    };

    static double qpcSeconds()
    {
        static const double freq = []
        {
            LARGE_INTEGER f {};
            QueryPerformanceFrequency (&f);
            return f.QuadPart > 0 ? (double) f.QuadPart : 1.0;
        }();
        LARGE_INTEGER c {};
        QueryPerformanceCounter (&c);
        return (double) c.QuadPart / freq;
    }

    void flushInternalRing() // ワーカー専用
    {
        ringReadPos.store (ringWritePos.load (std::memory_order_acquire),
                           std::memory_order_release);
    }

    // ワーカー専用: 1回分のペーシング処理(約2ms周期で呼ばれる)。
    // 戻り値false=別送信側に乗っ取られた/外部停止(競合として扱う)。
    bool pacingStep (SharedMemory* shared, PacingState& ps)
    {
        const uint64_t nowTick = (uint64_t) GetTickCount64();
        const double nowSec = qpcSeconds();
        const uint64_t seq = audioBlockSeq.load (std::memory_order_acquire);
        if (seq != ps.lastSeenSeq)
        {
            ps.lastSeenSeq = seq;
            ps.lastAudioTick = nowTick;
            ps.audioSeen = true;
            const int block =
                lastBlockFrames48k.load (std::memory_order_acquire);
            if (block > ps.peakBlock48k)
            {
                ps.peakBlock48k = block;
                ps.peakBlockTick = nowTick;
            }
            else if (block > 0 && block < ps.peakBlock48k / 2
                     && nowTick - ps.peakBlockTick > 2000)
            {
                // ブロック長が恒常的に小さくなったら目標も下げる
                ps.peakBlock48k = block;
                ps.peakBlockTick = nowTick;
            }
        }
        const int blockEst = ps.peakBlock48k > 0 ? ps.peakBlock48k : 512;
        const int primeThreshold =
            juce::jmin (blockEst + kMarginFrames, 8192);
        const double targetMean = juce::jmin (
            blockEst * 0.5 + (double) kMarginFrames, 8192.0);
        uint64_t backlog =
            ringWritePos.load (std::memory_order_acquire)
            - ringReadPos.load (std::memory_order_relaxed);

        if (! ps.episodeActive)
        {
            ps.dueAccum = 0.0;
            ps.lastQpcSec = nowSec;
            ps.backlogEma = (double) backlog;
            if (! ps.audioSeen
                || nowTick - ps.lastAudioTick > kStallSilenceMs)
            {
                // 音声が来ていない/途絶えた: 古い滞留を捨てて待ち直す。
                // enabled=0のままなのでAPOは素通し(実マイク)。
                if (backlog > 0) flushInternalRing();
                ps.audioSeen = false;
                status.store (statusWaitingAudio);
                return true;
            }
            if (backlog < (uint64_t) primeThreshold)
            {
                // プライミング: バースト1回分+余裕が溜まるまで
                // 書き始めない(書き始め直後に滞留が枯れないため)。
                status.store (statusWaitingAudio);
                return true;
            }
            // 溜まり過ぎた分は古い方を捨ててプライミング上限に
            // 合わせる(ブロック2個分溜まってから始めると、余分が
            // 遅延として残るか、捨て過ぎて無音挿入になるため。
            // 開始前なので捨てても聞こえない)。
            if (backlog > (uint64_t) primeThreshold)
            {
                const uint64_t discard =
                    backlog - (uint64_t) primeThreshold;
                ringReadPos.store (
                    ringReadPos.load (std::memory_order_relaxed)
                        + discard,
                    std::memory_order_release);
                droppedFrames.fetch_add (discard,
                                         std::memory_order_relaxed);
                backlog -= discard;
            }
            // 送信開始。書く直前に送信権を再確認する。
            if (shared->senderPid.load (std::memory_order_acquire)
                    != senderPidValue)
                return false;
            ps.sharedWritePos =
                shared->writePos.load (std::memory_order_acquire);
            shared->heartbeatTick.store (nowTick,
                                         std::memory_order_relaxed);
            shared->enabled.store (1, std::memory_order_release);
            ps.episodeActive = true;
            ps.dueAccum = 240.0; // 最初の小刻み書き込みをすぐ出す
            ps.backlogEma = (double) backlog;
            // ここから下の書き込み処理へ続く
        }
        else if (nowTick - ps.lastAudioTick > kStallSilenceMs)
        {
            // 音声ブロック途絶: 無音heartbeatの猶予を超えたので
            // enabled=0にして実マイクへ即フェイルセーフ復帰させる。
            // (ワーカー自体が死んだ場合はheartbeat切れ500msで復帰)
            if (shared->senderPid.load (std::memory_order_acquire)
                    == senderPidValue)
                shared->enabled.store (0, std::memory_order_release);
            ps.episodeActive = false;
            ps.audioSeen = false;
            flushInternalRing();
            status.store (statusWaitingAudio);
            return true;
        }

        // 書くべき量をQPC経過時間から決める。内部滞留の平均が
        // 目標より多ければ最大+0.4%、少なければ-0.4%まで速度を
        // 微調整し、ASIOクロックとQPCのずれを吸収する(APO側の
        // 読み速度調整±0.5%の内側に収める)。
        double dt = nowSec - ps.lastQpcSec;
        ps.lastQpcSec = nowSec;
        dt = juce::jlimit (0.0, 0.1, dt); // 長い停止分の繰り越し禁止
        const double alpha = dt / (dt + 0.25); // 時定数約250ms
        ps.backlogEma += ((double) backlog - ps.backlogEma) * alpha;
        const double adj = juce::jlimit (
            -0.004, 0.004, (ps.backlogEma - targetMean) * 4.17e-6);
        ps.dueAccum += dt * (double) kRate * (1.0 + adj);
        if (ps.dueAccum > kMaxDueFrames) ps.dueAccum = kMaxDueFrames;

        // ワーカー瞬断等で滞留が過剰になったら、古い音を捨てて
        // プライミング上限(滞留の山の頂上)へ戻す。平均目標まで
        // 捨てると次のブロック前に枯れて無音挿入になるため。
        if (backlog > (uint64_t) primeThreshold + 4800)
        {
            const uint64_t discard =
                backlog - (uint64_t) primeThreshold;
            ringReadPos.store (
                ringReadPos.load (std::memory_order_relaxed) + discard,
                std::memory_order_release);
            droppedFrames.fetch_add (discard,
                                     std::memory_order_relaxed);
            backlog -= discard;
            ps.backlogEma = (double) backlog;
        }

        const int writeFrames = juce::jmin (
            (int) ps.dueAccum, kMaxChunkFrames);
        if (writeFrames <= 0)
        {
            status.store (statusSending);
            return true;
        }
        // 書く直前の最終確認: 乗っ取り・外部停止なら書かない
        if (shared->senderPid.load (std::memory_order_acquire)
                != senderPidValue
            || shared->enabled.load (std::memory_order_acquire) != 1)
            return false;
        ps.dueAccum -= (double) writeFrames;

        const int realFrames = (int) juce::jmin<uint64_t> (
            (uint64_t) writeFrames, backlog);
        const uint64_t readPos =
            ringReadPos.load (std::memory_order_relaxed);
        uint64_t pos = ps.sharedWritePos;
        for (int i = 0; i < realFrames; ++i, ++pos)
        {
            const uint32_t srcSlot = (uint32_t) (
                (readPos + (uint64_t) i) & kInternalMask) * kChannels;
            const uint32_t dstSlot =
                (uint32_t) (pos % kRingFrames) * kChannels;
            shared->ring[dstSlot] = internalRing[srcSlot];
            shared->ring[dstSlot + 1] = internalRing[srcSlot + 1];
        }
        if (realFrames > 0)
            ringReadPos.store (readPos + (uint64_t) realFrames,
                               std::memory_order_release);
        // 内部リングが一時的に空でも無音を書く(heartbeat維持)。
        // 音声途絶がkStallSilenceMsを超えたら上の分岐で止まる。
        for (int i = realFrames; i < writeFrames; ++i, ++pos)
        {
            const uint32_t dstSlot =
                (uint32_t) (pos % kRingFrames) * kChannels;
            shared->ring[dstSlot] = 0.0f;
            shared->ring[dstSlot + 1] = 0.0f;
        }
        ps.sharedWritePos = pos;
        // リングへ書いてからwritePosを公開する(ApoSenderと同じ順序)
        shared->writePos.store (pos, std::memory_order_release);
        shared->heartbeatTick.store (nowTick,
                                     std::memory_order_release);
        status.store (statusSending);
        return true;
    }

    void workerLoop()
    {
        // 約2ms周期の書き込みが遅れるとAPO側滞留が枯れるため、
        // 通常より一段だけ優先度を上げる(音声スレッドは超えない)。
        SetThreadPriority (GetCurrentThread(),
                           THREAD_PRIORITY_ABOVE_NORMAL);
        HANDLE mutexHandle = nullptr;
        HANDLE mapHandle = nullptr;
        SharedMemory* shared = nullptr;
        PacingState pacing;
        // 約2ms周期の待ち。高分解能タイマ(Win10 1803以降)を使う。
        // 使えない環境ではSleepの起床が約15ms刻みになり、書く量を
        // QPC経過で決めてもチャンク間隔が開いてAPO側滞留が枯れ
        // 得るため、winmmのtimeBeginPeriod(1)で起床精度を上げる
        // (動的ロードなのでリンク追加は不要。終了時に必ず戻す)。
        HANDLE timerHandle = CreateWaitableTimerExW (
            nullptr, nullptr, 0x00000002 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/,
            TIMER_ALL_ACCESS);
        using TimePeriodFn = UINT (WINAPI*) (UINT);
        HMODULE winmm = nullptr;
        TimePeriodFn timeEndPeriodFn = nullptr;
        if (timerHandle == nullptr)
        {
            winmm = LoadLibraryW (L"winmm.dll");
            if (winmm != nullptr)
            {
                auto beginFn = (TimePeriodFn) GetProcAddress (
                    winmm, "timeBeginPeriod");
                timeEndPeriodFn = (TimePeriodFn) GetProcAddress (
                    winmm, "timeEndPeriod");
                if (beginFn == nullptr || beginFn (1) != 0)
                {
                    timeEndPeriodFn = nullptr;
                    FreeLibrary (winmm);
                    winmm = nullptr;
                }
            }
        }
        auto waitStep = [&]
        {
            if (timerHandle != nullptr)
            {
                LARGE_INTEGER due {};
                due.QuadPart = -20000; // 2ms(100ns単位、相対)
                if (SetWaitableTimer (timerHandle, &due, 0,
                                      nullptr, nullptr, FALSE))
                {
                    WaitForSingleObject (timerHandle, 50);
                    return;
                }
            }
            Sleep (2);
        };
        auto closeAll = [&]
        {
            if (shared != nullptr) UnmapViewOfFile (shared);
            if (mapHandle != nullptr) CloseHandle (mapHandle);
            if (mutexHandle != nullptr) CloseHandle (mutexHandle);
            shared = nullptr; mapHandle = nullptr; mutexHandle = nullptr;
            sharedPtr = nullptr;
        };
        auto stopClaim = [&]
        {
            // 音声側の投入が終わるまで待ってからenabledを落とす。
            // 先に落とすと別送信側が掴んだ直後に旧ブロックが混ざる。
            if (state.load() == 1)
            {
                state.store (2);
                // 音声ブロックは通常数ms。止まったままなら
                // heartbeat切れでAPO側は実マイクへ戻る。
                while (inFlight.load() > 0)
                    Sleep (1);
            }
            if (shared != nullptr
                && shared->senderPid.load (std::memory_order_acquire)
                       == GetCurrentProcessId())
                shared->enabled.store (0, std::memory_order_release);
            pacing = PacingState {};
            flushInternalRing();
            state.store (0);
            closeAll();
        };
        while (! quit.load())
        {
            if (! desired.load())
            {
                if (state.load() == 1 || shared != nullptr
                    || mutexHandle != nullptr)
                    stopClaim();
                status.store (statusOff);
                Sleep (100);
                continue;
            }
            if (state.load() == 1)
            {
                // 送信権保持中: 乗っ取り・形式破壊を見張りながら
                // 小刻みにペーシング書き込みする(v0.61.2)。
                if (shared == nullptr || ! sharedReady (shared)
                    || shared->senderPid.load (
                           std::memory_order_acquire)
                           != GetCurrentProcessId()
                    || (pacing.episodeActive
                        && shared->enabled.load (
                               std::memory_order_acquire) != 1))
                {
                    stopClaim();
                    status.store (statusConflict);
                    Sleep (500);
                    continue;
                }
                if (! pacingStep (shared, pacing))
                {
                    stopClaim();
                    status.store (statusConflict);
                    Sleep (500);
                    continue;
                }
                waitStep();
                continue;
            }
            // 送信権の取得を試みる(失敗したら待って再試行)
            if (mutexHandle == nullptr)
            {
                // ApoSenderと同じミューテックスで二重送信を防ぐ。
                // 新規作成成功時にGetLastErrorが消える保証はないため
                // 先に消す(消さないとOFF→ONで古いALREADY_EXISTSを
                // 読んで永久に競合判定になる。監査指摘)。
                SetLastError (ERROR_SUCCESS);
                mutexHandle = CreateMutexW (
                    nullptr, FALSE,
                    config.mutexName);
                if (mutexHandle == nullptr)
                {
                    status.store (statusError);
                    Sleep (500);
                    continue;
                }
                if (GetLastError() == ERROR_ALREADY_EXISTS)
                {
                    CloseHandle (mutexHandle);
                    mutexHandle = nullptr;
                    status.store (statusConflict);
                    Sleep (1000);
                    continue;
                }
            }
            if (shared == nullptr)
            {
                // APO側(audiodg)が作るのが通常(Global)。OBS向け(Local)は
                // こちらで作る。こちらで作れた場合だけ初期化し、
                // 既存マッピングは決して初期化し直さない。
                // APO向けはaudiodg(Local Service)と共有するため広いDACL。
                // OBS向けは同一ユーザー前提なので既定DACLのまま
                // (別ユーザーへの書き込み権限を渡さない)。
                PSECURITY_DESCRIPTOR descriptor = nullptr;
                if (config.wideDacl
                    && ! ConvertStringSecurityDescriptorToSecurityDescriptorW (
                        L"D:(A;;GA;;;AU)(A;;GA;;;LS)(A;;GA;;;SY)",
                        SDDL_REVISION_1, &descriptor, nullptr))
                {
                    status.store (statusError);
                    Sleep (500);
                    continue;
                }
                SECURITY_ATTRIBUTES attrs {};
                attrs.nLength = sizeof (attrs);
                attrs.lpSecurityDescriptor = descriptor;
                attrs.bInheritHandle = FALSE;
                SetLastError (ERROR_SUCCESS);
                mapHandle = CreateFileMappingW (
                    INVALID_HANDLE_VALUE, &attrs, PAGE_READWRITE, 0,
                    (DWORD) sizeof (SharedMemory),
                    config.mappingName);
                const DWORD err = GetLastError();
                if (descriptor != nullptr) LocalFree (descriptor);
                if (mapHandle == nullptr)
                {
                    // Global作成権限が無い通常ケース(APO向け)。Discord等の
                    // マイク使用が始まってAPOが作るまで待つ。
                    status.store (statusWaiting);
                    Sleep (500);
                    continue;
                }
                void* view = MapViewOfFile (mapHandle, FILE_MAP_ALL_ACCESS,
                                            0, 0, sizeof (SharedMemory));
                if (view == nullptr)
                {
                    CloseHandle (mapHandle);
                    mapHandle = nullptr;
                    status.store (statusError);
                    Sleep (500);
                    continue;
                }
                shared = static_cast<SharedMemory*> (view);
                if (err != ERROR_ALREADY_EXISTS)
                {
                    shared->version = kVersion;
                    shared->sampleRate = kRate;
                    shared->channels = kChannels;
                    shared->writePos.store (0, std::memory_order_relaxed);
                    shared->heartbeatTick.store (0, std::memory_order_relaxed);
                    shared->enabled.store (0, std::memory_order_relaxed);
                    shared->senderPid.store (0, std::memory_order_relaxed);
                    std::memset (shared->ring, 0, sizeof (shared->ring));
                    shared->magic.store (config.magic, std::memory_order_release);
                }
            }
            if (! sharedReady (shared))
            {
                const bool wrongFormat =
                    shared->magic.load (std::memory_order_acquire) == config.magic;
                status.store (wrongFormat ? statusError : statusWaiting);
                if (wrongFormat)
                {
                    closeAll(); // 形式が合う側が作り直すまで手を引く
                    Sleep (1000);
                }
                else
                    Sleep (200); // 作成側の初期化待ち
                continue;
            }
            const uint64_t now = (uint64_t) GetTickCount64();
            if (senderAlive (shared, now)
                && shared->senderPid.load (std::memory_order_acquire)
                       != GetCurrentProcessId())
            {
                status.store (statusConflict);
                Sleep (1000);
                continue;
            }
            // 送信権を取る。別セッション同時claimの窓はワーカーの
            // senderPid照合(約2ms周期)でbounded(許容。Global
            // ミューテックス化は将来課題)。
            // writePosはリセットしない(消費者側の
            // 読み位置が単調な通し番号として意味を持ち続けるため)。
            // v0.61.2: enabledはまだ立てない。音声が溜まって
            // プライミングが済んでからpacingStepが立てる
            // (音声デバイス停止中に無音でマイクを差し替えない)。
            senderPidValue = GetCurrentProcessId();
            shared->senderPid.store (senderPidValue,
                                     std::memory_order_relaxed);
            shared->heartbeatTick.store (0, std::memory_order_relaxed);
            shared->enabled.store (0, std::memory_order_release);
            pacing = PacingState {};
            pacing.lastSeenSeq =
                audioBlockSeq.load (std::memory_order_acquire);
            pacing.sharedWritePos =
                shared->writePos.load (std::memory_order_acquire);
            flushInternalRing();
            lastBlockFrames48k.store (0, std::memory_order_relaxed);
            resetPending.store (true);
            sharedPtr = shared;
            state.store (1); // 音声側の投入開始を許可
            status.store (statusWaitingAudio);
        }
        if (state.load() == 1 || shared != nullptr
            || mutexHandle != nullptr)
            stopClaim();
        else
            closeAll();
        if (timerHandle != nullptr) CloseHandle (timerHandle);
        if (timeEndPeriodFn != nullptr) timeEndPeriodFn (1);
        if (winmm != nullptr) FreeLibrary (winmm);
    }
   #endif // JUCE_WINDOWS
};

// APO自動導入(v0.62): 設定「出力分け」タブの導入/元に戻す。
// windows.hは上のVCバス→APO送信節で取り込み済み。
#include "ApoInstaller.h"
// 再生APO吸収(v0.64.10): 逆向き共有メモリ契約と再生APO自動導入。
#include "Apo/RenderApoShared.h"
#include "RenderApoInstaller.h"
// OBS直結(v0.63): 共有メモリ契約とプラグイン導入。
#include "Obs/ObsShared.h"
#include "ObsInstaller.h"

// ===== アプリ音声取り込み(v0.30) =====
// Windowsのプロセスループバック(Win10 2004以降)で、ソフト単位
// (ブラウザ/Discord/ゲーム等)の音声をチャンネル入力として取り込む。
// 一覧は「今音を出しているアプリ」だけ（オーディオセッション列挙）。
// キャプチャは専用スレッドでInputFeedのリングへ書き、読み側は
// 別デバイス入力と同じリサンプリング経路を使う。
#if JUCE_WINDOWS
 #include <objidl.h>
 #include <mmdeviceapi.h>
 #include <audioclient.h>
 #include <audiopolicy.h>
 #include <audioclientactivationparams.h>
 #include <ksmedia.h>
#endif

struct AppAudioChoice { juce::String exeName; int pid = 0; };

#if JUCE_WINDOWS
inline std::vector<AppAudioChoice> enumerateAppAudioChoices()
{
    std::vector<AppAudioChoice> result;
    const HRESULT coHr = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
    const bool needUninit = SUCCEEDED (coHr);
    IMMDeviceEnumerator* enumerator = nullptr;
    if (SUCCEEDED (CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr,
                                     CLSCTX_ALL, __uuidof (IMMDeviceEnumerator),
                                     (void**) &enumerator))
        && enumerator != nullptr)
    {
        // 既定出力だけでなく全ての再生デバイスのセッションを見る(v0.30.1)。
        // Discord等で出力先を既定以外にしていると、既定だけでは一覧に出ない。
        std::vector<IMMDevice*> devices;
        IMMDeviceCollection* collection = nullptr;
        if (SUCCEEDED (enumerator->EnumAudioEndpoints (eRender, DEVICE_STATE_ACTIVE,
                                                       &collection))
            && collection != nullptr)
        {
            UINT count = 0;
            collection->GetCount (&count);
            for (UINT i = 0; i < count; ++i)
            {
                IMMDevice* dev = nullptr;
                if (SUCCEEDED (collection->Item (i, &dev)) && dev != nullptr)
                    devices.push_back (dev);
            }
            collection->Release();
        }
        if (devices.empty()) // 列挙に失敗したら既定出力だけでも見る
        {
            IMMDevice* dev = nullptr;
            if (SUCCEEDED (enumerator->GetDefaultAudioEndpoint (eRender, eConsole, &dev))
                && dev != nullptr)
                devices.push_back (dev);
        }
        for (auto* device : devices)
        {
            IAudioSessionManager2* manager = nullptr;
            IAudioSessionEnumerator* sessions = nullptr;
            if (SUCCEEDED (device->Activate (__uuidof (IAudioSessionManager2), CLSCTX_ALL,
                                             nullptr, (void**) &manager))
                && manager != nullptr
                && SUCCEEDED (manager->GetSessionEnumerator (&sessions))
                && sessions != nullptr)
            {
                int count = 0;
                sessions->GetCount (&count);
                for (int i = 0; i < count; ++i)
                {
                    IAudioSessionControl* control = nullptr;
                    if (FAILED (sessions->GetSession (i, &control)) || control == nullptr)
                        continue;
                    IAudioSessionControl2* control2 = nullptr;
                    if (SUCCEEDED (control->QueryInterface (__uuidof (IAudioSessionControl2),
                                                            (void**) &control2))
                        && control2 != nullptr)
                    {
                        DWORD pid = 0;
                        const bool isSystem = control2->IsSystemSoundsSession() == S_OK;
                        if (! isSystem && SUCCEEDED (control2->GetProcessId (&pid)) && pid != 0
                            && pid != (DWORD) GetCurrentProcessId())
                        {
                            bool dup = false;
                            for (auto& existing : result)
                                if (existing.pid == (int) pid) dup = true;
                            if (! dup)
                            {
                                juce::String exe = "PID " + juce::String ((int) pid);
                                if (HANDLE proc = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION,
                                                               FALSE, pid))
                                {
                                    wchar_t path[MAX_PATH] = {};
                                    DWORD len = MAX_PATH;
                                    if (QueryFullProcessImageNameW (proc, 0, path, &len))
                                        exe = juce::File (juce::String (path)).getFileName();
                                    CloseHandle (proc);
                                }
                                result.push_back ({ exe, (int) pid });
                            }
                        }
                        control2->Release();
                    }
                    control->Release();
                }
            }
            if (sessions != nullptr) sessions->Release();
            if (manager != nullptr) manager->Release();
            device->Release();
        }
        enumerator->Release();
    }
    if (needUninit) CoUninitialize();
    return result;
}

class AppAudioCapture
{
public:
    ~AppAudioCapture() { stop(); }
    bool isRunning() const { return running.load(); }
    int pid() const { return currentPid; }

    bool start (int pid, InputFeed& feed, juce::String& error)
    {
        stop();
        feedPtr = &feed;
        const HRESULT coHr = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
        const bool needUninit = SUCCEEDED (coHr);

        struct Handler : public IActivateAudioInterfaceCompletionHandler
        {
            std::atomic<ULONG> refCount { 1 };
            HANDLE doneEvent = CreateEventW (nullptr, TRUE, FALSE, nullptr);
            IAudioClient* client = nullptr;
            HRESULT result = E_FAIL;
            HRESULT STDMETHODCALLTYPE QueryInterface (REFIID iid, void** ppv) override
            {
                if (iid == __uuidof (IUnknown)
                    || iid == __uuidof (IActivateAudioInterfaceCompletionHandler)
                    || iid == __uuidof (IAgileObject))
                {
                    *ppv = static_cast<IActivateAudioInterfaceCompletionHandler*> (this);
                    AddRef();
                    return S_OK;
                }
                *ppv = nullptr;
                return E_NOINTERFACE;
            }
            ULONG STDMETHODCALLTYPE AddRef() override { return ++refCount; }
            ULONG STDMETHODCALLTYPE Release() override
            {
                const ULONG n = --refCount;
                if (n == 0) delete this;
                return n;
            }
            HRESULT STDMETHODCALLTYPE ActivateCompleted (
                IActivateAudioInterfaceAsyncOperation* op) override
            {
                HRESULT hr = E_FAIL;
                IUnknown* unknown = nullptr;
                if (op != nullptr && SUCCEEDED (op->GetActivateResult (&hr, &unknown))
                    && SUCCEEDED (hr) && unknown != nullptr)
                {
                    unknown->QueryInterface (__uuidof (IAudioClient), (void**) &client);
                    unknown->Release();
                }
                result = client != nullptr ? S_OK : (FAILED (hr) ? hr : E_FAIL);
                SetEvent (doneEvent);
                return S_OK;
            }
            ~Handler() { if (doneEvent != nullptr) CloseHandle (doneEvent); }
        };

        AUDIOCLIENT_ACTIVATION_PARAMS params {};
        params.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
        params.ProcessLoopbackParams.TargetProcessId = (DWORD) pid;
        params.ProcessLoopbackParams.ProcessLoopbackMode =
            PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
        PROPVARIANT prop {};
        prop.vt = VT_BLOB;
        prop.blob.cbSize = sizeof (params);
        prop.blob.pBlobData = (BYTE*) &params;

        auto* handler = new Handler();
        IActivateAudioInterfaceAsyncOperation* asyncOp = nullptr;
        HRESULT hr = ActivateAudioInterfaceAsync (
            VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof (IAudioClient),
            &prop, handler, &asyncOp);
        if (SUCCEEDED (hr))
        {
            if (WaitForSingleObject (handler->doneEvent, 5000) != WAIT_OBJECT_0)
            {
                // 完了コールバックが後から来る可能性があるため、handlerは
                // 解放せず意図的に残す(v0.30.1。解放すると解放済みメモリを
                // 触られて落ちる。Microsoftの注意書き通り)。
                if (asyncOp != nullptr) asyncOp->Release();
                error = juce::String::fromUTF8 ("アプリ音声を開けませんでした (タイムアウト)");
                if (needUninit) CoUninitialize();
                feedPtr = nullptr; return false;
            }
            hr = handler->result;
            audioClient = handler->client;
            handler->client = nullptr;
        }
        if (asyncOp != nullptr) asyncOp->Release();
        handler->Release();
        if (FAILED (hr) || audioClient == nullptr)
        {
            error = juce::String::fromUTF8 ("アプリ音声を開けませんでした (HRESULT 0x")
                  + juce::String::toHexString ((int) hr) + ")";
            releaseClient();
            if (needUninit) CoUninitialize();
            feedPtr = nullptr; return false;
        }

        // 公式サンプルと同じWAVEFORMATEXTENSIBLE(float 48kHz ステレオ)で開く
        WAVEFORMATEXTENSIBLE fmt {};
        fmt.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
        fmt.Format.nChannels = 2;
        fmt.Format.nSamplesPerSec = 48000;
        fmt.Format.wBitsPerSample = 32;
        fmt.Format.nBlockAlign = fmt.Format.nChannels * fmt.Format.wBitsPerSample / 8;
        fmt.Format.nAvgBytesPerSec = fmt.Format.nSamplesPerSec * fmt.Format.nBlockAlign;
        fmt.Format.cbSize = sizeof (fmt) - sizeof (WAVEFORMATEX);
        fmt.Samples.wValidBitsPerSample = 32;
        fmt.dwChannelMask = SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
        fmt.SubFormat = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
        hr = audioClient->Initialize (AUDCLNT_SHAREMODE_SHARED,
                                      AUDCLNT_STREAMFLAGS_LOOPBACK
                                          | AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
                                      0, 0, &fmt.Format, nullptr);
        if (SUCCEEDED (hr))
            hr = audioClient->GetService (__uuidof (IAudioCaptureClient),
                                          (void**) &captureClient);
        captureEvent = CreateEventW (nullptr, FALSE, FALSE, nullptr);
        if (SUCCEEDED (hr) && captureEvent != nullptr)
            hr = audioClient->SetEventHandle (captureEvent);
        if (SUCCEEDED (hr))
            hr = audioClient->Start();
        if (FAILED (hr))
        {
            if (needUninit) CoUninitialize();
            error = juce::String::fromUTF8 ("アプリ音声の開始に失敗しました (HRESULT 0x")
                  + juce::String::toHexString ((int) hr) + ")";
            releaseClient();
            feedPtr = nullptr; return false;
        }
        // COM初期化はstopまで保持する(v0.30.1)。先にCoUninitializeすると
        // キャプチャスレッドが使うIAudioClientが切断される場合がある。
        comInitOnCaller = needUninit;
        currentPid = pid;
        feed.flushPending.store (true);
        feed.sampleRate.store (48000.0);
        feed.blockSize.store (480);
        feed.running.store (true);
        running.store (true);
        thread = std::thread ([this] { captureLoop(); });
        return true;
    }

    void stop()
    {
        running.store (false);
        if (thread.joinable())
            thread.join();
        releaseClient();
        currentPid = 0;
        if (feedPtr != nullptr)
            feedPtr->running.store (false);
        feedPtr = nullptr;
        if (comInitOnCaller) { CoUninitialize(); comInitOnCaller = false; }
    }

private:
    void releaseClient()
    {
        if (audioClient != nullptr) { audioClient->Stop(); }
        if (captureClient != nullptr) { captureClient->Release(); captureClient = nullptr; }
        if (audioClient != nullptr) { audioClient->Release(); audioClient = nullptr; }
        if (captureEvent != nullptr) { CloseHandle (captureEvent); captureEvent = nullptr; }
    }
    void captureLoop()
    {
        const HRESULT coHr = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
        bool failed = false;
        while (running.load() && ! failed)
        {
            if (WaitForSingleObject (captureEvent, 100) != WAIT_OBJECT_0)
                continue;
            UINT32 packet = 0;
            HRESULT hr = captureClient != nullptr
                             ? captureClient->GetNextPacketSize (&packet) : E_FAIL;
            if (FAILED (hr)) { failed = true; break; } // デバイス無効化等は回復しない
            while (running.load() && packet > 0)
            {
                BYTE* data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                hr = captureClient->GetBuffer (&data, &frames, &flags,
                                               nullptr, nullptr);
                if (FAILED (hr)) { failed = true; break; }
                if (frames == 0) { captureClient->ReleaseBuffer (0); break; } // 空パケットで回り続けない
                if (feedPtr != nullptr)
                {
                    feedPtr->pushInterleaved ((const float*) data, (int) frames, 2,
                                              (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0);
                    // 実パケットの塊を溜まり計算へ反映する(v0.64.12)。
                    // 固定480想定より大きい塊で届くと谷が割れて枯渇する
                    // ため、大きい方へ即追随し小さい方へは戻す。単発の
                    // 大パケット(合体配送)で目標が跳ねたままにならない
                    // よう上限1024・減衰0.98/パケットにする(監査対応:
                    // 持続的に大きい塊なら毎回再び上がるので追随は保ち、
                    // 単発なら約0.3秒で通常へ戻る)。
                    const int prev = feedPtr->blockSize.load();
                    feedPtr->blockSize.store (juce::jlimit (128, 1024,
                        juce::jmax ((int) frames, (int) (prev * 0.98))));
                }
                captureClient->ReleaseBuffer (frames);
                hr = captureClient->GetNextPacketSize (&packet);
                if (FAILED (hr)) { failed = true; break; }
            }
        }
        if (failed)
        {
            // アプリ終了等で取り込みが死んだら「停止中」表示になるよう
            // フィードを止める(v0.30.1。無音のまま鳴っている表示にしない)。
            if (feedPtr != nullptr) feedPtr->running.store (false);
            running.store (false);
        }
        if (SUCCEEDED (coHr)) CoUninitialize();
    }

    InputFeed* feedPtr = nullptr;
    IAudioClient* audioClient = nullptr;
    IAudioCaptureClient* captureClient = nullptr;
    HANDLE captureEvent = nullptr;
    std::thread thread;
    std::atomic<bool> running { false };
    int currentPid = 0;
    bool comInitOnCaller = false;
};
#else
inline std::vector<AppAudioChoice> enumerateAppAudioChoices() { return {}; }
class AppAudioCapture
{
public:
    bool isRunning() const { return false; }
    int pid() const { return 0; }
    bool start (int, InputFeed&, juce::String& error)
    {
        error = juce::String::fromUTF8 ("アプリ音声取り込みはWindows専用です");
        return false;
    }
    void stop() {}
};
#endif



// ===== 再生APO吸収の受信(v0.64.10) =====
// 未使用の再生エンドポイントへ入れたGFX APO(TvVsmRenderApo.dll)が、
// TVVSM受信中だけそのエンドポイントを無音化してフロントL/Rを共有
// メモリリング(48kHzステレオ)へ書く。ここは受信側: ワーカースレッド
// がheartbeat/enabledを維持し、リングを読んで既存の別デバイス入力
// フィードへ流す(溜まり/リサンプル/EQ等のFXはそのまま掛かる)。
// ゲーム音をEQして耳へ返す時、アプリ音声取り込みでは元音を消せず
// 二重になるが、吸収経路は元音自体を止めるので二重にならない。
// TVVSMを閉じる/chを外すとenabledを落とし、APOは素通しに戻る
// (未使用デバイスなので無音のまま)。クラッシュでもheartbeat切れ
// 500msで素通しに戻る。複数chで選ばれた場合は同一フィードを共用
// する(吸収は1つ、EQ違いの複数chが可能)。別TVVSMが受信中なら
// 競合として待機し、横取りしない。
#if JUCE_WINDOWS
class RenderApoCapture
{
public:
    enum Status : int
    {
        statusOff = 0,       // 未使用
        statusWaiting = 1,   // APO待ち(未導入/再起動前/ゲーム未再生等)
        statusReceiving = 2, // 受信中
        statusConflict = 3,  // 別TVVSMが受信中
        statusError = 4,
        statusUnsupported = 5
    };
    ~RenderApoCapture() { stop(); }
    bool isRunning() const { return running.load(); }
    int getStatus() const { return status.load(); }
    // 共有リング側の溜まり(遅延表示用。フィード側の溜まりと合算する)
    uint64_t backlogFrames() const { return backlog.load(); }
    uint32_t writerRate() const { return rate.load(); }

    bool start (InputFeed& feed, juce::String& error)
    {
        stop();
        feedPtr = &feed;
        feed.flushPending.store (true);
        feed.sampleRate.store (48000.0);
        // APOはエンジン周期(目安10ms=480フレーム)の塊で書く。
        // 実測した塊の大きさで後から追随させる(溜まり目標の計算用)。
        feed.blockSize.store (480);
        // 溜まり下限768(16ms, v0.64.11): APOの塊(目安480)+受信
        // ワーカー起床の揺れで谷が0を割ると周期的に枯渇して
        // パチパチする。平均16msまで溜めて谷に余裕を持たせる。
        feed.minTargetFrames.store (768);
        feed.running.store (true);
        quit.store (false);
        status.store (statusWaiting);
        try { thread = std::thread ([this] { workerLoop(); }); }
        catch (...)
        {
            feed.running.store (false);
            feed.minTargetFrames.store (0);
            feedPtr = nullptr;
            status.store (statusError);
            error = juce::String::fromUTF8 ("APO吸収の受信スレッドを開始できませんでした");
            return false;
        }
        running.store (true);
        return true;
    }
    void stop()
    {
        quit.store (true);
        if (thread.joinable())
            thread.join(); // ワーカーがenabledを落としてから戻る
        running.store (false);
        status.store (statusOff);
        backlog.store (0);
        if (feedPtr != nullptr)
        {
            feedPtr->running.store (false);
            feedPtr->minTargetFrames.store (0);
        }
        feedPtr = nullptr;
    }

private:
    void workerLoop()
    {
        // 約2ms周期の受信が遅れるとフィードが枯れてパチパチする
        // (v0.64.11)。送信側ワーカーと同じく優先度を一段上げ、
        // 高分解能タイマーで待つ。Sleep(2)は環境により約15ms刻み
        // になり、その間フィードへ何も入らず谷が0を割っていた。
        SetThreadPriority (GetCurrentThread(),
                           THREAD_PRIORITY_ABOVE_NORMAL);
        HANDLE timerHandle = CreateWaitableTimerExW (
            nullptr, nullptr, 0x00000002 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/,
            TIMER_ALL_ACCESS);
        using TimePeriodFn = UINT (WINAPI*) (UINT);
        HMODULE winmm = nullptr;
        TimePeriodFn timeEndPeriodFn = nullptr;
        if (timerHandle == nullptr)
        {
            winmm = LoadLibraryW (L"winmm.dll");
            if (winmm != nullptr)
            {
                auto beginFn = (TimePeriodFn) GetProcAddress (
                    winmm, "timeBeginPeriod");
                timeEndPeriodFn = (TimePeriodFn) GetProcAddress (
                    winmm, "timeEndPeriod");
                if (beginFn == nullptr || beginFn (1) != 0)
                {
                    timeEndPeriodFn = nullptr;
                    FreeLibrary (winmm);
                    winmm = nullptr;
                }
            }
        }
        auto waitStep = [&]
        {
            if (timerHandle != nullptr)
            {
                LARGE_INTEGER due {};
                due.QuadPart = -20000; // 2ms
                if (SetWaitableTimer (timerHandle, &due, 0,
                                      nullptr, nullptr, FALSE))
                {
                    WaitForSingleObject (timerHandle, 50);
                    return;
                }
            }
            Sleep (2);
        };
        RenderApoSharedMapping mapping;
        RenderApoReader reader;
        std::vector<float> buf (4096 * 2);
        const uint32_t pid = (uint32_t) GetCurrentProcessId();
        uint64_t lastWritePos = 0;
        uint64_t lastAdvanceTick = 0;
        double burstEstimate = 480.0;
        while (! quit.load())
        {
            if (mapping.view == nullptr)
            {
                // Global名前空間の作成権限が無い通常ユーザーは、APO
                // (audiodg)が作るまで開けない。その間はAPO待ち表示で
                // 再試行する(ゲームを対象デバイスで鳴らすとAPOが作る)。
                if (! RenderApoSharedCreateOrOpen (mapping))
                {
                    status.store (statusWaiting);
                    Sleep (200);
                    continue;
                }
                if (mapping.created)
                    RenderApoSharedInitialize (mapping.view);
                reader.Reset();
                lastWritePos = 0;
                lastAdvanceTick = 0;
            }
            auto* shared = mapping.view;
            if (! RenderApoSharedIsReady (shared))
            {
                status.store (statusWaiting);
                Sleep (50);
                continue;
            }
            const uint64_t now = GetTickCount64();
            if (! RenderApoReceiverTouch (shared, pid, now))
            {
                status.store (statusConflict);
                backlog.store (0);
                Sleep (100);
                continue;
            }
            // リング→フィード。読める分は全部移す(共有側に溜めない)。
            for (;;)
            {
                const uint32_t n = reader.Poll (shared, buf.data(), 4096);
                if (n == 0) break;
                if (feedPtr != nullptr)
                    feedPtr->pushInterleaved (buf.data(), (int) n, 2, false);
                if (n < 4096) break;
            }
            backlog.store (reader.Backlog (shared));
            rate.store (shared->writerRate.load (std::memory_order_acquire));
            const uint64_t writePos =
                shared->writePos.load (std::memory_order_acquire);
            if (writePos != lastWritePos)
            {
                const uint64_t burst = writePos > lastWritePos
                    ? writePos - lastWritePos : 0;
                if (burst >= 32 && burst <= 8192 && feedPtr != nullptr)
                {
                    // APOは64フレームごとにwritePosを公開するため
                    // 観測deltaは塊そのものより小さい。下限480を
                    // 割らせないと溜まり計算が痩せて枯渇する(v0.64.11)。
                    burstEstimate = juce::jmax (burstEstimate * 0.995, 480.0,
                        (double) juce::jmin<uint64_t> (burst, 1024));
                    feedPtr->blockSize.store (
                        juce::jlimit (128, 1024, (int) burstEstimate));
                }
                lastWritePos = writePos;
                lastAdvanceTick = now;
            }
            status.store (lastAdvanceTick != 0 && now - lastAdvanceTick <= 700
                              ? statusReceiving : statusWaiting);
            waitStep();
        }
        if (timerHandle != nullptr) CloseHandle (timerHandle);
        if (timeEndPeriodFn != nullptr) timeEndPeriodFn (1);
        if (winmm != nullptr) FreeLibrary (winmm);
        // chを外す/終了: enabledを落としてAPOを素通しへ戻す。
        if (mapping.view != nullptr)
            RenderApoReceiverStop (mapping.view, pid);
        RenderApoSharedClose (mapping);
    }

    InputFeed* feedPtr = nullptr;
    std::thread thread;
    std::atomic<bool> running { false }, quit { false };
    std::atomic<int> status { statusOff };
    std::atomic<uint64_t> backlog { 0 };
    std::atomic<uint32_t> rate { 0 };
};
#else
class RenderApoCapture
{
public:
    enum Status : int { statusOff = 0, statusWaiting = 1,
                        statusReceiving = 2, statusConflict = 3,
                        statusError = 4, statusUnsupported = 5 };
    bool isRunning() const { return false; }
    int getStatus() const { return statusUnsupported; }
    uint64_t backlogFrames() const { return 0; }
    uint32_t writerRate() const { return 0; }
    bool start (InputFeed&, juce::String& error)
    {
        error = juce::String::fromUTF8 ("APO吸収はWindows専用です");
        return false;
    }
    void stop() {}
};
#endif

// 音声同期(v0.32): チャンネルごとの遅延線。主軸チャンネルより速い経路を
// 遅らせてタイミングを揃える（遅い経路は早められない）。
// 遅延量の変更は、大きい変更は約10msのクロスフェード、小さい変更は
// ゆっくり追従（スルー）にして、ぶつ切り・クリックを避ける。
struct SyncDelay
{
    static constexpr int ringSize = 65536; // 48kHzで約1.36秒分（上限250msに十分）
    std::vector<float> ring[2] { std::vector<float> (ringSize, 0.0f),
                                 std::vector<float> (ringSize, 0.0f) };
    int writePos = 0;
    double current = 0.0;   // 現在の遅延（サンプル）
    double fadeFrom = 0.0, fadeTo = 0.0;
    int fadePos = 0, fadeLen = 0; // fadeLen>0の間クロスフェード中

    void reset()
    {
        for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0f);
        writePos = 0; current = 0.0; fadeLen = 0; fadePos = 0;
    }
    float readAt (int ch, double delay) const
    {
        const double pos = (double) writePos - delay;
        const double fl = std::floor (pos);
        const int i0 = (int) fl & (ringSize - 1); // ringSizeは2の冪(v0.33)
        const int i1 = (i0 + 1) & (ringSize - 1);
        const float frac = (float) (pos - fl);
        return ring[ch][(size_t) i0] * (1.0f - frac) + ring[ch][(size_t) i1] * frac;
    }
    // 音声スレッド専用。bufをその場で遅らせる。snap=trueは即時寄せ（クロスフェード）
    void process (juce::AudioBuffer<float>& buf, int num, double target, bool snap, double sr)
    {
        target = juce::jlimit (0.0, (double) ringSize - 4096.0, target);
        if (fadeLen <= 0)
        {
            if ((snap && std::abs (target - current) > 0.5)
                || std::abs (target - current) > 64.0)
            {
                fadeFrom = current; fadeTo = target;
                fadePos = 0;
                fadeLen = juce::jmax (32, (int) (sr * 0.010)); // 約10ms
            }
            else // 小さい変更はゆっくり追従（自動モードのドリフト補正用）
                current += juce::jlimit (-num * 0.005 - 0.05, num * 0.005 + 0.05,
                                         target - current);
        }
        else
            fadeTo = target; // フェード中に目標が動いたら終点だけ更新
        // v0.33: 遅延0の定常時は履歴の書き込みだけ行い、読み側の補間計算を省く
        // (書いた直後を読むのと同じ結果。後から遅延を増やしても履歴は揃っている)。
        if (fadeLen <= 0 && current == 0.0 && target == 0.0)
        {
            const float* in0 = buf.getReadPointer (0);
            const float* in1 = buf.getReadPointer (1);
            for (int i = 0; i < num; ++i)
            {
                ring[0][(size_t) writePos] = in0[i];
                ring[1][(size_t) writePos] = in1[i];
                writePos = (writePos + 1) & (ringSize - 1);
            }
            return;
        }
        for (int i = 0; i < num; ++i)
        {
            float in[2] = { buf.getSample (0, i), buf.getSample (1, i) };
            for (int ch = 0; ch < 2; ++ch)
                ring[ch][(size_t) writePos] = in[ch];
            float out[2];
            if (fadeLen > 0)
            {
                const float t = fadeLen > 1 ? (float) fadePos / (float) (fadeLen - 1) : 1.0f;
                for (int ch = 0; ch < 2; ++ch)
                    out[ch] = readAt (ch, fadeFrom) * (1.0f - t)
                            + readAt (ch, fadeTo) * t;
                if (++fadePos >= fadeLen) { current = fadeTo; fadeLen = 0; fadePos = 0; }
            }
            else
                for (int ch = 0; ch < 2; ++ch)
                    out[ch] = readAt (ch, current);
            buf.setSample (0, i, out[0]);
            buf.setSample (1, i, out[1]);
            writePos = (writePos + 1) & (ringSize - 1);
        }
    }
};

// 長いデバイス名を左へ流すループ表示(v0.54 たみ指定)。
// 収まる名前は止まったまま。はみ出す時だけ、間隔を空けて
// 同じ文字列を繰り返し描き、切れ目なく左へ流す。
class MarqueeLabel : public juce::Component,
                     public juce::SettableTooltipClient,
                     private juce::Timer
{
public:
    void setText (const juce::String& newText, juce::NotificationType)
    {
        if (text == newText) return;
        text = newText;
        offset = 0.0f;
        updateTimer();
        repaint();
    }
    juce::String getText() const { return text; }
    void setFont (juce::FontOptions f) { font = juce::Font (f); updateTimer(); repaint(); }
    void resized() override { updateTimer(); }
    void visibilityChanged() override
    {
        if (isVisible()) updateTimer(); else stopTimer();
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (ui::muted);
        g.setFont (font);
        const float textW = textWidth();
        const auto area = getLocalBounds().toFloat();
        if (textW <= area.getWidth())
        {
            g.drawText (text, area, juce::Justification::centredLeft, false);
            return;
        }
        const float cycle = textW + gap;
        const float x = area.getX() - offset;
        for (float dx : { x, x + cycle })
            g.drawText (text,
                        juce::Rectangle<float> (dx, area.getY(), textW, area.getHeight()),
                        juce::Justification::centredLeft, false);
    }
private:
    float textWidth() const
    {
        return juce::GlyphArrangement::getStringWidth (font, text);
    }
    void updateTimer()
    {
        if (textWidth() > (float) getWidth() && getWidth() > 0)
            startTimer (50);
        else
        {
            stopTimer();
            offset = 0.0f;
        }
    }
    void timerCallback() override
    {
        if (! isShowing()) return;
        const float cycle = textWidth() + gap;
        offset += 1.6f; // 約32px/秒
        if (offset >= cycle) offset -= cycle;
        repaint();
    }
    juce::String text;
    juce::Font font { ui::fontHeading() };
    float offset = 0.0f;
    static constexpr float gap = 48.0f;
};

struct ChannelStrip
{
    // FXチェーン(v0.64.5 バス別FX): chain=共通(全バスへ届く前段)、
    // busChains[0]=耳だけ [1]=配信だけ [2]=VCだけ。共通処理後の
    // バス別コピーへ後段として掛かる。空なら従来と完全に同じ音。
    std::vector<std::unique_ptr<PluginSlot>> chain;
    std::array<std::vector<std::unique_ptr<PluginSlot>>, 3> busChains;
    juce::TextEditor nameEditor;
    juce::ComboBox deviceBox;
    juce::Label deviceLabel;
    juce::ComboBox typeBox;   // audio type（WASAPI/ASIO等）。デバイス一覧と分ける(v0.27)
    juce::Label typeLabel;
    IconButton gearButton { IconButton::Kind::gear }; // 設定の歯車(v0.58)
    juce::String desiredType, desiredName; // 選択意図（保存復元・再列挙で使う。desiredName空=メインと同じ）
    IconButton deviceRefreshButton { IconButton::Kind::refresh };
    juce::ComboBox inputBox;
    MarqueeLabel deviceSummaryLabel; // 表には要約だけ。長い名前は流れる(v0.54)
    juce::Slider inGainSlider, streamSlider, talkbackSlider, panSlider;
    juce::Label inGainLabel, streamLabel, talkbackLabel, panLabel, inputLabel;
    // VC送り(v0.34 出力分け): VCバスへの送り量。設定で調整する
    juce::Slider vcSlider;
    juce::Label vcLabel;
    std::atomic<float> vcGain { 1.0f };
    std::atomic<float> lastVcL { 0.0f }, lastVcR { 0.0f };
    std::atomic<float> lastStreamL { 0.0f }, lastStreamR { 0.0f }; // 配信送り平滑化(v0.34)
    // DIRECT(v0.34): 耳には素の声(FX前)を返し、配信/VCは処理済みのまま
    IconButton directButton { IconButton::Kind::direct }; // DIRECTバイパス図(v0.58)
    std::atomic<bool> direct { false };
    IconButton muteButton { IconButton::Kind::mute }; // スピーカー+斜線(v0.57.1)
    IconButton soloButton { IconButton::Kind::solo }; // スペアナ棒グラフ(v0.57.2)
    StripTextButton fxButton { "FX+" };
    IconButton removeButton { IconButton::Kind::close }; // チャンネル削除
    IconButton minimizeButton { IconButton::Kind::minus }; // デバイス欄の最小化/戻す(v0.64.5)
    juce::Rectangle<int> bounds, meterBounds;
    // ストリップ表示(v0.64.2 たみ指定): 0=通常 1=最小化 2=非表示。
    // 設定したら触らないchを畳んで表をスッキリさせるための表示だけの
    // 状態で、音・FX・送り量には一切触らない。右クリック/表示メニューで
    // 切り替え、設定・プロファイルに保存する。
    int stripDisplay = 0;
    std::atomic<float> meterPeak { 0.0f };   // フェーダー後(デバイス音量連動 v0.31)
    std::atomic<float> detectPeak { 0.0f };  // FX後・フェーダー前(ダッキング検出用)
    std::atomic<int> inputSource { 0 }; // 0=IN1 1=IN2 2=両方ミックス 3=ステレオ
    std::atomic<bool> fileInput { false }; // 音声ファイル(プレイリスト)入力(v0.39)
    std::atomic<float> inGainDb { 0.0f }, streamGain { 1.0f },
                       talkbackGain { 0.0f }, panValue { 0.0f };
    // レイヤー別ミュート(v0.64.6 たみ指定): [0]=耳 [1]=配 [2]=VC。
    // Mボタン/Mキーは選択中フェーダーレイヤーだけを切り替える。
    // 以前は全体で1つだったため、耳だけ/配信だけFXをMで切り分け
    // できず「両方入る・Mが同期する」状態だった。旧設定の単一
    // "muted"属性は読込時に全バスへ移行する(applyStateXml)。
    std::array<std::atomic<bool>, 3> busMuted {{ false, false, false }};
    std::atomic<bool> solo { false };
    bool busMutedAt (int layer) const
    { return busMuted[(size_t) juce::jlimit (0, 2, layer)].load(); }
    bool anyBusMuted() const
    { return busMuted[0].load() || busMuted[1].load() || busMuted[2].load(); }
    bool allBusMuted() const
    { return busMuted[0].load() && busMuted[1].load() && busMuted[2].load(); }
    void setAllBusMuted (bool m) { for (auto& b : busMuted) b.store (m); }
    // 平滑化用（前ブロックのゲイン）。追加・削除・詰め替えでUI側が初期化
    // するためatomic(v0.29.1)。初期化しないと、前に使っていたchの
    // 入力ゲイン(+24dB等)から1ブロックだけ爆音で始まることがある。
    std::atomic<float> lastInGain { 1.0f };
    std::atomic<float> fxFade { 1.0f }; // FX処理を飛ばしたブロックの前後で滑らかに繋ぐ用
    std::atomic<float> lastOutL { 0.0f }, lastOutR { 0.0f }; // 出力ゲイン平滑化(v0.31)
    // トークバック取り出し位置(v0.32): 0=FX前(素の音) 1=FX後 2=空間系のみ
    juce::ComboBox talkbackTapBox;
    juce::Label talkbackTapLabel;
    std::atomic<int> talkbackTap { 1 }; // 既定は従来通りFX後
    // 音声同期(v0.32): 主軸へ寄せる基準量＋手動微調整（ms）
    juce::Slider syncTrimSlider;
    juce::Label syncTrimLabel, syncInfoLabel;
    IconButton syncNowButton { IconButton::Kind::sync }; // 主軸に同期
    std::atomic<float> syncBaseMs { 0.0f };  // 同期ボタン/自動で決まる基準の遅らせ量
    std::atomic<float> syncTrimMs { 0.0f };  // 手動微調整 -50..+50ms
    std::atomic<float> syncAppliedMs { 0.0f }; // 実際に適用中の遅らせ量（表示用）
    std::atomic<float> estLatencyMs { 0.0f };  // 推定遅延（タイマーが更新、同期計算用）
    std::atomic<bool> syncSnapPending { false };
    // 遅延線リセット予約(v0.64.5監査): UI側からsyncDelayMix/Tb.reset()
    // すると音声スレッドのprocess()と競合するため、予約だけ立てて
    // 音声側が遅延線を通す直前に実行する。
    std::atomic<bool> syncResetPending { false };
    // 並べ替えゲート(v0.64.5監査): 入力の開き直し中、対象ch(と共用ch)
    // を無音にする。feed=-1の間にメイン入力が流れ込むのを防ぐ。
    std::atomic<bool> swapGate { false };
    std::atomic<float> lastTbL { 0.0f }, lastTbR { 0.0f }; // トークバック側ゲイン平滑化
    SyncDelay syncDelayMix, syncDelayTb; // ミックス側/トークバック側の遅延線
};

// バーのつまみより左をクリックで一定量下がり、右で上がるスライダー
// (v0.40。つまみ自体のドラッグは通常通り任意の位置へ)
class StepSlider : public juce::Slider
{
public:
    double stepAmount = 1.0;
    // 上下矢印は再生音量専用(v0.51 たみ指定)。スライダーやその
    // 数値欄にフォーカスがあるとキーイベントが親へ伝播して
    // JUCE標準の上下=値変更が効き、速度と音量が一緒に動いていた。
    // ここで止めて、音量側(servicePlayerKeys)だけに効かせる。
    // 速度・音程はドラッグ/バー左右クリック/数値入力で変える。
    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
            return true;
        return juce::Slider::keyPressed (key);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        steppedThisPress = false;
        // 左ボタンだけ。右クリックは通常スライダーのメニューへ回す。
        if (isHorizontal() && e.mods.isLeftButtonDown())
        {
            const float thumbX = getPositionOfValue (getValue());
            if (e.position.x < thumbX - 12.0f)
            { steppedThisPress = true; setValue (getValue() - stepAmount); return; }
            if (e.position.x > thumbX + 12.0f)
            { steppedThisPress = true; setValue (getValue() + stepAmount); return; }
        }
        juce::Slider::mouseDown (e);
    }
    // ステップした押下のままドラッグしても、通常ドラッグの絶対位置へ
    // 跳ばないようにする(v0.40.1)。JUCE側は前回ドラッグの状態を保持
    // しているため、mouseDownを横取りしただけではドラッグで跳んでいた。
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! steppedThisPress) juce::Slider::mouseDrag (e);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (steppedThisPress) { steppedThisPress = false; return; }
        juce::Slider::mouseUp (e);
    }
    // リセットはつまみのダブルクリックだけ(v0.41)。バーを2回押して
    // 一定量ずつ動かした時に、ダブルクリック判定で初期値へ戻らない。
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (isHorizontal()
            && std::abs (e.position.x - getPositionOfValue (getValue())) <= 14.0f)
            juce::Slider::mouseDoubleClick (e);
    }
private:
    bool steppedThisPress = false;
};

// 上下矢印だけ止めるスライダー(v0.51)。再生音量スライダー用で、
// 上下はservicePlayerKeys側の音量±0.01だけに効かせ、二重に
// 動かないようにする。マウス操作は通常スライダーのまま。
class NoArrowSlider : public juce::Slider
{
public:
    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
            return true;
        return juce::Slider::keyPressed (key);
    }
};

// 1行入力欄の見た目統一(v0.40): 複数行のままだと文字が上寄りになり
// センターが取れていないように見える。1行+左寄せ(垂直中央)にする。
inline void styleSingleLineEditor (juce::TextEditor& e, juce::FontOptions font)
{
    e.setMultiLine (false);
    e.setReturnKeyStartsNewLine (false);
    e.setScrollbarsShown (false);
    e.setJustification (juce::Justification::centredLeft);
    e.setFont (font);
    // setFontは新規入力分だけに効くため、既に入っている文字
    // (初期名「声マイク」等)にも適用する(v0.55。これが無いと
    // 名前欄だけ既定の小さい文字のままだった)。
    e.applyFontToAllText (font);
    e.setIndents (8, 0);
}

// 再生バー(v0.41): 再生済みは青、A/Bリピート中は青い区間がA〜B間になる。
// つまみは縦長の四角。クリック/ドラッグでシーク。
class SeekBar : public juce::Component
{
public:
    std::function<void (double)> onSeek; // 0..1
    void setState (double ratio, double loopA, double loopB)
    {
        const double r = juce::jlimit (0.0, 1.0, ratio);
        if (std::abs (r - posRatio) > 0.0005
            || std::abs (loopA - aRatio) > 0.0005
            || std::abs (loopB - bRatio) > 0.0005)
        { posRatio = r; aRatio = loopA; bRatio = loopB; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat().reduced (6.0f, 0.0f);
        const float cy = area.getCentreY();
        auto track = juce::Rectangle<float> (area.getX(), cy - 4.0f,
                                             area.getWidth(), 8.0f);
        g.setColour (ui::inset);
        g.fillRoundedRectangle (track, 4.0f);
        g.setColour (ui::border);
        g.drawRoundedRectangle (track, 4.0f, 1.0f);
        const bool ab = aRatio >= 0.0 && bRatio > aRatio;
        // つまみ(幅10)が枠の左右端を越えないよう、中心の可動範囲を
        // 枠内へ寄せる(v0.56)。A/B目印と青区間も同じ基準で置く。
        auto posX = [&track] (double ratio)
        {
            return track.getX() + 5.0f
                   + juce::jmax (0.0f, track.getWidth() - 10.0f) * (float) ratio;
        };
        const float x0 = ab ? posX (aRatio) : track.getX();
        const float x1 = posX (ab ? bRatio : posRatio);
        if (x1 > x0)
        {
            g.setColour (ui::accent); // 再生済み/A-B区間(v0.57 テーマ追随)
            g.fillRoundedRectangle (
                juce::Rectangle<float> (x0, track.getY(), x1 - x0,
                                        track.getHeight()), 4.0f);
        }
        if (ab) // A/B端の目印
        {
            g.setColour (ui::amber);
            g.fillRect (x0 - 1.5f, cy - 11.0f, 3.0f, 22.0f);
            g.fillRect (x1 - 1.5f, cy - 11.0f, 3.0f, 22.0f);
        }
        // つまみは縦長の四角(v0.41)
        const float tx = posX (posRatio);
        auto thumb = juce::Rectangle<float> (tx - 5.0f, cy - 14.0f, 10.0f, 28.0f);
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        {   // 影も枠の左右端を越えない(v0.56)
            juce::Graphics::ScopedSaveState shadowClip (g);
            g.reduceClipRegion (juce::Rectangle<float> (track.getX(), thumb.getY() - 2.0f,
                                                        track.getWidth(),
                                                        thumb.getHeight() + 4.0f)
                                    .toNearestInt());
            g.fillRoundedRectangle (thumb.translated (0.0f, 1.5f), 3.0f);
        }
        g.setColour (juce::Colours::white);
        g.fillRoundedRectangle (thumb, 3.0f);
        g.setColour (ui::accent.darker (0.2f));
        g.drawRoundedRectangle (thumb.reduced (0.5f), 3.0f, 1.4f);
    }
    void mouseDown (const juce::MouseEvent& e) override { seekTo (e); }
    void mouseDrag (const juce::MouseEvent& e) override { seekTo (e); }
private:
    void seekTo (const juce::MouseEvent& e)
    {
        // つまみ中心の可動範囲(枠内、両端5px内側)と合わせる(v0.56)
        const float w = (float) juce::jmax (1, getWidth() - 12 - 10);
        const double r = juce::jlimit (0.0, 1.0,
                                       (double) ((e.position.x - 11.0f) / w));
        posRatio = r;
        repaint();
        if (onSeek) onSeek (r);
    }
    double posRatio = 0.0, aRatio = -1.0, bRatio = -1.0;
};

// プレイヤーのアイコンボタン(v0.42): 絵文字(⏮🔀等)は環境によって
// フォントが無く「…」表示になるため、図形描画で確実に出す。
class PlayerIconButton : public juce::TextButton
{
public:
    enum class Kind { play, pause, stop, prev, next, shuffle, repeat, repeatOne };
    explicit PlayerIconButton (Kind k) : kind (k) { setComponentID ("icon"); }
    void setKind (Kind k) { if (kind != k) { kind = k; repaint(); } }
    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto& lf = getLookAndFeel();
        lf.drawButtonBackground (g, *this,
            findColour (getToggleState() ? buttonOnColourId : buttonColourId),
            highlighted, down);
        auto area = getLocalBounds().toFloat();
        const float cx = area.getCentreX(), cy = area.getCentreY();
        const float r = juce::jmin (area.getWidth(), area.getHeight()) * 0.30f;
        g.setColour (isEnabled() ? juce::Colours::white
                                 : juce::Colours::white.withAlpha (0.4f));
        auto tri = [&] (float x, float y, float w, float h, bool right)
        {
            juce::Path path;
            if (right) { path.startNewSubPath (x, y); path.lineTo (x + w, y + h * 0.5f); path.lineTo (x, y + h); }
            else       { path.startNewSubPath (x + w, y); path.lineTo (x, y + h * 0.5f); path.lineTo (x + w, y + h); }
            path.closeSubPath();
            g.fillPath (path);
        };
        auto arrowHead = [&] (float x, float y, float dirX, float dirY, float sz)
        {
            juce::Path path;
            path.startNewSubPath (x, y);
            path.lineTo (x - dirX * sz - dirY * sz * 0.55f,
                         y - dirY * sz + dirX * sz * 0.55f);
            path.lineTo (x - dirX * sz + dirY * sz * 0.55f,
                         y - dirY * sz - dirX * sz * 0.55f);
            path.closeSubPath();
            g.fillPath (path);
        };
        switch (kind)
        {
            case Kind::play:
                tri (cx - r * 0.75f, cy - r, r * 1.7f, r * 2.0f, true);
                break;
            case Kind::pause:
                g.fillRect (cx - r * 0.85f, cy - r, r * 0.62f, r * 2.0f);
                g.fillRect (cx + r * 0.23f, cy - r, r * 0.62f, r * 2.0f);
                break;
            case Kind::stop:
                g.fillRect (cx - r * 0.9f, cy - r * 0.9f, r * 1.8f, r * 1.8f);
                break;
            case Kind::prev:
                g.fillRect (cx - r * 1.25f, cy - r, r * 0.42f, r * 2.0f);
                tri (cx - r * 0.65f, cy - r, r * 1.75f, r * 2.0f, false);
                break;
            case Kind::next:
                tri (cx - r * 1.1f, cy - r, r * 1.75f, r * 2.0f, true);
                g.fillRect (cx + r * 0.83f, cy - r, r * 0.42f, r * 2.0f);
                break;
            case Kind::shuffle:
            {
                // 交差する2本の矢印
                const float x0 = cx - r * 1.35f, x1 = cx + r * 1.35f;
                const float yT = cy - r * 0.85f, yB = cy + r * 0.85f;
                // X字に交差する矢印(v0.57.1 たみ指定)。曲線より交差を強く。
                juce::Path a, b;
                a.startNewSubPath (x0, yB);
                a.lineTo (cx - r * 0.38f, yB);
                a.lineTo (cx + r * 0.38f, yT);
                a.lineTo (x1, yT);
                b.startNewSubPath (x0, yT);
                b.lineTo (cx - r * 0.38f, yT);
                b.lineTo (cx + r * 0.38f, yB);
                b.lineTo (x1, yB);
                g.strokePath (a, juce::PathStrokeType (r * 0.34f,
                    juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.strokePath (b, juce::PathStrokeType (r * 0.34f,
                    juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                arrowHead (x1 + r * 0.18f, yT, 1.0f, 0.0f, r * 0.72f);
                arrowHead (x1 + r * 0.18f, yB, 1.0f, 0.0f, r * 0.72f);
                break;
            }
            case Kind::repeat:
            case Kind::repeatOne:
            {
                // 上辺を右へ・下辺を左へ回るループ矢印
                const float x0 = cx - r * 1.32f, x1 = cx + r * 1.32f;
                const float yT = cy - r * 1.02f, yB = cy + r * 1.02f;
                juce::Path a, b;
                a.startNewSubPath (x0 + r * 0.5f, yT);
                a.lineTo (x1, yT); a.lineTo (x1, cy - r * 0.15f);
                b.startNewSubPath (x1 - r * 0.5f, yB);
                b.lineTo (x0, yB); b.lineTo (x0, cy + r * 0.15f);
                // 四角いリサイクルマーク(v0.57.1 たみ指定): 角を丸めない。
                g.strokePath (a, juce::PathStrokeType (r * 0.34f,
                    juce::PathStrokeType::mitered, juce::PathStrokeType::square));
                g.strokePath (b, juce::PathStrokeType (r * 0.34f,
                    juce::PathStrokeType::mitered, juce::PathStrokeType::square));
                arrowHead (x1, cy + r * 0.05f, 0.0f, 1.0f, r * 0.72f);
                arrowHead (x0, cy - r * 0.05f, 0.0f, -1.0f, r * 0.72f);
                if (kind == Kind::repeatOne)
                {
                    g.setFont (juce::FontOptions (r * 1.15f, juce::Font::bold));
                    g.drawText ("1", area, juce::Justification::centred);
                }
                break;
            }
        }
    }
private:
    Kind kind;
};

// プレイリストボタン(v0.50はCD+文字、v0.51 たみ指定でCDのみ)。
// 絵文字は環境で欠けることがあるので図形描画(v0.42の教訓)。
// 文字が無い分、意味はツールチップで補う。
class PlaylistOpenButton : public juce::TextButton
{
public:
    PlaylistOpenButton() : juce::TextButton (juce::String()) {}
    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto& lf = getLookAndFeel();
        lf.drawButtonBackground (g, *this,
            findColour (getToggleState() ? buttonOnColourId : buttonColourId),
            highlighted, down);
        auto area = getLocalBounds().toFloat();
        const float cy = area.getCentreY();
        const float r = juce::jmin (16.0f, area.getHeight() * 0.42f);
        const float cx = area.getCentreX(); // v0.51 CDのみ・中央
        // CD盤面: 銀色の円+シアンの反射+中心穴
        juce::ColourGradient disc (juce::Colour (0xffe8f4ff), cx - r, cy - r,
                                   juce::Colour (0xff8fb6d9), cx + r, cy + r, false);
        g.setGradientFill (disc);
        g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
        g.setColour (ui::accent.withAlpha (0.55f));
        g.drawEllipse (cx - r * 0.72f, cy - r * 0.72f, r * 1.44f, r * 1.44f, 2.0f);
        g.setColour (ui::violet.withAlpha (0.45f));
        juce::Path shine;
        shine.addPieSegment (cx - r, cy - r, r * 2.0f, r * 2.0f,
                             -0.5f, 0.55f, 0.38f);
        g.fillPath (shine);
        g.setColour (ui::button);
        g.fillEllipse (cx - r * 0.24f, cy - r * 0.24f, r * 0.48f, r * 0.48f);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 1.2f);
    }
};

// ドックの掴み所(v0.52): エリアの見出しを掴んで移動するOBS式の
// 入口。ドラッグ量(画面座標の差分)を親へ渡し、配置の決定は親がする。
// 絵文字グリフは環境で欠けるため、点は図形で描く(v0.42の教訓)。
class DockHandle : public juce::Component,
                   public juce::SettableTooltipClient
{
public:
    juce::String title;
    std::function<void (int, int)> onDragDelta; // dx, dy(押下位置からの差分)
    DockHandle() { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds();
        g.setColour (ui::muted);
        for (int col = 0; col < 2; ++col)
            for (int row = 0; row < 3; ++row)
                g.fillEllipse ((float) (area.getX() + 4 + col * 7),
                               (float) (area.getCentreY() - 9 + row * 7),
                               3.5f, 3.5f);
        if (title.isNotEmpty())
        {
            g.setColour (ui::text);
            g.setFont (ui::fontHeading());
            g.drawText (title, area.withTrimmedLeft (22),
                        juce::Justification::centredLeft);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    { downScreen = e.getScreenPosition(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto d = e.getScreenPosition() - downScreen;
        if (onDragDelta) onDragDelta (d.x, d.y);
    }
private:
    juce::Point<int> downScreen;
};

class MainComponent : public juce::AudioAppComponent,
                      public juce::FileDragAndDropTarget, // v0.40 曲D&D
                      private juce::Timer,
                      private juce::KeyListener, // ホットキー(v0.36)
                      private juce::ListBoxModel,
                      private juce::ChangeListener,
                      private juce::MenuBarModel // v0.35 上部整理
{
public:
    // ウィンドウのメニューバー用(v0.52)。モデルはMainComponent自身。
    juce::MenuBarModel* menuModel() { return this; }
    // メニューバー右端の遅延表示(v0.59): 全体(最大)とズレ(最大-最小)だけ。
    juce::String menuLatencyText() const { return menuLatencySummary; }
    juce::Colour menuLatencyColour() const { return menuLatencySummaryColour; }
    bool menuLatencyVisible() const { return deviceInfoVisible; }
    MainComponent()
    {
        juce::addDefaultFormatsToManager (formatManager);
        playerFormats.registerBasicFormats(); // 音声ファイル再生(v0.39)

        // デバイス設定(selector)は上部「設定」窓の中へ移した(v0.30)。
        // 一度設定したら常時表示は邪魔なため、表には出さない。
        mainSettingsButton.setTooltip (juce::String::fromUTF8 ("設定（デバイス・遅延・出力分け）"));
        mainSettingsButton.onClick = [this] { openMainSettings(); };
        addAndMakeVisible (mainSettingsButton);
        // メニューはウィンドウのメニューバーへ移した(v0.52 たみ指定)。
        // MainWindow側でsetMenuBar(menuModel())する。表の中には出さない。
        // v0.37: 耳/配/VCは上部ではなくストリップ列の横(左レール)に置く
        faderLayerLabel.setText (juce::String::fromUTF8 ("フェーダー\n調整"),
                                 juce::dontSendNotification);
        faderLayerLabel.setFont (juce::FontOptions (16.0f, juce::Font::bold));
        faderLayerLabel.setJustificationType (juce::Justification::centred);
        faderLayerLabel.setColour (juce::Label::textColourId, ui::text);
        faderLayerLabel.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (faderLayerLabel); // 見出し復活(v0.59.3)
        {
            const char* tips[3] = {
                "表フェーダーとMボタンで各chのトークバック（自分の耳への返し）を調整します。Mはこのレイヤーだけ止めます。右クリックで名前を変更できます",
                "表フェーダーとMボタンで各chのデバイス音量（配信への送り）を調整します。Mはこのレイヤーだけ止めます。右クリックで名前を変更できます",
                "表フェーダーとMボタンで各chのVC送り（通話への送り）を調整します。Mはこのレイヤーだけ止めます。右クリックで名前を変更できます" };
            for (int i = 0; i < 3; ++i)
            {
                auto& b = faderLayerButtons[(size_t) i];
                b.setClickingTogglesState (true);
                b.setRadioGroupId (7351);
                b.setButtonText (faderLayerNames[(size_t) i]); // アイコン+名前(v0.60.1)
                b.setColour (juce::TextButton::buttonOnColourId,
                             ui::layerColour (i).darker (0.25f)); // レイヤー色(v0.38)
                b.setColour (juce::TextButton::textColourOffId,
                             ui::layerColour (i)); // OFFでも状態色の文字
                b.setColour (juce::TextButton::textColourOnId,
                             juce::Colours::white);
                b.setTooltip (juce::String::fromUTF8 (tips[i]));
                b.onClick = [this, i] { setFaderLayer (i); };
                b.onRightClick = [this, i] (juce::Point<int> pos)
                { showLayerNameMenu (i, pos); }; // 名前変更(v0.58.1)
                addAndMakeVisible (b);
            }
        }
        // VCと同期の間の「調整中」表示は廃止(v0.58.3 たみ指定:
        // 選択中レイヤーはボタンが光るので分かる)。隙間はレイアウト側で残す。
        // モニター画面/ドック(v0.52): タブ切替・最小化・×・ドラッグ移動
        monitorHandle.title = juce::String::fromUTF8 ("モニター");
        monitorHandle.setTooltip (juce::String::fromUTF8 (
            "掴んで上下に動かすと、モニターをチャンネル列の上/下へ移動できます"));
        monitorHandle.onDragDelta = [this] (int, int dy)
        {
            if (dy > 70 && ! monitorBelowChannels)
            { monitorBelowChannels = true; resized(); repaint(); }
            else if (dy < -70 && monitorBelowChannels)
            { monitorBelowChannels = false; resized(); repaint(); }
        };
        addAndMakeVisible (monitorHandle);
        for (int i = 0; i < 3; ++i)
        {
            auto& b = monitorTabButtons[(size_t) i];
            b.setClickingTogglesState (true);
            b.setRadioGroupId (7352);
            b.setWantsKeyboardFocus (false); // スペース再生と競合させない
            static const char* tabTips[3] = {
                "選択中レイヤー全体のスペアナ（SOLO中はそのchだけ）",
                "選択中チャンネルのFXチェーン",
                "ミックスを耳で聞く／自動起動／プロファイル／ダッキング／音声同期" };
            b.setTooltip (juce::String::fromUTF8 (tabTips[i]));
            b.onClick = [this, i] { setMonitorMode (i); };
            addAndMakeVisible (b);
        }
        monitorMinButton.setTooltip (juce::String::fromUTF8 (
            "モニターを最小化（タブだけ残してすっきり使えます）"));
        monitorMinButton.setWantsKeyboardFocus (false);
        monitorMinButton.onClick = [this]
        { monitorMinimised = ! monitorMinimised; refreshMonitorTabs(); resized(); repaint(); };
        addAndMakeVisible (monitorMinButton);
        monitorCloseButton.setTooltip (juce::String::fromUTF8 (
            "モニターを消す（再表示はメニュー「表示」のチェックから）"));
        monitorCloseButton.setWantsKeyboardFocus (false);
        monitorCloseButton.onClick = [this]
        { monitorVisible = false; resized(); repaint(); };
        addAndMakeVisible (monitorCloseButton);
        monitorTitleLabel.setFont (ui::fontBodyBold());
        faderLayerLabel.setColour (juce::Label::textColourId, ui::text);
        monitorTitleLabel.setColour (juce::Label::textColourId, ui::accent);
        monitorTitleLabel.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (monitorTitleLabel);
        addAndMakeVisible (monitorSpectrum);
        quickHandle.title = juce::String::fromUTF8 ("クイックボタン");
        quickHandle.setTooltip (juce::String::fromUTF8 (
            "掴んで左右に動かすと、クイックボタンをチャンネル列の左/右へ移動できます"));
        quickHandle.onDragDelta = [this] (int dx, int)
        {
            if (dx < -70 && ! quickOnLeft)
            { quickOnLeft = true; resized(); repaint(); }
            else if (dx > 70 && quickOnLeft)
            { quickOnLeft = false; resized(); repaint(); }
        };
        addAndMakeVisible (quickHandle);
        quickCloseButton.setTooltip (juce::String::fromUTF8 (
            "クイックボタンを消す（再表示はメニュー「表示」のチェックから）"));
        quickCloseButton.setWantsKeyboardFocus (false);
        quickCloseButton.onClick = [this]
        { quickVisible = false; resized(); repaint(); };
        addAndMakeVisible (quickCloseButton);
        bufferAdviceLabel.setJustificationType (juce::Justification::centredLeft);
        latencyDetailLabel.setJustificationType (juce::Justification::centredLeft);
        latencyDetailLabel.setFont (ui::fontBody());
        minBufferButton.onClick = [this] { applyMinimumBuffer(); };
        // ミックスを耳で聞く(v0.31): 既定OFF。OFFでは耳への返しは
        // トークバックだけ(0なら返らない)。ONでもデバイス音量と
        // トークバックは加算せず、大きい方だけを出す(二重加算防止)。
        mixMonitorToggle.setToggleState (false, juce::dontSendNotification);
        mixMonitorToggle.setTooltip (juce::String::fromUTF8 (
            "OFF: 耳への返しはトークバックだけ（0なら返りません）。"
            "ON: 配信バスの音（配信だけFXも含む）も耳に出ます"
            "（トークバックとは加算せず大きい方だけ。配レイヤーがM中なら補充分も止まります）。"));
        mixMonitorToggle.onClick = [this]
        {
            mixMonitor.store (mixMonitorToggle.getToggleState());
            updateSoloStatus();
        };
        addAndMakeVisible (mixMonitorToggle);
        // DIRECT押下時の耳音量(v0.60 たみ指定): 初期状態はOFF=
        // 現在の耳フェーダーの量のまま。ONの時だけ、DIRECTを
        // 押した瞬間に耳フェーダーを1.00へ書き換える。
        // 設定を切り替えただけでは音量は変わらない(次に押した時から)。
        directAutoUnityToggle.setToggleState (false, juce::dontSendNotification);
        directAutoUnityToggle.setTooltip (juce::String::fromUTF8 (
            "OFF（初期状態）: DIRECTを押しても耳の音量は現在の耳フェーダーの量のままです（0なら無音）。"
            "ON: DIRECTを押した時に耳フェーダーが自動で1.00になります"
            "（元の量には戻りません）。急な大音量を避けたい場合はOFFのままにしてください。"));
        directAutoUnityToggle.onClick = [this]
        { directAutoUnity.store (directAutoUnityToggle.getToggleState()); };
        addAndMakeVisible (directAutoUnityToggle);
        // VCバス→APO送信(v0.61): 既定OFF。設定「出力分け」タブに置く。
        apoVcToggle.setToggleState (false, juce::dontSendNotification);
        apoVcToggle.setTooltip (juce::String::fromUTF8 (
            "VCバスの音を、実マイクに挟んだAPO経由でDiscord／ゲームVCへ送ります"
            "（仮想ケーブル不要。APOはこのタブ下部の「APOを導入」で入れられます）。"
            "ONの間、相手には実マイクの素の声ではなくVCバスの音が届きます"
            "（VC送りが0のチャンネルは無音になります）。"
            "注意: 入力がAPOを入れたマイクと同じ共有モード取得だとループします。"
            "ASIO・排他・別デバイス入力で使ってください。"
            "VCバスをデバイスにも割り当てていると両方へ送られます。"
            "起動・プロファイル切替ではOFFに戻ります（毎回手動でONしてください）。"
            "平滑化のためVC側へ約15〜60msの追加遅延が入ります（ASIOブロックが大きいほど増えます）。"
            "ハウリングしたらすぐOFFにしてください。"));
        apoVcToggle.onClick = [this]
        { apoVcSender.setDesired (apoVcToggle.getToggleState()); };
        apoStatusLabel.setFont (ui::fontSmall());
        apoStatusLabel.setJustificationType (juce::Justification::centredLeft);
        apoStatusLabel.setText (juce::String::fromUTF8 ("APO送信: OFF"),
                                juce::dontSendNotification);
        // APO自動導入(v0.62): 設定「出力分け」タブ下部。状態は導入記録
        // (レジストリ)から読むので、別ツールで導入済みでも表示できる。
        apoInstallTitleLabel.setText (
            juce::String::fromUTF8 ("TVVSM APO導入（VC送信の受け口）"),
            juce::dontSendNotification);
        apoInstallTitleLabel.setFont (ui::fontHeading());
        apoMicLabel.setText (juce::String::fromUTF8 ("対象マイク"),
                             juce::dontSendNotification);
        apoMicLabel.setFont (ui::fontBodyBold());
        apoMicLabel.setJustificationType (juce::Justification::centredLeft);
        apoMicBox.setTooltip (juce::String::fromUTF8 (
            "Discord／ゲームVCでマイクとして選ぶ実マイクです。"
            "このマイクのLFXスロットにAPOを入れます。"
            "有効なマイクを選んでください。"));
        apoInstallStatusLabel.setFont (ui::fontSmall());
        apoInstallStatusLabel.setJustificationType (juce::Justification::topLeft);
        apoInstallButton.setTooltip (juce::String::fromUTF8 (
            "選んだマイクにAPOを導入します（管理者確認が出ます）。"
            "触る設定はバックアップされ、「元に戻す」で戻せます。"
            "既存のドライバAPOは上書きしません。導入後はPC再起動が必要です。"));
        apoInstallButton.onClick = [this] { confirmApoInstall(); };
        apoUninstallButton.setTooltip (juce::String::fromUTF8 (
            "導入前の設定に戻します（管理者確認が出ます）。"
            "反映にはPC再起動が必要です。"));
        apoUninstallButton.onClick = [this] { confirmApoUninstall(); };
        apoInstallRefreshButton.setTooltip (juce::String::fromUTF8 (
            "マイク一覧と導入状態を取り直します。"));
        apoInstallRefreshButton.onClick = [this] { refreshApoInstallUi(); };
        apoInstallNoteLabel.setText (
            juce::String::fromUTF8 (
                "導入／元に戻すの後は、PCを再起動してください（反映に必要です）。"),
            juce::dontSendNotification);
        apoInstallNoteLabel.setFont (ui::fontSmallBold());
        apoInstallNoteLabel.setColour (juce::Label::textColourId, ui::yellow);
        apoInstallNoteLabel.setJustificationType (juce::Justification::centredLeft);
        refreshApoInstallUi();
        // 再生APO吸収の導入(v0.64.10): 設定「出力分け」タブ下部。
        // ゲーム音をEQして耳へ返すための受け口。未使用の再生デバイスへ
        // GFX APOを入れ、ゲーム出力先をそこへ向ける。
        renderApoInstallTitleLabel.setText (
            juce::String::fromUTF8 ("再生APO吸収（ゲーム音の受け口）"),
            juce::dontSendNotification);
        renderApoInstallTitleLabel.setFont (ui::fontHeading());
        renderApoDeviceLabel.setText (juce::String::fromUTF8 ("対象再生デバイス"),
                                      juce::dontSendNotification);
        renderApoDeviceLabel.setFont (ui::fontBodyBold());
        renderApoDeviceLabel.setJustificationType (juce::Justification::centredLeft);
        renderApoDeviceBox.setTooltip (juce::String::fromUTF8 (
            "使っていない再生デバイス（例: 未使用のHDMI／光デジタル／別IFの出力）を"
            "選んでください。普段聞いているデバイスを選ぶと、吸収中はその"
            "デバイス自体が無音になります。このデバイスのGFXスロットにAPOを入れます。"));
        renderApoInstallStatusLabel.setFont (ui::fontSmall());
        renderApoInstallStatusLabel.setJustificationType (juce::Justification::topLeft);
        renderApoInstallButton.setTooltip (juce::String::fromUTF8 (
            "選んだ再生デバイスに再生APOを導入します（管理者確認が出ます）。"
            "触る設定はバックアップされ、「元に戻す」で戻せます。"
            "既存のドライバAPOは上書きしません。導入後はPC再起動が必要です。"));
        renderApoInstallButton.onClick = [this] { confirmRenderApoInstall(); };
        renderApoUninstallButton.setTooltip (juce::String::fromUTF8 (
            "導入前の設定に戻します（管理者確認が出ます）。"
            "反映にはPC再起動が必要です。"));
        renderApoUninstallButton.onClick = [this] { confirmRenderApoUninstall(); };
        renderApoInstallRefreshButton.setTooltip (juce::String::fromUTF8 (
            "再生デバイス一覧と導入状態を取り直します。"));
        renderApoInstallRefreshButton.onClick = [this] { refreshRenderApoInstallUi(); };
        renderApoInstallNoteLabel.setText (
            juce::String::fromUTF8 (
                "手順: 未使用デバイスへ導入→PC再起動→Windowsの音量ミキサーで"
                "ゲームの出力デバイスをそのデバイスへ→ch入力で「APO吸収」を選び、"
                "耳フェーダーを上げてEQしてください。"
                "吸収を導入しないと、ゲーム音EQを耳へ返した時に元音と二重に聞こえます"
                "（アプリ音声取り込みでも元音は消せません）。"),
            juce::dontSendNotification);
        renderApoInstallNoteLabel.setFont (ui::fontSmallBold());
        renderApoInstallNoteLabel.setColour (juce::Label::textColourId, ui::yellow);
        renderApoInstallNoteLabel.setJustificationType (juce::Justification::topLeft);
        renderCaptureStatusLabel.setFont (ui::fontSmall());
        renderCaptureStatusLabel.setJustificationType (juce::Justification::centredLeft);
        renderCaptureStatusLabel.setText (
            juce::String::fromUTF8 ("吸収状態: 未使用（ch入力で「APO吸収」を選ぶと受信開始）"),
            juce::dontSendNotification);
        refreshRenderApoInstallUi();
        // 配信バス→OBS直結(v0.63): 既定OFF。設定「出力分け」タブに置く。
        obsStreamToggle.setToggleState (false, juce::dontSendNotification);
        obsStreamToggle.setTooltip (juce::String::fromUTF8 (
            "配信バスの音を、OBSのソース「TVVSM 配信バス」へ直接送ります"
            "（仮想ケーブル不要。プラグインはこのタブ下部の「OBSプラグインを導入」で入れられます）。"
            "ONの間、OBSには配信バスの音が届きます（配信送りが0のチャンネルは無音になります）。"
            "配信バスをデバイスにも割り当てていると両方へ送られます。"
            "起動・プロファイル切替ではOFFに戻ります（毎回手動でONしてください）。"
            "平滑化のためOBS側へ約15〜60msの追加遅延が入ります（ASIOブロックが大きいほど増えます）。"
            "ミキサーを止めるとOBS側は無音に戻ります。"));
        obsStreamToggle.onClick = [this]
        { obsStreamSender.setDesired (obsStreamToggle.getToggleState()); };
        obsStatusLabel.setFont (ui::fontSmall());
        obsStatusLabel.setJustificationType (juce::Justification::centredLeft);
        obsStatusLabel.setText (juce::String::fromUTF8 ("OBS送信: OFF"),
                                juce::dontSendNotification);
        obsInstallTitleLabel.setText (
            juce::String::fromUTF8 ("TVVSM OBSプラグイン導入（配信バスの受け口）"),
            juce::dontSendNotification);
        obsInstallTitleLabel.setFont (ui::fontHeading());
        obsInstallStatusLabel.setFont (ui::fontSmall());
        obsInstallStatusLabel.setJustificationType (juce::Justification::topLeft);
        obsInstallButton.setTooltip (juce::String::fromUTF8 (
            "OBSが読むプラグインフォルダ（ProgramData配下）へプラグインを入れます。"
            "書けない環境では管理者確認が出ます。"
            "導入後はOBSを再起動し、ソース追加から「TVVSM 配信バス」を選んでください。"));
        obsInstallButton.onClick = [this] { doObsInstall(); };
        obsRemoveButton.setTooltip (juce::String::fromUTF8 (
            "OBSプラグインを取り外します。OBS起動中は閉じてから押してください。"));
        obsRemoveButton.onClick = [this] { doObsRemove(); };
        obsInstallRefreshButton.setTooltip (juce::String::fromUTF8 (
            "OBSプラグインの導入状態を取り直します。"));
        obsInstallRefreshButton.onClick = [this] { refreshObsInstallUi(); };
        obsInstallNoteLabel.setText (
            juce::String::fromUTF8 (
                "導入／取り外しの後は、OBSを再起動してください（反映に必要です）。"),
            juce::dontSendNotification);
        obsInstallNoteLabel.setFont (ui::fontSmallBold());
        obsInstallNoteLabel.setColour (juce::Label::textColourId, ui::yellow);
        obsInstallNoteLabel.setJustificationType (juce::Justification::centredLeft);
        refreshObsInstallUi();
        // 初回チュートリアル(v0.34): 上部からいつでも再表示できる
        tutorialButton.setTooltip (juce::String::fromUTF8 ("使い方"));
        tutorialButton.onClick = [this] { openTutorial(); };
        addAndMakeVisible (tutorialButton);
        // 出力分け(v0.34): 耳/配信/VCの3バス。既定は耳=メイン、
        // 配信/VC=未割当（従来の聞こえ方を変えない）。
        {
            const char* busNames[3] = { "耳バス（トークバック）", "配信バス", "VCバス" };
            for (int b = 0; b < 3; ++b)
            {
                auto& bus = outputBuses[(size_t) b];
                bus.label.setText (juce::String::fromUTF8 (busNames[b]),
                                   juce::dontSendNotification);
                bus.label.setFont (ui::fontBodyBold());
                bus.box.setComponentID ("device"); // デバイス名は一番大きく(v0.41)
                bus.box.onChange = [this, b] { onOutputBusBoxChanged (b); };
                bus.gainSlider.setRange (0.0, 1.5, 0.01);
                bus.gainSlider.setValue (1.0, juce::dontSendNotification);
                bus.gainSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 28);
                bus.gainSlider.onValueChange = [this, b]
                { outputBuses[(size_t) b].gain.store (
                      (float) outputBuses[(size_t) b].gainSlider.getValue()); };
                bus.statusLabel.setFont (ui::fontSmall());
                bus.statusLabel.setJustificationType (juce::Justification::centredLeft);
            }
            outputBuses[0].mode.store (1); // 耳=メイン
            busStatusText[0] = juce::String::fromUTF8 ("メイン出力へ");
            busStatusText[1] = juce::String::fromUTF8 ("未割当（音は出ません）");
            busStatusText[2] = juce::String::fromUTF8 ("未割当（音は出ません）");
            busGuideLabel.setFont (ui::fontBody());
            busGuideLabel.setJustificationType (juce::Justification::topLeft);
            busGuideLabel.setColour (juce::Label::textColourId, ui::accent);
        }
        // 最初の設定(v0.64.3 たみ指定): 入力と出力を別々のドロップダウンで
        // 選べるようにする。種類(ASIO/Windows Audio等)も入力側・出力側で
        // 別々に選べる。実際の配線はapplyInitialDevicePair()が、同一機器/
        // 同種で分離可能な場合はメイン入出力へ、ASIO同士の別機器や種類が
        // 違う場合は出力側をメインにして入力側を別デバイス入力(ch1)へ寄せる。
        initialDeviceTitleLabel.setText (juce::String::fromUTF8 (
            "入力・出力を別々に選ぶ（最初の設定）"), juce::dontSendNotification);
        initialDeviceTitleLabel.setFont (ui::fontHeading());
        initialInputLabel.setText (juce::String::fromUTF8 ("入力（声マイク ch1）"),
                                   juce::dontSendNotification);
        initialOutputLabel.setText (juce::String::fromUTF8 ("出力（耳へ聞く音）"),
                                    juce::dontSendNotification);
        for (auto* label : { &initialInputLabel, &initialOutputLabel })
        {
            label->setFont (ui::fontBodyBold());
            label->setJustificationType (juce::Justification::centredLeft);
        }
        for (auto* box : { &initialInputTypeBox, &initialInputDeviceBox,
                           &initialOutputTypeBox, &initialOutputDeviceBox,
                           &initialInputChannelLBox, &initialInputChannelRBox,
                           &initialOutputChannelLBox, &initialOutputChannelRBox })
            box->setComponentID ("device");
        // Active channels(v0.64.4): 下段selectorはメイン(出力側)機器の
        // 入力欄まで出すため、入力/出力それぞれの機器で使うL/Rをここで選ぶ。
        initialInputChannelLabel.setText (juce::String::fromUTF8 (
            "入力Active channels"), juce::dontSendNotification);
        initialOutputChannelLabel.setText (juce::String::fromUTF8 (
            "出力Active channels"), juce::dontSendNotification);
        for (auto* label : { &initialInputChannelLabel,
                             &initialOutputChannelLabel })
        {
            label->setFont (ui::fontBodyBold());
            label->setJustificationType (juce::Justification::centredLeft);
        }
        initialInputChannelLBox.setTooltip (juce::String::fromUTF8 (
            "入力デバイスで使う左チャンネルです（ch1のIN1側）。"));
        initialInputChannelRBox.setTooltip (juce::String::fromUTF8 (
            "入力デバイスで使う右チャンネルです（ch1のIN2側）。"));
        initialOutputChannelLBox.setTooltip (juce::String::fromUTF8 (
            "出力デバイスで使う左チャンネルです。"));
        initialOutputChannelRBox.setTooltip (juce::String::fromUTF8 (
            "出力デバイスで使う右チャンネルです。"));
        initialInputChannelLBox.onChange = [this] { onInitialActiveChannelChanged (true); };
        initialInputChannelRBox.onChange = [this] { onInitialActiveChannelChanged (true); };
        initialOutputChannelLBox.onChange = [this] { onInitialActiveChannelChanged (false); };
        initialOutputChannelRBox.onChange = [this] { onInitialActiveChannelChanged (false); };
        initialInputTypeBox.setTooltip (juce::String::fromUTF8 (
            "入力側の種類です。ASIOとWindows Audioを別々に選べます。"));
        initialOutputTypeBox.setTooltip (juce::String::fromUTF8 (
            "出力側の種類です。ASIOとWindows Audioを別々に選べます。"));
        initialInputDeviceBox.setTooltip (juce::String::fromUTF8 (
            "声マイク(ch1)へ入れる入力デバイスです。選ぶとすぐ切り替わります。"));
        initialOutputDeviceBox.setTooltip (juce::String::fromUTF8 (
            "耳へ聞く音を出す出力デバイスです。選ぶとすぐ切り替わります。"));
        initialInputTypeBox.onChange = [this] { onInitialDeviceTypeChanged (true); };
        initialOutputTypeBox.onChange = [this] { onInitialDeviceTypeChanged (false); };
        initialInputDeviceBox.onChange = [this] { onInitialDeviceChanged (true); };
        initialOutputDeviceBox.onChange = [this] { onInitialDeviceChanged (false); };
        initialDeviceStatusLabel.setFont (ui::fontSmall());
        initialDeviceStatusLabel.setJustificationType (juce::Justification::topLeft);
        initialDeviceStatusLabel.setColour (juce::Label::textColourId, ui::accent);
        asioFastButton.onClick = [this] { applyAsioFastest(); };
        feedTargetLabel.setText (juce::String::fromUTF8 ("別デバイス溜まり"),
                                 juce::dontSendNotification);
        feedTargetSlider.setRange (0.5, 2.0, 0.1);
        feedTargetSlider.setValue (1.0, juce::dontSendNotification);
        feedTargetSlider.setTextValueSuffix (juce::String::fromUTF8 (" ブロック"));
        feedTargetSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 92, 28);
        feedTargetSlider.setTooltip (juce::String::fromUTF8 (
            "別デバイス/アプリ音声の溜まり量。1.0（既定）は入力の塊が"
            "遅れても途切れない量、1.0未満は低遅延寄り（まれに1回途切れて"
            "自動で底上げする場合があります）、2.0はさらに多めです。"
            "入力の塊が大きい場合（アプリ音声など）は途切れ防止の下限が"
            "優先され、このスライダーが効かない範囲があります。"));
        feedTargetSlider.onValueChange = [this]
        {
            feedTargetFactor.store ((float) feedTargetSlider.getValue());
            for (auto& feed : feeds)
                feed.targetFactor.store (feedTargetFactor.load());
        };
        gainSlider.setRange (0.0, 1.5, 0.01);
        gainSlider.setValue (0.5);
        gainSlider.setTextValueSuffix (" gain");
        addAndMakeVisible (gainSlider);
        infoLabel.setJustificationType (juce::Justification::centredLeft);
        infoLabel.setFont (ui::fontSmall()); // 8ch分の入力表示が収まる段(v0.38)
        // v0.59: 一番上の詳細情報は格納し、設定「遅延」タブへ移す。
        // 表には出さない(メニューバー右端に全体/ズレだけ)。
        addChildComponent (infoLabel);

        scanButton.onClick = [this] { scanPlugins(); }; // スキャン中は中止ボタンになる(v0.36)
        addAndMakeVisible (scanButton);
        // 声用テンプレート(v0.36): FX+からワンクリックで標準FX一式
        templateButton.onClick = [this] { applyVoiceTemplate(); };
        templateButton.setTooltip (juce::String::fromUTF8 (
            "ゲイン→ノイズ抑制→ゲート→EQ→コンプ→ディエッサー→リミッターを"
            "推奨順・初期値でまとめて追加します。既存FXがある場合は確認します。"));
        addAndMakeVisible (templateButton);
        addAndMakeVisible (pluginBox);
        categoryBox.addItem (juce::String::fromUTF8 ("すべて"), 1);
        categoryBox.addItem (juce::String::fromUTF8 ("ゲイン・EQ類"), 2);
        categoryBox.addItem (juce::String::fromUTF8 ("ダイナミクス"), 3);
        categoryBox.addItem (juce::String::fromUTF8 ("空間系"), 4);
        categoryBox.addItem (juce::String::fromUTF8 ("その他"), 5);
        categoryBox.addItem (juce::String::fromUTF8 ("標準プラグイン"), 6);
        categoryBox.setSelectedId (1, juce::dontSendNotification);
        categoryBox.onChange = [this] { populatePluginBox(); };
        addAndMakeVisible (categoryBox);
        addButton.setTooltip (juce::String::fromUTF8 ("選択したFXを追加"));
        addButton.onClick = [this] { addSelected(); };
        addAndMakeVisible (addButton);
        quickAddButton.setButtonText (juce::String::fromUTF8 ("表/PADへ出す"));
        quickAddButton.setTooltip (juce::String::fromUTF8 ("選択したFXのON/OFFボタンを表のクイックボタンとPADへ出す（エフェクト窓の下部からも出せます）"));
        quickAddButton.onClick = [this] { addQuickFromSelected(); };
        addAndMakeVisible (quickAddButton);
        // バス別FX切替(v0.64.5): 共通の後段に耳/配信/VC専用チェーンを
        // 付けられる。既定は共通で、切り替えた先へ一覧・追加・削除・
        // 並べ替え・編集・表/PADへ出す、がそのまま効く。
        fxBusLabel.setText (juce::String::fromUTF8 ("FX一覧"),
                            juce::dontSendNotification);
        fxBusLabel.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (fxBusLabel);
        fxBusBox.addItem (juce::String::fromUTF8 ("共通（全バス）"), 1);
        fxBusBox.addItem (juce::String::fromUTF8 ("耳だけ"), 2);
        fxBusBox.addItem (juce::String::fromUTF8 ("配信だけ"), 3);
        fxBusBox.addItem (juce::String::fromUTF8 ("VCだけ"), 4);
        fxBusBox.setSelectedId (1, juce::dontSendNotification);
        fxBusBox.setTooltip (juce::String::fromUTF8 (
            "表示するFX一覧の切替です。共通=耳・配信・VC全部に掛かるFX。"
            "耳だけ/配信だけ/VCだけは共通の後ろに付く専用FXです。"
            "FXごとの行き先は右の「かける先」チェック（複数可）で変えます"
            "（例: 配信+VCだけディレイ）。"));
        fxBusBox.onChange = [this]
        {
            fxBusTarget = juce::jlimit (0, 3, fxBusBox.getSelectedId() - 1);
            chainList.updateContent();
            chainList.deselectAllRows();
            statusLabel.setText (
                "[" + channels[(size_t) fxChannel].nameEditor.getText() + "] "
                    + fxTargetName (fxBusTarget)
                    + juce::String::fromUTF8 ("のFX一覧（")
                    + juce::String ((int) fxChain().size())
                    + juce::String::fromUTF8 ("件）"),
                juce::dontSendNotification);
            refreshFxDestToggles();
        };
        addAndMakeVisible (fxBusBox);
        // 行き先パターン(v0.64.8 たみ指定): 選択中FXを耳/配信/VCの
        // どれに掛けるかをチェックで選ぶ(複数可)。例: 配信+VCだけ
        // ディレイ、耳には掛けない。PADを並べて合成しなくても
        // 1つのFX・1つのPADボタンで済むようにする。
        fxDestLabel.setText (juce::String::fromUTF8 ("かける先"),
                             juce::dontSendNotification);
        fxDestLabel.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (fxDestLabel);
        {
            const char* destNames[3] = { "耳", "配信", "VC" };
            for (int b = 0; b < 3; ++b)
            {
                auto& t = fxDestToggles[(size_t) b];
                t.setButtonText (juce::String::fromUTF8 (destNames[b]));
                t.setTooltip (juce::String::fromUTF8 (
                    "一覧で選んだFXをこの行き先に掛けるかどうか（複数選べます）。"
                    "全部チェック=共通（全バス）。最低1つは必要です。"));
                t.onClick = [this, b] { applyFxDestinationToggle (b); };
                addAndMakeVisible (t);
            }
        }
        // 耳返し状態(v0.64.9): 共通/耳FXが耳に来ない原因(DIRECT・
        // トークバック取り出しFX前・耳M・耳フェーダー0)をFX窓で見える
        // ようにし、DIRECT/取り出し位置は1クリックでFX後へ戻せる。
        earFxStatusLabel.setJustificationType (juce::Justification::centredLeft);
        earFxStatusLabel.setFont (ui::fontSmall());
        addAndMakeVisible (earFxStatusLabel);
        earFxFixButton.setTooltip (juce::String::fromUTF8 (
            "DIRECTを切り、トークバック取り出しを「FX後」にして、"
            "共通FXが耳にも聞こえるようにします"));
        earFxFixButton.onClick = [this]
        {
            auto& ch = channels[(size_t) juce::jlimit (0, channelCount() - 1, fxChannel)];
            ch.direct.store (false);
            ch.directButton.setToggleState (false, juce::dontSendNotification);
            ch.talkbackTap.store (1); // FX後
            ch.talkbackTapBox.setSelectedId (2, juce::dontSendNotification);
            statusLabel.setText (juce::String::fromUTF8 (
                "耳返しをFX後にしました（DIRECT OFF）"),
                juce::dontSendNotification);
            refreshFxDestToggles();
            repaint();
        };
        addAndMakeVisible (earFxFixButton);
        earFxFixButton.setVisible (false); // refreshEarFxStatusで出す(v0.64.9監査)
        editorButton.setTooltip (juce::String::fromUTF8 ("選択したFXの窓を開く"));
        editorButton.onClick = [this] { openEditor(); };
        addAndMakeVisible (editorButton);
        bypassButton.setTooltip (juce::String::fromUTF8 ("選択したFXのON/OFF（バイパス）切替"));
        bypassButton.onClick = [this] { toggleBypass(); };
        bypassButton.onStateChange = [this]
        {
            if (auto* slot = selectedSlot(); slot != nullptr && slot->momentary.load())
            {
                setLinkedBypassed (slot->id, ! bypassButton.isDown());
                chainList.repaint();
            }
        };
        addAndMakeVisible (bypassButton);
        upButton.setTooltip (juce::String::fromUTF8 ("選択したFXを上へ（先に通る）"));
        upButton.onClick = [this] { moveSelected (-1); };
        addAndMakeVisible (upButton);
        downButton.setTooltip (juce::String::fromUTF8 ("選択したFXを下へ（後に通る）"));
        downButton.onClick = [this] { moveSelected (1); };
        addAndMakeVisible (downButton);
        removeButton.setTooltip (juce::String::fromUTF8 ("選択したFXを削除"));
        removeButton.onClick = [this] { removeSelected(); };
        addAndMakeVisible (removeButton);
        statusLabel.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (statusLabel);

        addAndMakeVisible (spectrum);
        auto setupSlider = [this] (juce::Slider& sl, juce::Label& lb, const char* name,
                                   double lo, double hi, double def, const char* suffix)
        {
            sl.setRange (lo, hi, 0.1); sl.setValue (def);
            sl.setTextValueSuffix (suffix);
            lb.setText (juce::String::fromUTF8 (name), juce::dontSendNotification);
            addAndMakeVisible (sl); addAndMakeVisible (lb);
        };
        setupSlider (gateSlider, gateLabel, "ゲート", -60, 0, -50, " dB");
        setupSlider (compSlider, compLabel, "コンプ閾値", -40, 0, -18, " dB");
        setupSlider (ratioSlider, ratioLabel, "比率", 1, 10, 3, " :1");
        setupSlider (limiterSlider, limiterLabel, "リミッター", -12, 0, -1, " dB");
        setupSlider (lcSlider, lcLabel, "ローカット", 20, 300, 80, " Hz");
        setupSlider (hcSlider, hcLabel, "ハイカット", 4000, 20000, 16000, " Hz");
        const char* eqNames[8] = { "62", "125", "250", "500", "1k", "2k", "4k", "8k" };
        for (int i = 0; i < 8; ++i)
            setupSlider (eqSliders[(size_t) i], eqLabels[(size_t) i], eqNames[i], -15, 15, 0, " dB");
        padButton.setTooltip (juce::String::fromUTF8 ("PAD窓を開く"));
        padButton.onClick = [this] { openPadWindow(); };
        addAndMakeVisible (padButton);
        // プラグイン再スキャン(v0.28): 上部からも押せる。結果はplugins.xmlにキャッシュ。
        rescanButton.onClick = [this] { scanPlugins(); };
        addAndMakeVisible (rescanButton);
        // 自動起動(v0.28): WindowsのRunキーへ登録/解除
        autoStartToggle.setToggleState (isAutoStartRegistered(), juce::dontSendNotification);
        autoStartToggle.onClick = [this]
        {
            // 登録先が古いexeのままなら、クリックで今のexeへ再登録する(v0.28.1)。
            // （ON表示のまま古いexeが起動する事故を、OFF→ONの2手なしで直せる）
            if (autoStartPathMismatch())
            {
                if (applyAutoStart (true))
                {
                    refreshAutoStartUi();
                    soloStatusLabel.setText (juce::String::fromUTF8 ("自動起動の登録先を今のexeに更新しました"),
                                             juce::dontSendNotification);
                }
                else
                {
                    refreshAutoStartUi();
                    soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ 自動起動の再登録に失敗しました（登録先は古いexeのままです）"),
                                             juce::dontSendNotification);
                }
                return;
            }
            const bool on = autoStartToggle.getToggleState();
            if (! applyAutoStart (on))
            {
                refreshAutoStartUi(); // 表示を実際の登録状態へ戻す
                soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ 自動起動の登録に失敗しました（Windows以外では使えません）"),
                                         juce::dontSendNotification);
            }
            else
            {
                refreshAutoStartUi();
                soloStatusLabel.setText (on ? juce::String::fromUTF8 ("自動起動ON: Windows起動時にこのexeが立ち上がります")
                                            : juce::String::fromUTF8 ("自動起動OFF: 登録を解除しました"),
                                         juce::dontSendNotification);
            }
        };
        addAndMakeVisible (autoStartToggle);
        layoutButton.setClickingTogglesState (true);
        layoutButton.onClick = [this]
        {
            verticalLayout = layoutButton.getToggleState();
            refreshChannelVisibility();
            layoutButton.setButtonText (verticalLayout
                ? juce::String::fromUTF8 ("縦表示（クリックで横）")
                : juce::String::fromUTF8 ("横表示（クリックで縦）"));
            resized();
            stripsViewport.setViewPosition (0, 0); // 向きが変わったら先頭へ(v0.38.1)
            repaint();
        };
        addAndMakeVisible (layoutButton);
        soloStatusLabel.setJustificationType (juce::Justification::centredLeft);
        soloStatusLabel.setFont (ui::fontBodyBold());
        addAndMakeVisible (soloStatusLabel);
        // プロファイル(v0.27): 名前付き保存・切替・削除
        profileLabel.setText (juce::String::fromUTF8 ("プロファイル"), juce::dontSendNotification);
        addAndMakeVisible (profileLabel);
        profileBox.setTextWhenNothingSelected (juce::String::fromUTF8 ("（未選択）"));
        profileBox.onChange = [this]
        { profileNameEditor.setText (profileBox.getText(), false); };
        addAndMakeVisible (profileBox);
        styleSingleLineEditor (profileNameEditor, ui::fontBodyBold()); // v0.40 中央揃え
        profileNameEditor.setTextToShowWhenEmpty (juce::String::fromUTF8 ("名前を入力"),
                                                  juce::Colours::grey);
        addAndMakeVisible (profileNameEditor);
        profileSaveButton.setTooltip (juce::String::fromUTF8 ("プロファイルを保存"));
        profileSaveButton.onClick = [this] { saveProfile(); };
        addAndMakeVisible (profileSaveButton);
        profileLoadButton.setTooltip (juce::String::fromUTF8 ("選んだプロファイルへ切替"));
        profileLoadButton.onClick = [this] { loadSelectedProfile(); };
        addAndMakeVisible (profileLoadButton);
        profileDeleteButton.setTooltip (juce::String::fromUTF8 ("選んだプロファイルを削除"));
        profileDeleteButton.onClick = [this] { deleteSelectedProfile(); };
        addAndMakeVisible (profileDeleteButton);
        // ダッキング(v0.27.1): 主軸チャンネルの声が入ったら、もう一方を自動で下げる。
        // 主軸/下げる側は選べる（初期値 ch1主軸→ch2を下げる）。同じch同士にはならない。
        duckToggle.setToggleState (false, juce::dontSendNotification);
        duckToggle.onClick = [this]
        { duckEnabled.store (duckToggle.getToggleState()); };
        addAndMakeVisible (duckToggle);
        duckSourceLabel.setText (juce::String::fromUTF8 ("主軸"), juce::dontSendNotification);
        addAndMakeVisible (duckSourceLabel);
        duckSourceBox.setSelectedId (1, juce::dontSendNotification); // 項目はrebuildDuckBoxesで作る
        duckSourceBox.onChange = [this]
        {
            const int src = duckSourceBox.getSelectedId() - 1;
            if (src == duckTarget.load() && channelCount() > 1) // 同じch同士は不可
            {
                const int tgt = (src + 1) % channelCount();
                duckTarget.store (tgt);
                duckTargetBox.setSelectedId (tgt + 1, juce::dontSendNotification);
            }
            duckSource.store (src);
        };
        addAndMakeVisible (duckSourceBox);
        duckTargetLabel.setText (juce::String::fromUTF8 ("下げる側"), juce::dontSendNotification);
        addAndMakeVisible (duckTargetLabel);
        duckTargetBox.setSelectedId (2, juce::dontSendNotification);
        duckTargetBox.onChange = [this]
        {
            const int tgt = duckTargetBox.getSelectedId() - 1;
            if (tgt == duckSource.load() && channelCount() > 1)
            {
                const int src = (tgt + 1) % channelCount();
                duckSource.store (src);
                duckSourceBox.setSelectedId (src + 1, juce::dontSendNotification);
            }
            duckTarget.store (tgt);
        };
        addAndMakeVisible (duckTargetBox);
        duckThresholdLabel.setText (juce::String::fromUTF8 ("閾値"), juce::dontSendNotification);
        addAndMakeVisible (duckThresholdLabel);
        duckThresholdSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 54, 28);
        duckThresholdSlider.setRange (-60.0, -10.0, 1.0);
        duckThresholdSlider.setValue (-36.0, juce::dontSendNotification);
        duckThresholdSlider.setTextValueSuffix (" dB");
        duckThresholdSlider.onValueChange = [this]
        { duckThresholdDb.store ((float) duckThresholdSlider.getValue()); };
        addAndMakeVisible (duckThresholdSlider);
        duckStatusLabel.setText (juce::String::fromUTF8 ("検出 -- dB"), juce::dontSendNotification);
        duckStatusLabel.setFont (ui::fontSmallBold());
        addAndMakeVisible (duckStatusLabel);
        duckAmountLabel.setText (juce::String::fromUTF8 ("下げる量"), juce::dontSendNotification);
        addAndMakeVisible (duckAmountLabel);
        duckAmountSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 54, 28);
        duckAmountSlider.setRange (0.0, 24.0, 0.5);
        duckAmountSlider.setValue (12.0, juce::dontSendNotification);
        duckAmountSlider.setTextValueSuffix (" dB");
        duckAmountSlider.onValueChange = [this]
        { duckAmountDb.store ((float) duckAmountSlider.getValue()); };
        addAndMakeVisible (duckAmountSlider);
        duckSpeedLabel.setText (juce::String::fromUTF8 ("速さ"), juce::dontSendNotification);
        addAndMakeVisible (duckSpeedLabel);
        duckSpeedSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 46, 28);
        duckSpeedSlider.setRange (1.0, 10.0, 0.5);
        duckSpeedSlider.setValue (5.0, juce::dontSendNotification);
        duckSpeedSlider.onValueChange = [this]
        { duckSpeed.store ((float) duckSpeedSlider.getValue()); };
        addAndMakeVisible (duckSpeedSlider);
        // 音声同期(v0.32): 主軸チャンネルへ各chのタイミングを寄せる。
        // OFF/手動/自動。手動は「今すぐ同期」で基準を決め、chごとの
        // 微調整スライダー(設定内、ms単位)で手直しできる。
        // 自動はずれを検知してゆっくり寄せる（ぶつ切り回避）。
        syncLabel.setText (juce::String::fromUTF8 ("音声同期"), juce::dontSendNotification);
        addAndMakeVisible (syncLabel);
        syncModeBox.addItem ("OFF", 1);
        syncModeBox.addItem (juce::String::fromUTF8 ("手動"), 2);
        syncModeBox.addItem (juce::String::fromUTF8 ("自動"), 3);
        syncModeBox.setSelectedId (1, juce::dontSendNotification);
        syncModeBox.setTooltip (juce::String::fromUTF8 (
            "主軸より速いチャンネルを遅らせてタイミングを揃えます。"
            "遅い経路は早められないので、主軸は一番遅い経路（オケ等）に"
            "すると揃いやすいです。自動はずれを検知してゆっくり寄せます。"));
        syncModeBox.onChange = [this]
        { syncMode.store (syncModeBox.getSelectedId() - 1); };
        addAndMakeVisible (syncModeBox);
        syncMasterLabel.setText (juce::String::fromUTF8 ("主軸"), juce::dontSendNotification);
        addAndMakeVisible (syncMasterLabel);
        syncMasterBox.setSelectedId (1, juce::dontSendNotification); // 項目はrebuildSyncBoxesで作る
        syncMasterBox.onChange = [this]
        { syncMaster.store (juce::jmax (0, syncMasterBox.getSelectedId() - 1)); };
        addAndMakeVisible (syncMasterBox);
        syncAllButton.setTooltip (juce::String::fromUTF8 (
            "同期: 今の推定遅延から全チャンネルを主軸へ寄せます（約10msの"
            "クロスフェードで切り替わるのでぶつ切りになりません）。"
            "OFFの時は手動モードに切り替わります。"));
        syncAllButton.onClick = [this] { snapSyncAll(); };
        addAndMakeVisible (syncAllButton);
        syncStatusLabel.setFont (ui::fontSmallBold());
        addAndMakeVisible (syncStatusLabel);
        // ストリップは最大8ch分用意し、表示はnumChannels分だけ(v0.29)。
        // 初期値: ch1=IN1「声マイク」/ ch2=IN2「楽器」/ 追加分=IN1「chN」
        for (int c = 0; c < maxChannels; ++c)
        {
            auto& ch = channels[(size_t) c];
            ch.nameEditor.setText (c == 0 ? juce::String::fromUTF8 ("声マイク")
                                   : c == 1 ? juce::String::fromUTF8 ("楽器")
                                            : "ch" + juce::String (c + 1), false);
            styleSingleLineEditor (ch.nameEditor, ui::fontChannelName()); // v0.55 一番大きく
            ch.nameEditor.setJustification (juce::Justification::centred); // 中央揃え(v0.54)
            ch.nameEditor.onTextChange = [this, c] { selectChannel (c); };
            addAndMakeVisible (ch.nameEditor);
            ch.deviceLabel.setText (juce::String::fromUTF8 ("入力デバイス"), juce::dontSendNotification);
            ch.deviceLabel.setFont (ui::fontDevice());
            ch.deviceBox.setComponentID ("device");
            ch.typeBox.setComponentID ("device");
            addAndMakeVisible (ch.deviceLabel);
            ch.typeLabel.setText ("audio type", juce::dontSendNotification);
            addAndMakeVisible (ch.typeLabel);
            ch.typeBox.onChange = [this, c]
            {
                auto& cc = channels[(size_t) c];
                if (cc.typeBox.getText() == cc.desiredType && cc.desiredType.isNotEmpty())
                    return;
                cc.desiredType = cc.typeBox.getText();
                bool stillThere = false;
                for (auto& choice : inputChoices)
                    if (choice.type == cc.desiredType && choice.name == cc.desiredName)
                        stillThere = true;
                if (! stillThere) cc.desiredName.clear(); // 別typeに無いデバイスはメインへ戻す
                // 音声ファイルは選択肢が1つだけなので、typeを選んだ時点で
                // それを選んだことにする(v0.39.1。でないとメイン入力のまま
                // 曲が流れず、マイク入力が返ってしまう)
                if (cc.desiredType == fileAudioTypeName())
                    cc.desiredName = fileAudioChoiceName();
                // APO吸収も選択肢が1つだけなので同じ扱い(v0.64.10)
                if (cc.desiredType == renderApoTypeName())
                    cc.desiredName = renderApoChoiceName();
                populateInputDevices (false);
                applyInputSelection (c);
                selectChannel (c);
            };
            addAndMakeVisible (ch.typeBox);
            ch.deviceBox.onChange = [this, c]
            {
                auto& cc = channels[(size_t) c];
                const int id = cc.deviceBox.getSelectedId();
                if (id <= 1 || id - 2 >= (int) inputChoices.size())
                    cc.desiredName.clear();
                else
                {
                    cc.desiredType = inputChoices[(size_t) (id - 2)].type;
                    cc.desiredName = inputChoices[(size_t) (id - 2)].name;
                }
                applyInputSelection (c);
                refreshMainPairRouting();
                selectChannel (c);
            };
            addAndMakeVisible (ch.deviceBox);
            ch.deviceRefreshButton.setTooltip (juce::String::fromUTF8 ("デバイス一覧を更新"));
            ch.deviceRefreshButton.onClick = [this]
            { populateInputDevices (true); populateInitialDeviceBoxes(); };
            addAndMakeVisible (ch.deviceRefreshButton);
            ch.gearButton.setComponentID ("stripIcon");
            ch.gearButton.setTooltip (juce::String::fromUTF8 ("設定（入力・耳/送り・同期）"));
            ch.gearButton.onClick = [this, c] { openChannelSettings (c); };
            addAndMakeVisible (ch.gearButton);
            ch.inputLabel.setText (juce::String::fromUTF8 ("入力チャンネル"), juce::dontSendNotification);
            ch.inputBox.setComponentID ("device");
            addAndMakeVisible (ch.inputLabel);
            ch.inputBox.addItem (juce::String::fromUTF8 ("IN1（左）"), 1);
            ch.inputBox.addItem (juce::String::fromUTF8 ("IN2（右）"), 2);
            ch.inputBox.addItem (juce::String::fromUTF8 ("両方ミックス"), 3);
            ch.inputBox.addItem (juce::String::fromUTF8 ("ステレオ"), 4);
            ch.inputBox.setSelectedId (c == 1 ? 2 : 1, juce::dontSendNotification);
            ch.inputSource.store (c == 1 ? 1 : 0);
            ch.inputBox.onChange = [this, c]
            {
                channels[(size_t) c].inputSource.store (channels[(size_t) c].inputBox.getSelectedId() - 1);
                selectChannel (c);
            };
            addAndMakeVisible (ch.inputBox);
            // 表にはデバイス要約だけ出し、選択は設定の中で行う(v0.41)
            ch.deviceSummaryLabel.setFont (ui::fontHeading());
            addAndMakeVisible (ch.deviceSummaryLabel);
            auto stripSlider = [this, c] (juce::Slider& sl, juce::Label& lb, const char* name,
                                          double lo, double hi, double def, const char* suffix,
                                          std::atomic<float>& target)
            {
                lb.setText (juce::String::fromUTF8 (name), juce::dontSendNotification);
                sl.setRange (lo, hi, 0.01); sl.setValue (def, juce::dontSendNotification);
                sl.setTextValueSuffix (suffix);
                target.store ((float) def);
                sl.onValueChange = [this, c, &sl, &target]
                { target.store ((float) sl.getValue()); selectChannel (c); };
                addAndMakeVisible (lb); addAndMakeVisible (sl);
            };
            stripSlider (ch.inGainSlider, ch.inGainLabel, "入力ゲイン", -12, 24, 0, " dB", ch.inGainDb);
            stripSlider (ch.streamSlider, ch.streamLabel, "デバイス音量", 0, 1.5, 1.0, "", ch.streamGain);
            ch.streamSlider.setTooltip (juce::String::fromUTF8 (
                "デバイス音量（ミックスへの量。メーターも連動）。"
                "耳への返しはトークバック側です。"));
            // 表フェーダーは選択中レイヤー(耳/配/VC)の送り量を操作する(v0.35)。
            // 設定窓側スライダーとも同期し、他バスの値は触らない。
            ch.streamSlider.onValueChange = [this, c]
            {
                auto& cc = channels[(size_t) c];
                const float v = (float) cc.streamSlider.getValue();
                const int layer = faderLayer.load();
                if (layer == 0)
                {
                    cc.talkbackGain.store (v);
                    cc.talkbackSlider.setValue (v, juce::dontSendNotification);
                }
                else if (layer == 2)
                {
                    cc.vcGain.store (v);
                    cc.vcSlider.setValue (v, juce::dontSendNotification);
                }
                else
                    cc.streamGain.store (v);
                selectChannel (c); repaint();
            };
            ch.streamSlider.setSliderSnapsToMousePosition (true);
            // ストリップのフェーダーだけダブルクリックで1.00へ戻さない
            // (v0.60 たみ指定: 誤操作で急に大音量になるのを防ぐ)。
            // 設定窓側や速度・音程等の他スライダーは従来通り。
            ch.streamSlider.setDoubleClickReturnValue (false, 1.0);
            // 右クリックはストリップメニュー(最小化/非表示)専用(v0.64.2)。
            // JUCE標準のスライダーメニューと二重に出さない。
            ch.streamSlider.setPopupMenuEnabled (false);
            ch.streamLabel.setFont (ui::fontSmallBold());
            ch.streamLabel.setJustificationType (juce::Justification::centred);
            // トークバック初期OFF。耳への返しはこれだけが担当する(v0.31)。
            // デバイス音量(ミックス量)とは分離し、加算もしない。
            stripSlider (ch.talkbackSlider, ch.talkbackLabel, "トークバック", 0, 1.5, 0.0, "", ch.talkbackGain);
            ch.talkbackSlider.onValueChange = [this, c]
            {
                auto& cc = channels[(size_t) c];
                cc.talkbackGain.store ((float) cc.talkbackSlider.getValue());
                if (faderLayer.load() == 0)
                    cc.streamSlider.setValue (cc.talkbackSlider.getValue(),
                                              juce::dontSendNotification);
                selectChannel (c); repaint();
            };
            stripSlider (ch.panSlider, ch.panLabel, "PAN", -50, 50, 0, "", ch.panValue);
            ch.panSlider.setDoubleClickReturnValue (true, 0.0);
            // VC送り(v0.34): VCバスへの送り量。バス未割当の間は音に出ない
            stripSlider (ch.vcSlider, ch.vcLabel, "VC送り", 0, 1.5, 1.0, "", ch.vcGain);
            ch.vcSlider.onValueChange = [this, c]
            {
                auto& cc = channels[(size_t) c];
                cc.vcGain.store ((float) cc.vcSlider.getValue());
                if (faderLayer.load() == 2)
                    cc.streamSlider.setValue (cc.vcSlider.getValue(),
                                              juce::dontSendNotification);
                selectChannel (c); repaint();
            };
            ch.vcSlider.setTooltip (juce::String::fromUTF8 (
                "VCバスへの送り量。設定の出力分けでVCバスにデバイスを"
                "割り当てると、そのデバイスへこの量で送られます。"));
            // DIRECT(v0.34): 耳には素の声、配信/VCは処理済みのまま
            ch.directButton.setComponentID ("stripIcon");
            ch.directButton.setClickingTogglesState (true);
            ch.directButton.setColour (juce::TextButton::buttonOnColourId, ui::teal.darker (0.2f)); // DIRECT=ティール(v0.38)
            ch.directButton.setTooltip (juce::String::fromUTF8 (
                "DIRECT（Dキー）: 耳への返しだけFX前の素の声にします（最速）。"
                "配信/VCへは処理済みの音がそのまま出ます。"
                "耳の音量は、初期状態では現在の耳フェーダーの量のままです"
                "（モニター「基本設定」の「DIRECT時に耳フェーダーを1.00にする」を"
                "ONにすると、押した時に耳フェーダーが1.00になります）。"));
            ch.directButton.onClick = [this, c]
            {
                auto& cc = channels[(size_t) c];
                const bool on = cc.directButton.getToggleState();
                cc.direct.store (on);
                // v0.60 たみ指定: DIRECT押下時の耳音量を設定で切替。
                // 初期状態(OFF)=現在の耳フェーダーの量のまま聞く
                // (0なら無音。勝手に上げない=耳を守る)。
                // ON=押した時に耳フェーダーを1.00へ書き換える
                // (下げていても上げていても1.00。OFFに戻しても
                //  元の量には戻らない)。ホットキーもonClick経由で同じ。
                if (on && directAutoUnity.load())
                {
                    cc.talkbackSlider.setValue (1.0, juce::dontSendNotification);
                    cc.talkbackGain.store (1.0f);
                    if (faderLayer.load() == 0)
                        cc.streamSlider.setValue (1.0, juce::dontSendNotification);
                }
                selectChannel (c);
            };
            addAndMakeVisible (ch.directButton);
            // トークバック取り出し位置(v0.32)。既定は従来通りFX後。
            ch.talkbackTapLabel.setText (juce::String::fromUTF8 ("トークバック取り出し"),
                                         juce::dontSendNotification);
            addAndMakeVisible (ch.talkbackTapLabel);
            ch.talkbackTapBox.addItem (juce::String::fromUTF8 ("FX前（素の音）"), 1);
            ch.talkbackTapBox.addItem (juce::String::fromUTF8 ("FX後"), 2);
            ch.talkbackTapBox.addItem (juce::String::fromUTF8 ("空間系のみ（リバーブ・ディレイ・コーラス）"), 3);
            ch.talkbackTapBox.setSelectedId (2, juce::dontSendNotification);
            ch.talkbackTapBox.setTooltip (juce::String::fromUTF8 (
                "耳への返しをどこから取るか。空間系のみは、素の音に"
                "リバーブ・ディレイ・コーラスの変化分だけを足した音です"
                "（VSTの空間系は対象外）。原音の返しが最速で、空間系だけ"
                "少し遅れても気になりにくい使い方向けです。"));
            ch.talkbackTapBox.onChange = [this, c]
            {
                channels[(size_t) c].talkbackTap.store (
                    channels[(size_t) c].talkbackTapBox.getSelectedId() - 1);
                selectChannel (c);
            };
            addAndMakeVisible (ch.talkbackTapBox);
            // 同期の手動微調整(v0.32): 同期後にミスがあればms単位で手直しできる
            stripSlider (ch.syncTrimSlider, ch.syncTrimLabel, "同期微調整", -50, 50, 0, " ms",
                         ch.syncTrimMs);
            ch.syncTrimSlider.setRange (-50.0, 50.0, 0.1);
            ch.syncTrimSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 76, 28);
            ch.syncTrimSlider.setDoubleClickReturnValue (true, 0.0);
            ch.syncTrimSlider.setTooltip (juce::String::fromUTF8 (
                "同期量の手動微調整（ms単位、数値入力可）。"
                "プラスでこのチャンネルをさらに遅らせます。"));
            addAndMakeVisible (ch.syncInfoLabel);
            ch.syncNowButton.setTooltip (juce::String::fromUTF8 (
                "同期: このチャンネルを今の推定遅延で主軸へ寄せます。"
                "ずれたら上の微調整スライダーで手直ししてください。"));
            ch.syncNowButton.onClick = [this, c] { snapSyncChannel (c); };
            addAndMakeVisible (ch.syncNowButton);
            ch.muteButton.setComponentID ("stripIcon");
            ch.soloButton.setComponentID ("stripIcon");
            ch.fxButton.setComponentID ("stripFx"); // v0.55 幅基準フォント
            ch.removeButton.setComponentID ("stripIcon");
            ch.muteButton.setTooltip (juce::String::fromUTF8 (
                "ミュート（Mキー）: 選択中レイヤー（耳/配/VC）だけを止めます。"
                "他のレイヤーはそのままです。レイヤーを切り替えるとM表示も"
                "そのレイヤーの状態に変わります。"));
            ch.soloButton.setTooltip (juce::String::fromUTF8 ("SOLO（Sキー。このチャンネルだけ聞く。音量は耳フェーダーに追従）"));
            ch.fxButton.setTooltip (juce::String::fromUTF8 ("FX+: エフェクト一覧を開く"));
            ch.muteButton.setClickingTogglesState (true);
            ch.soloButton.setClickingTogglesState (true);
            // 色の意味は最初から付ける(v0.29.1)。クリック時にだけ付けると、
            // 削除で繰り上がったM/SOLOが青く点灯して意味が崩れる。
            ch.muteButton.setColour (juce::TextButton::buttonOnColourId, ui::red);
            ch.soloButton.setColour (juce::TextButton::buttonOnColourId, ui::amber);
            ch.muteButton.onClick = [this, c]
            {
                auto& cc = channels[(size_t) c];
                // Mは選択中レイヤーだけ(v0.64.6)。他バスのMは触らない。
                const int layer = juce::jlimit (0, 2, faderLayer.load());
                cc.busMuted[(size_t) layer].store (cc.muteButton.getToggleState());
                cc.muteButton.setColour (juce::TextButton::buttonOnColourId, ui::red);
                updateSoloStatus();
                selectChannel (c);
            };
            ch.soloButton.onClick = [this, c]
            {
                auto& cc = channels[(size_t) c];
                cc.solo.store (cc.soloButton.getToggleState());
                cc.soloButton.setColour (juce::TextButton::buttonOnColourId, ui::amber);
                updateSoloStatus();
                selectChannel (c);
            };
            addAndMakeVisible (ch.muteButton);
            addAndMakeVisible (ch.soloButton);
            ch.fxButton.onClick = [this, c] { openFxWindow (c); };
            addAndMakeVisible (ch.fxButton);
            ch.removeButton.setTooltip (juce::String::fromUTF8 ("このチャンネルを削除"));
            ch.removeButton.onClick = [this, c] { removeChannel (c); };
            addAndMakeVisible (ch.removeButton);
            // デバイス欄最小化(v0.64.5 たみ指定): 右クリックだけでなく
            // 見える「−」ボタンでも畳める。最小化中は「＋」で戻す。
            ch.minimizeButton.setTooltip (juce::String::fromUTF8 ("このデバイス欄を最小化（音はそのまま）"));
            ch.minimizeButton.onClick = [this, c]
            {
                setStripDisplay (c, channels[(size_t) c].stripDisplay == 1 ? 0 : 1);
            };
            addAndMakeVisible (ch.minimizeButton);
        }
        addChannelButton.setTooltip (juce::String::fromUTF8 ("チャンネルを追加（最大8ch）"));
        addChannelButton.onClick = [this] { addChannel(); };
        addAndMakeVisible (addChannelButton);
        // ストリップ表の部品をスクロール中身へ移す(v0.38)。
        // 設定窓へ移る部品は従来通りメイン/設定窓側に残す。
        stripsContent.paintFn = [this] (juce::Graphics& g) { paintStrips (g); };
        stripsContent.mouseDownFn = [this] (juce::Point<int> pos)
        {
            for (int c = 0; c < channelCount(); ++c)
                if (channels[(size_t) c].bounds.contains (pos))
                    selectChannel (c);
        };
        stripsContent.wheelFn = [this] (const juce::MouseWheelDetails& w)
        {
            const auto pos = stripsViewport.getViewPosition();
            const int step = (int) std::round ((w.deltaY + w.deltaX) * 600.0f);
            if (verticalLayout)
                stripsViewport.setViewPosition (pos.x, pos.y - step);
            else
                stripsViewport.setViewPosition (pos.x - step, pos.y);
            return true;
        };
        for (auto& ch : channels)
            for (auto* comp : std::initializer_list<juce::Component*> {
                    &ch.nameEditor, &ch.deviceSummaryLabel,
                    &ch.streamLabel, &ch.streamSlider, &ch.muteButton,
                    &ch.soloButton, &ch.fxButton, &ch.directButton,
                    &ch.gearButton, &ch.removeButton, &ch.minimizeButton })
                stripsContent.addAndMakeVisible (comp);
        stripsContent.addAndMakeVisible (addChannelButton);
        // 枠のどこを押しても対象(青枠)になる(v0.54 たみ指定)。
        // 子部品(ボタン/フェーダー/名前欄等)への押下も拾う。
        stripsContent.addMouseListener (this, true);
        stripsViewport.setViewedComponent (&stripsContent, false);
        stripsViewport.setScrollBarsShown (true, true);
        stripsViewport.setScrollBarThickness (14);
        addAndMakeVisible (stripsViewport);
        rebuildDuckBoxes();
        rebuildSyncBoxes();
        refreshChannelVisibility();
        updateSoloStatus();
        chainList.setModel (this);
        chainList.setRowHeight (46); // v0.35
        chainList.addMouseListener (this, true);
        addAndMakeVisible (chainList);

        loadPluginCache();

        // 下部ミニプレイヤー(v0.40)
        miniTitleLabel.setFont (ui::fontTitle()); // v0.50 タイトル少し拡大
        miniTitleLabel.setJustificationType (juce::Justification::centredLeft);
        miniPosLabel.setFont (ui::fontBody());
        miniPosLabel.setJustificationType (juce::Justification::centred);
        miniPrevButton.onClick = [this] { playerPrev(); };
        miniPlayButton.onClick = [this]
        { if (playerPlaying.load()) playerPause(); else playerPlay(); };
        miniStopButton.onClick = [this] { playerStop(); };
        miniNextButton.onClick = [this] { playerNext (true); };
        miniAButton.onClick = [this] { playerToggleA(); };
        miniBButton.onClick = [this] { playerToggleB(); };
        miniShuffleButton.onClick = [this]
        { playerShuffle.store (! playerShuffle.load()); updateRemoteSnapshot(); };
        miniRepeatButton.onClick = [this]
        {   // オフ→全曲→1曲→オフ(v0.41 たみ指定の順)
            const int r = playerRepeat.load();
            playerRepeat.store (r == 0 ? 2 : r == 2 ? 1 : 0);
            updateRemoteSnapshot();
        };
        miniOpenButton.onClick = [this] { openPlaylistWindow(); };
        miniOpenButton.setWantsKeyboardFocus (false); // スペース再生と競合させない
        miniSeekBar.onSeek = [this] (double ratio)
        { const double dur = playerDurationSec();
          if (dur > 0.0) playerSeekSec (ratio * dur); };
        // アイコンのみ・大きく(v0.41)。フォーカスを取らないので
        // スペースキー再生と二重に効かない。
        for (juce::TextButton* b : std::initializer_list<juce::TextButton*> {
                         &miniPrevButton, &miniPlayButton, &miniStopButton,
                         &miniNextButton, &miniAButton, &miniBButton,
                         &miniShuffleButton, &miniRepeatButton })
        { b->setComponentID ("miniIcon"); b->setWantsKeyboardFocus (false); }
        miniAButton.setComponentID ("abButton"); // v0.52.2 A/B文字を大きく
        miniBButton.setComponentID ("abButton");
        miniOpenButton.setTooltip (juce::String::fromUTF8 ("プレイリストを開く／閉じる"));
        miniAButton.setTooltip (juce::String::fromUTF8 ("A点を設定（もう一度押すと解除）"));
        miniBButton.setTooltip (juce::String::fromUTF8 ("B点を設定（もう一度押すと解除）"));
        miniShuffleButton.setTooltip (juce::String::fromUTF8 ("シャッフル"));
        miniRepeatButton.setTooltip (juce::String::fromUTF8 ("リピート（オフ→全曲→1曲）"));
        miniPlayButton.setTooltip (juce::String::fromUTF8 ("再生 / 一時停止（スペース）"));
        miniPrevButton.setTooltip (juce::String::fromUTF8 ("前の曲へ"));
        miniStopButton.setTooltip (juce::String::fromUTF8 ("停止"));
        miniNextButton.setTooltip (juce::String::fromUTF8 ("次の曲へ"));
        for (auto* comp : std::initializer_list<juce::Component*> {
                 &miniTitleLabel, &miniPosLabel, &miniPrevButton,
                 &miniPlayButton, &miniStopButton, &miniNextButton,
                 &miniAButton, &miniBButton, &miniShuffleButton,
                 &miniRepeatButton, &miniOpenButton, &miniSeekBar })
        { addAndMakeVisible (comp); comp->setVisible (false); }

        setSize (1280, 860); // v0.35 文字・行高を大きく
        setAudioChannels (2, 2);
        populateInputDevices (false);
        deviceManager.addChangeListener (this);
        refreshProfileList();
        refreshFaderLayer(); // v0.35 表フェーダーを選択レイヤーへ
        loadAutosave(); // 設定の自動復元(v0.27)
        populateOutputDevices();
        applyAllOutputBuses(); // 共用バスの取り残し防止(v0.36.1)
        refreshAutoStartUi();
        if (! tutorialSeen) // 初回起動時の案内(v0.34)
            juce::MessageManager::callAsync ([this] { openTutorial(); });
        if (autoStartPathMismatch())
            soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ 自動起動の登録先が古いexeです（「自動起動⚠」をクリックで今のexeに更新）"),
                                     juce::dontSendNotification);
        setWantsKeyboardFocus (true); // ホットキー(v0.36)
        addKeyListener (this);
        startTimerHz (15);
    }

    ~MainComponent() override
    {
        // 非同期スキャン(v0.36): 終了時は中止してスレッドを待つ。
        // 完了通知が破棄後に届いても触らないよう生存フラグを落とす。
        stopRemotePad(); // スマホPADサーバ停止(v0.37)
        scanAlive->store (false);
        apoInstallAlive->store (false); // v0.62 導入結果の通知を止める
        scanCancel.store (true);
        if (scanThread.joinable()) scanThread.join();
        removeKeyListener (this);
        // ウィンドウ側メニューバーのモデルはMainComponent自身(v0.52)。
        // 破棄順は窓→中身なので、ここで外す物はない。
        saveAutosaveNow(); // 終了時にも自動保存(v0.27)
        deviceManager.removeChangeListener (this);
        for (int c = 0; c < maxChannels; ++c) closeExternalInput (c);
        renderCapture.stop(); // APO吸収のenabledを確実に落とす(v0.64.10)
        for (int b = 0; b < 3; ++b) closeOutputBus (b);
        shutdownAudio();
        for (auto& ch : channels)
        {
            ch.chain.clear();
            for (auto& bc : ch.busChains) bc.clear();
        }
    }

    // ---- 別デバイス入力(v0.26) ----
    struct InputChoice { juce::String type, name, label; int pid = 0; }; // pid>0はアプリ音声(v0.30)
    static juce::String appAudioTypeName()
    { return juce::String::fromUTF8 ("アプリ音声（ソフト単位）"); }
    static juce::String fileAudioTypeName() // 音声ファイル入力(v0.39)
    { return juce::String::fromUTF8 ("音声ファイル（プレイリスト）"); }
    static juce::String fileAudioChoiceName()
    { return juce::String::fromUTF8 ("プレイリスト再生"); }
    static juce::String renderApoTypeName() // 再生APO吸収(v0.64.10)
    { return juce::String::fromUTF8 ("APO吸収（再生デバイス）"); }
    static juce::String renderApoChoiceName()
    { return juce::String::fromUTF8 ("再生APO吸収"); }
    // 選択の同一性(v0.30.1): アプリ音声は同じexeでもPIDが違えば別物。
    // exe名だけで比べるとChrome等の複数プロセスで選択が勝手に移る。
    static juce::String choiceIdentity (const InputChoice& choice)
    { return choice.type + "\n" + choice.name + "\n" + juce::String (choice.pid); }
    // 選んだ別デバイスが今の列挙に無いか（メインと同一なら「無い」ではない）。
    // 警告表示をapplyInputSelection側でも消さないための共通判定(v0.28.1)。
    bool desiredDeviceMissing (int c) const
    {
        const auto& ch = channels[(size_t) c];
        if (ch.desiredName.isEmpty()) return false;
        if (ch.desiredType == fileAudioTypeName()) return false; // v0.39
        if (ch.desiredType == renderApoTypeName()) return false; // v0.64.10
        if (auto* main = deviceManager.getCurrentAudioDevice();
            main != nullptr && main->getTypeName() == ch.desiredType
            && main->getName() == ch.desiredName)
            return false;
        for (auto& choice : inputChoices)
            if (choice.type == ch.desiredType && choice.name == ch.desiredName)
                return false;
        return true;
    }
    void populateInputDevices (bool applySelections)
    {
        // audio typeとデバイスを分けて列挙する(v0.27)。typeを混ぜると
        // デバイス一覧が大量になるため、デバイス欄は選択中typeの分だけ出す。
        // 再列挙で並び順が変わっても、同じデバイスなら開き直さないため旧選択を先に控える
        juce::String oldIdentity[maxChannels];
        int oldPid[maxChannels] = {};
        for (int c = 0; c < channelCount(); ++c)
            if (selectedChoice[c] >= 0 && selectedChoice[c] < (int) inputChoices.size())
            {
                oldIdentity[c] = choiceIdentity (inputChoices[(size_t) selectedChoice[c]]);
                oldPid[c] = inputChoices[(size_t) selectedChoice[c]].pid;
            }
        inputChoices.clear();
        juce::StringArray typeNames;
        for (auto* type : deviceManager.getAvailableDeviceTypes())
        {
            type->scanForDevices();
            typeNames.add (type->getTypeName());
            for (auto& name : type->getDeviceNames (true))
                inputChoices.push_back ({ type->getTypeName(), name, {}, 0 });
        }
        // アプリ音声(v0.30): 今音を出しているソフトをtypeとして追加する。
        // 一覧に無い時は、そのアプリで何か再生してから「更新」を押す。
       #if JUCE_WINDOWS
        typeNames.add (appAudioTypeName());
        for (auto& app : enumerateAppAudioChoices())
            inputChoices.push_back ({ appAudioTypeName(), app.exeName,
                                      app.exeName + " (PID " + juce::String (app.pid) + ")",
                                      app.pid });
       #endif
        // 取り込み中のアプリがセッション一覧から消えても（一時停止等で
        // ストリームを閉じるアプリがある）、選択を勝手にメイン入力へ
        // 戻さない(v0.30.1)。鳴っているPIDの項目を補って継続する。
        for (int c = 0; c < channelCount(); ++c)
        {
            const auto& ch0 = channels[(size_t) c];
            if (ch0.desiredType != appAudioTypeName() || ch0.desiredName.isEmpty())
                continue;
            bool listed = false;
            for (auto& choice : inputChoices)
                if (choice.type == ch0.desiredType && choice.name == ch0.desiredName)
                    listed = true;
            if (listed) continue;
            const juce::String prefix = ch0.desiredType + "\n" + ch0.desiredName + "\n";
            for (int f = 0; f < maxChannels; ++f)
                if (appCaptures[(size_t) f].isRunning()
                    && openedIdentity[f].startsWith (prefix))
                {
                    const int pid = appCaptures[(size_t) f].pid();
                    if (pid > 0)
                        inputChoices.push_back ({ ch0.desiredType, ch0.desiredName,
                                                  ch0.desiredName + " (PID "
                                                      + juce::String (pid) + ")",
                                                  pid });
                    break;
                }
        }
        // 再生APO吸収(v0.64.10): 選択肢は1つだけ。対象デバイスの指定は
        // 設定「出力分け」タブの導入欄とWindows側の出力先設定で行う。
       #if JUCE_WINDOWS
        typeNames.add (renderApoTypeName());
        inputChoices.push_back ({ renderApoTypeName(), renderApoChoiceName(),
                                  juce::String::fromUTF8 ("再生APO吸収（ゲーム音の受け口）"),
                                  -3 });
       #endif
        // 音声ファイル入力(v0.39): デバイスではなくプレイリスト再生を
        // 入力にできる。pid=-2が目印。曲の追加はPC側のプレイリスト窓から。
        typeNames.add (fileAudioTypeName());
        inputChoices.push_back ({ fileAudioTypeName(), fileAudioChoiceName(),
                                  juce::String::fromUTF8 ("プレイリスト再生（曲はPC側で追加）"),
                                  -2 });
        auto* main = deviceManager.getCurrentAudioDevice();
        for (int c = 0; c < channelCount(); ++c)
        {
            auto& ch = channels[(size_t) c];
            // 列挙に無いtypeでも選択意図は上書きしない(v0.29.1)。ドライバが
            // 戻った時に type+name の組で再び見つけられるように保持する。
            if (ch.desiredType.isEmpty())
                ch.desiredType = (main != nullptr && typeNames.contains (main->getTypeName()))
                                     ? main->getTypeName()
                                     : (typeNames.isEmpty() ? juce::String() : typeNames[0]);
            auto shownTypes = typeNames;
            if (ch.desiredType.isNotEmpty() && ! shownTypes.contains (ch.desiredType))
                shownTypes.add (ch.desiredType); // 未発見でも欄に意図を表示する
            ch.typeBox.clear (juce::dontSendNotification);
            for (int i = 0; i < shownTypes.size(); ++i)
                ch.typeBox.addItem (shownTypes[i], i + 1);
            const int typeIdx = shownTypes.indexOf (ch.desiredType);
            if (typeIdx >= 0)
                ch.typeBox.setSelectedId (typeIdx + 1, juce::dontSendNotification);
            auto& box = ch.deviceBox;
            box.clear (juce::dontSendNotification);
            box.addItem (juce::String::fromUTF8 ("メインと同じ"), 1);
            // 同じexeが複数PIDある時は、今鳴っているPIDを優先し、
            // 無ければ最初の一致にする(v0.30.1。最後の一致で上書きすると
            // 「更新」のたびに別プロセスへ選択が移ってしまう)。
            int restoreId = 1, firstId = 1, pidId = 1;
            int firstChoice = -1, pidChoice = -1;
            bool haveFirst = false, havePid = false;
            selectedChoice[c] = -1;
            for (int i = 0; i < (int) inputChoices.size(); ++i)
            {
                if (inputChoices[(size_t) i].type != ch.desiredType)
                    continue; // 選択中typeのデバイスだけ
                box.addItem (inputChoices[(size_t) i].label.isNotEmpty()
                                 ? inputChoices[(size_t) i].label
                                 : inputChoices[(size_t) i].name, i + 2);
                if (ch.desiredName.isNotEmpty()
                    && inputChoices[(size_t) i].name == ch.desiredName)
                {
                    // メインと同一なら欄は「メインと同じ」表示のまま意図だけ保持
                    const bool sameAsMain = main != nullptr
                        && main->getTypeName() == inputChoices[(size_t) i].type
                        && main->getName() == inputChoices[(size_t) i].name;
                    if (! haveFirst)
                    {
                        haveFirst = true;
                        firstId = sameAsMain ? 1 : i + 2;
                        firstChoice = sameAsMain ? -1 : i;
                    }
                    if (oldPid[c] > 0 && inputChoices[(size_t) i].pid == oldPid[c])
                    {
                        havePid = true;
                        pidId = sameAsMain ? 1 : i + 2;
                        pidChoice = sameAsMain ? -1 : i;
                    }
                }
            }
            if (havePid)       { restoreId = pidId;   selectedChoice[c] = pidChoice; }
            else if (haveFirst){ restoreId = firstId; selectedChoice[c] = firstChoice; }
            box.setSelectedId (restoreId, juce::dontSendNotification);
            if (desiredDeviceMissing (c))
                inputStatus[c] = juce::String::fromUTF8 ("選んだデバイスが見つかりません: ")
                               + ch.desiredName
                               + juce::String::fromUTF8 ("（メイン入力で動作中）");
            else if (inputStatus[c].startsWith (juce::String::fromUTF8 ("選んだデバイスが見つかりません")))
                inputStatus[c] = juce::String::fromUTF8 ("メイン入力"); // 見つかったら警告を消す（apply側で上書きされる）
            juce::String newIdentity;
            if (selectedChoice[c] >= 0 && selectedChoice[c] < (int) inputChoices.size())
                newIdentity = choiceIdentity (inputChoices[(size_t) selectedChoice[c]]);
            if (applySelections
                && (newIdentity != oldIdentity[c]
                    || (selectedChoice[c] >= 0 && feedForChannel[c].load() < 0)))
                applyInputSelection (c); // 変化が無い時は開き直さない（音切れ防止）
        }
    }
    void closeExternalInput (int c)
    {
        feedForChannel[c].store (-1);
        openedIdentity[c].clear();
        appCaptures[(size_t) c].stop(); // アプリ音声(v0.30)
        if (c == renderOwnerChannel) // 再生APO吸収(v0.64.10)
        {
            renderCapture.stop(); // enabledを落として素通しへ戻す
            renderOwnerChannel = -1;
        }
        if (externalDevices[(size_t) c] != nullptr)
        {
            externalDevices[(size_t) c]->stop();
            externalDevices[(size_t) c]->close();
            externalDevices[(size_t) c].reset();
        }
        for (int other = 0; other < maxChannels; ++other)
            if (other != c && feedForChannel[other].load() == c)
            {
                feedForChannel[other].store (-1); // 共用していた側はapply側で開き直す
                openedIdentity[other].clear();
            }
    }
    void applyInputSelection (int c)
    {
        if (applyingInput) return;
        applyingInput = true;
        applyInputSelectionInternal (c);
        applyingInput = false;
        if (suppressInputRescue) return; // 呼び側が順番に開き直す(v0.64.5監査)
        for (int other = 0; other < channelCount(); ++other)
            if (other != c && selectedChoice[other] >= 0
                && feedForChannel[other].load() < 0
                && channels[(size_t) other].deviceBox.getSelectedId() > 1)
                applyInputSelection (other); // 共用先が閉じたら自分の分を開き直す
    }
    void applyInputSelectionInternal (int c)
    {
        const int id = channels[(size_t) c].deviceBox.getSelectedId();
        // 既に同じ入力で鳴っているなら閉じて開き直さない(v0.29.1)。
        // プロファイル切替のたびに音が途切れる／開き直し失敗で無音になるのを防ぐ。
        // 判定は「実際に開いているもの」と比べる(v0.30.1)。選択index同士の
        // 比較だと、再列挙でindexが付け替わった時に別デバイスへ切り替わらず
        // 古い入力のまま鳴り続けてしまう（プロファイル切替・アプリ再起動時）。
        if (id > 1 && id - 2 < (int) inputChoices.size()
            && openedIdentity[c] == choiceIdentity (inputChoices[(size_t) (id - 2)]))
        {
            const int feed = feedForChannel[c].load();
            if (inputChoices[(size_t) (id - 2)].pid == -2
                && channels[(size_t) c].fileInput.load())
            {
                selectedChoice[c] = id - 2;
                return;
            }
            if (feed >= 0 && feed < maxChannels
                && (externalDevices[(size_t) feed] != nullptr
                    || appCaptures[(size_t) feed].isRunning()
                    || (inputChoices[(size_t) (id - 2)].pid == -3
                        && feed == renderOwnerChannel
                        && renderCapture.isRunning()))
                && feeds[(size_t) feed].running.load())
            {
                selectedChoice[c] = id - 2;
                return;
            }
        }
        closeExternalInput (c);
        channels[(size_t) c].fileInput.store (false); // v0.39 下で必要なら立て直す
        if (id <= 1 || id - 2 >= (int) inputChoices.size())
        {
            selectedChoice[c] = -1;
            const auto& ch = channels[(size_t) c];
            if (desiredDeviceMissing (c)) // 未発見警告を「メイン入力」で上書きしない(v0.28.1)
                inputStatus[c] = juce::String::fromUTF8 ("選んだデバイスが見つかりません: ")
                               + ch.desiredName
                               + juce::String::fromUTF8 ("（メイン入力で動作中）");
            else if (auto* main = deviceManager.getCurrentAudioDevice();
                     main != nullptr && ch.desiredName.isNotEmpty()
                     && main->getTypeName() == ch.desiredType
                     && main->getName() == ch.desiredName)
                inputStatus[c] = juce::String::fromUTF8 ("メインと同じデバイスのためメイン入力を使用");
            else
                inputStatus[c] = juce::String::fromUTF8 ("メイン入力");
            return;
        }
        const auto choice = inputChoices[(size_t) (id - 2)];
        selectedChoice[c] = id - 2;
        if (choice.pid == -2) // 音声ファイル入力(v0.39)
        {
            channels[(size_t) c].fileInput.store (true);
            openedIdentity[c] = choiceIdentity (choice);
            inputStatus[c] = juce::String::fromUTF8 (
                "音声ファイル（プレイリスト）: メニュー「設定」→"
                "「音声ファイル再生（プレイリスト）」で曲を追加・再生");
            return;
        }
        if (auto* main = deviceManager.getCurrentAudioDevice();
            main != nullptr && main->getTypeName() == choice.type
            && main->getName() == choice.name)
        {   // メインと同一デバイスを二重に開かない(遅延と不安定さの元)
            channels[(size_t) c].deviceBox.setSelectedId (1, juce::dontSendNotification);
            selectedChoice[c] = -1;
            inputStatus[c] = juce::String::fromUTF8 ("メインと同じデバイスのためメイン入力を使用");
            return;
        }
        for (int other = 0; other < channelCount(); ++other)
        {
            if (other == c) continue;
            if (selectedChoice[other] >= 0
                && selectedChoice[other] < (int) inputChoices.size()
                && choiceIdentity (inputChoices[(size_t) selectedChoice[other]])
                       == choiceIdentity (choice)
                && (externalDevices[(size_t) other] != nullptr
                    || appCaptures[(size_t) other].isRunning()
                    || (choice.pid == -3 && other == renderOwnerChannel
                        && renderCapture.isRunning())))
            {
            if (c == 0 && choice.pid <= 0 && choice.pid != -3)
            {   // ch1はActive channels指定で開き直すため、既定2chで開いた
                // 共用先を閉じてから下で開く(他chは後で共用し直す)(v0.64.4)
                closeExternalInput (other);
                break;
            }
            {   // 同じ別デバイスを選んだチャンネル同士は1つ開いて共用する
                // （アプリ音声はPIDまで同じ時だけ。別PIDは別々に取り込む）
                feedForChannel[c].store (other);
                openedIdentity[c] = choiceIdentity (choice);
                inputStatus[c] = juce::String::fromUTF8 ("ch") + juce::String (other + 1)
                               + juce::String::fromUTF8 ("と共用: ") + choice.name;
                return;
            }
            }
        }
        if (choice.pid == -3) // 再生APO吸収(v0.64.10): 共有メモリから受信
        {
            juce::String error;
            if (! renderCapture.start (feeds[(size_t) c], error))
            {
                inputStatus[c] = error + juce::String::fromUTF8 ("（メイン入力で動作中）");
                selectedChoice[c] = -1;
                return;
            }
            feeds[(size_t) c].targetFactor.store (feedTargetFactor.load());
            feedForChannel[c].store (c);
            renderOwnerChannel = c;
            openedIdentity[c] = choiceIdentity (choice);
            inputStatus[c] = juce::String::fromUTF8 (
                "APO吸収: APO待ち（再生APO導入→PC再起動→ゲーム出力先を対象デバイスへ）");
            return;
        }
        if (choice.pid > 0) // アプリ音声(v0.30): プロセスループバックで取り込む
        {
            juce::String error;
            if (! appCaptures[(size_t) c].start (choice.pid, feeds[(size_t) c], error))
            {
                inputStatus[c] = error + juce::String::fromUTF8 ("（メイン入力で動作中）");
                selectedChoice[c] = -1;
                return;
            }
            feeds[(size_t) c].targetFactor.store (feedTargetFactor.load());
            feedForChannel[c].store (c);
            openedIdentity[c] = choiceIdentity (choice);
            inputStatus[c] = juce::String::fromUTF8 ("アプリ音声: ") + choice.name
                           + " 48000Hz";
            return;
        }
        juce::AudioIODeviceType* typeObj = nullptr;
        for (auto* t : deviceManager.getAvailableDeviceTypes())
            if (t->getTypeName() == choice.type) typeObj = t;
        std::unique_ptr<juce::AudioIODevice> dev;
        if (typeObj != nullptr)
        {
            typeObj->scanForDevices();
            dev.reset (typeObj->createDevice ("", choice.name)); // 入力専用で開く
        }
        if (dev == nullptr)
        {
            inputStatus[c] = juce::String::fromUTF8 ("開けませんでした: ") + choice.name;
            return;
        }
        const double mainSR = currentSampleRate > 0 ? currentSampleRate : 48000.0;
        double sr = 0.0;
        for (double r : dev->getAvailableSampleRates())
            if (std::abs (r - mainSR) < 1.0) sr = r;
        if (sr <= 0.0)
            for (double r : dev->getAvailableSampleRates())
                if (std::abs (r - 48000.0) < 1.0) sr = r;
        if (sr <= 0.0 && ! dev->getAvailableSampleRates().isEmpty())
            sr = dev->getAvailableSampleRates().getFirst();
        // 別デバイス入力のバッファは小さい方を選ぶ(v0.31)。メインと同じ
        // 大きさに合わせると入力側の遅延まで大きくなってしまう。
        // ただし小さすぎるとバチバチするので128未満は避ける。
        int buf = dev->getDefaultBufferSize();
        {
            int best = 0;
            for (int b : dev->getAvailableBufferSizes())
                if (b >= 128 && (best == 0 || b < best)) best = b;
            if (best > 0) buf = best;
        }
        juce::BigInteger inChans;
        if (c == 0)
        {   // 入力側Active channels(v0.64.4): 選んだL/Rだけ開く
            inChans.setBit (initialInputChannelL.load());
            inChans.setBit (initialInputChannelR.load());
            const int lo = juce::jmin (initialInputChannelL.load(),
                                       initialInputChannelR.load());
            feeds[(size_t) c].sourceMap[0].store (
                initialInputChannelL.load() == lo ? 0
                    : (initialInputChannelL.load() == initialInputChannelR.load() ? 0 : 1));
            feeds[(size_t) c].sourceMap[1].store (
                initialInputChannelR.load() == lo ? 0
                    : (initialInputChannelL.load() == initialInputChannelR.load() ? 0 : 1));
        }
        else
        {
            inChans.setRange (0, 2, true);
            feeds[(size_t) c].sourceMap[0].store (0);
            feeds[(size_t) c].sourceMap[1].store (1);
        }
        const juce::BigInteger outChans;
        const auto error = dev->open (inChans, outChans, sr, buf);
        if (error.isNotEmpty())
        {
            inputStatus[c] = juce::String::fromUTF8 ("開けませんでした: ") + choice.name
                           + " (" + error + ")";
            return;
        }
        {   // 選んだ番号が実在するか検証し、Active順の位置へ写す(v0.64.4監査)
            const auto active = dev->getActiveInputChannels();
            const int wantL = c == 0 ? initialInputChannelL.load() : 0;
            const int wantR = c == 0 ? initialInputChannelR.load() : 1;
            if (! active[wantL] || ! active[wantR])
            {
                dev->close();
                inputStatus[c] = juce::String::fromUTF8 (
                    "選んだ入力チャンネルがありません: ") + choice.name
                    + " In" + juce::String (wantL + 1)
                    + "/In" + juce::String (wantR + 1);
                return;
            }
            auto rank = [&active] (int bit)
            {
                int r = 0;
                for (int i = 0; i < bit; ++i) if (active[i]) ++r;
                return r;
            };
            feeds[(size_t) c].sourceMap[0].store (rank (wantL));
            feeds[(size_t) c].sourceMap[1].store (rank (wantR));
        }
        feeds[(size_t) c].targetFactor.store (feedTargetFactor.load());
        feeds[(size_t) c].flushPending.store (true);
        dev->start (&feeds[(size_t) c]);
        externalDevices[(size_t) c] = std::move (dev);
        feedForChannel[c].store (c);
        openedIdentity[c] = choiceIdentity (choice);
        inputStatus[c] = choice.name + " " + juce::String (sr, 0) + "Hz buffer "
                       + juce::String (externalDevices[(size_t) c]->getCurrentBufferSizeSamples());
    }
    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        // メイン側デバイスが変わったら再列挙する(v0.28.1)。これで
        // ・別入力がメインと重なったらメイン入力へ寄る（populateの同一判定）
        // ・未発見だった選んだデバイスが現れたら自動で開く
        // 復元中はapplyStateXml側で列挙・適用するのでここでは触らない。
        if (loadingState || populatingDevices || applyingAsioFast
            || applyingInitialDevices) return;
        if (deviceManager.getCurrentAudioDevice() == nullptr)
        { populateInitialDeviceBoxes(); return; }
        // preservedMain*は非同期通知で消さない。明示的なデバイス適用で消す。
        populatingDevices = true;
        populateInputDevices (true);
        populatingDevices = false;
        // 出力バス(v0.34/v0.34.1): メインと重なったバスはメインへ寄せ、
        // 重なりが解けた/開けなかったバスは割り当て直す。既に開けている
        // バスは再起動させない(音の途切れ防止)。
        if (auto* main = deviceManager.getCurrentAudioDevice())
            for (int b = 0; b < 3; ++b)
            {
                auto& bus = outputBuses[(size_t) b];
                if (bus.mode.load() != 2) continue;
                const bool overlaps = bus.desiredType == main->getTypeName()
                                   && bus.desiredName == main->getName();
                if (overlaps || feedForBus[b].load() < 0)
                    applyOutputBus (b);
            }
            // 開き直しで共用側が取り残されたら救済する(v0.36.1)
            for (int b = 0; b < 3; ++b)
                if (outputBuses[(size_t) b].mode.load() == 2
                    && ! outputBuses[(size_t) b].onMain.load()
                    && feedForBus[b].load() < 0)
                    applyOutputBus (b);
        populateInitialDeviceBoxes(); // メイン変更へ追随(v0.64.3)
    }


    // ===== 出力分け(v0.34): 耳/配信/VCの3バス =====
    // 耳=トークバックの返し、配信=デバイス音量のミックス、
    // VC=各chのVC送りのミックス。各バスにデバイスを割り当てられる。
    // 既定は耳=メイン、配信/VC=未割当（従来の聞こえ方を変えない）。
    // 別デバイスへはリングバッファ経由のため溜まり分(目安10ms前後)
    // 遅延が増える。同じデバイスを複数バスで選ぶと1つ開いて共用する。
    // 仮想デバイス候補の判定(v0.37): 名前に仮想ケーブル系の語を含むもの。
    // 自作ドライバは作らず、既に入っている仮想デバイスを見つけやすくする。
    static bool isVirtualOutputName (const juce::String& name)
    {
        static const char* keys[] = { "CABLE", "VB-Audio", "Virtual", "Voicemeeter",
            "VoiceMeeter", "Elgato Virtual", "Avsoft", "Synchronous Audio",
            "仮想", "Loopback", "BlackHole", "Soundflower" };
        for (auto* k : keys)
            if (name.containsIgnoreCase (juce::String::fromUTF8 (k))) return true;
        return false;
    }
    void populateOutputDevices()
    {
        outputChoices.clear();
        for (auto* type : deviceManager.getAvailableDeviceTypes())
        {
            type->scanForDevices();
            for (auto& name : type->getDeviceNames (false))
                outputChoices.push_back ({ type->getTypeName(), name, {}, 0 });
        }
        // v0.37: ★仮想候補を先頭へ。同じ名前なら低遅延系をDirectSoundより前に。
        auto typeRank = [] (const juce::String& t)
        {
            if (t.containsIgnoreCase ("Low Latency")) return 0;
            if (t.containsIgnoreCase ("Windows Audio")) return 1;
            if (t.containsIgnoreCase ("ASIO")) return 2;
            if (t.containsIgnoreCase ("DirectSound")) return 4;
            return 3;
        };
        std::stable_sort (outputChoices.begin(), outputChoices.end(),
            [&typeRank] (const InputChoice& a, const InputChoice& b)
            {
                const bool va = isVirtualOutputName (a.name);
                const bool vb = isVirtualOutputName (b.name);
                if (va != vb) return va;
                if (a.name != b.name) return a.name.compareIgnoreCase (b.name) < 0;
                return typeRank (a.type) < typeRank (b.type);
            });
        {
            int virtualCount = 0;
            for (auto& c : outputChoices)
                if (isVirtualOutputName (c.name)) ++virtualCount;
            busGuideLabel.setText (virtualCount > 0
                ? juce::String::fromUTF8 ("★仮想候補が") + juce::String (virtualCount)
                  + juce::String::fromUTF8 ("件見つかりました（一覧の先頭、★付き）。\n"
                      "配信バスには★の付いた出力を選び、OBS側では同じ名前の入力"
                      "（例: CABLE Output）をマイクに選んでください。\n"
                      "VCバスは配信とは別の★を選ぶと、Discordのマイクに分けて送れます。"
                      "同じ★を両方に選ぶと合算されます。")
                : juce::String::fromUTF8 ("仮想デバイスが見つかりません。\n"
                      "配信／VCを耳と分けて送るには、仮想ケーブル"
                      "（例: VB-Audio Virtual Cable等）の導入が必要です。"
                      "このソフトには同梱していません。\n"
                      "導入してからこの設定窓を開き直すと、一覧の先頭に★仮想候補として出ます。"
                      "それまでは配信／VCは「未割当」のままで大丈夫です"
                      "（耳の音は今まで通り出ます）。"),
                juce::dontSendNotification);
        }
        for (int b = 0; b < 3; ++b)
        {
            auto& bus = outputBuses[(size_t) b];
            bus.box.clear (juce::dontSendNotification);
            bus.box.addItem (juce::String::fromUTF8 ("未割当（音は出ない）"), 1);
            bus.box.addItem (juce::String::fromUTF8 ("メインと同じ出力"), 2);
            for (int i = 0; i < (int) outputChoices.size(); ++i)
                bus.box.addItem ((isVirtualOutputName (outputChoices[(size_t) i].name)
                                      ? juce::String::fromUTF8 ("★仮想候補: ")
                                      : juce::String())
                                     + outputChoices[(size_t) i].name
                                     + "  [" + outputChoices[(size_t) i].type + "]",
                                 i + 3);
            int sel = bus.mode.load() == 1 ? 2 : 1;
            if (bus.mode.load() == 2)
            {
                for (int i = 0; i < (int) outputChoices.size(); ++i)
                    if (outputChoices[(size_t) i].type == bus.desiredType
                        && outputChoices[(size_t) i].name == bus.desiredName)
                        sel = i + 3;
                if (sel == 1 && bus.desiredName.isNotEmpty())
                {
                    // 割り当て先が今の列挙に無い(v0.34.1)。「未割当」と
                    // 表示すると割り当てが消えたように見えるので明示する
                    bus.box.addItem (bus.desiredName + "  [" + bus.desiredType
                                         + juce::String::fromUTF8 ("]（未発見）"),
                                     (int) outputChoices.size() + 3);
                    sel = (int) outputChoices.size() + 3;
                }
            }
            bus.box.setSelectedId (sel, juce::dontSendNotification);
            bus.statusLabel.setText (busStatusText[b], juce::dontSendNotification);
        }
    }
    void closeOutputBus (int b)
    {
        feedForBus[b].store (-1);
        auto& bus = outputBuses[(size_t) b];
        if (bus.device != nullptr)
        {
            bus.device->stop();
            bus.device->close();
            bus.device.reset();
        }
        for (int other = 0; other < 3; ++other)
            if (other != b && feedForBus[other].load() == b)
                feedForBus[other].store (-1); // 共用していた側はapply側で開き直す
    }
    // 全バス適用+取り残し救済(v0.36.1): 共用側を先に適用した後で所有側を
    // 開き直すと closeOutputBus が共用側を -1 に戻すため、最後に
    // 割り当てがあるのに未接続のバスをもう一度適用する。
    void applyAllOutputBuses()
    {
        for (int b = 0; b < 3; ++b) applyOutputBus (b);
        for (int b = 0; b < 3; ++b)
            if (outputBuses[(size_t) b].mode.load() == 2
                && ! outputBuses[(size_t) b].onMain.load()
                && feedForBus[b].load() < 0)
                applyOutputBus (b);
    }
    void onOutputBusBoxChanged (int b)
    {
        auto& bus = outputBuses[(size_t) b];
        const int id = bus.box.getSelectedId();
        if (id <= 1)      { bus.mode.store (0); bus.desiredType.clear(); bus.desiredName.clear(); }
        else if (id == 2) { bus.mode.store (1); bus.desiredType.clear(); bus.desiredName.clear(); }
        else if (id - 3 < (int) outputChoices.size())
        {
            bus.mode.store (2);
            bus.desiredType = outputChoices[(size_t) (id - 3)].type;
            bus.desiredName = outputChoices[(size_t) (id - 3)].name;
        }
        applyOutputBus (b);
        for (int other = 0; other < 3; ++other)
            if (other != b && outputBuses[(size_t) other].mode.load() == 2
                && feedForBus[other].load() < 0)
                applyOutputBus (other); // 共用先が閉じたら自分の分を開き直す
        refreshMainPairRouting();
    }

    // ===== 最初の設定: 入力・出力別々ドロップダウン(v0.64.3) =====
    // 入力側は声マイクch1、出力側は耳へ聞く音。種類も別々に選べる。
    // ASIOは1つのメイン入出力で別ドライバを同時に開けないため、別機器/
    // 別種類の組み合わせでは出力側をメインにし、入力側は既存の別デバイス
    // 入力経路(ch1)で受ける。Windows Audio等の分離可能な同種ではメインの
    // 入力名/出力名を別々に設定するので、余分な溜まりは入らない。
    juce::String initialInputDesiredType() const
    {
        if (pendingInitialInputType.isNotEmpty()) return pendingInitialInputType;
        const auto& ch = channels[0];
        if (ch.desiredName.isNotEmpty()
            && ch.desiredType != appAudioTypeName()
            && ch.desiredType != fileAudioTypeName()
            && ch.desiredType != renderApoTypeName())
            return ch.desiredType;
        if (pendingInitialInputType.isNotEmpty()) return pendingInitialInputType;
        return deviceManager.getCurrentAudioDeviceType();
    }
    juce::String initialInputDesiredName() const
    {
        if (pendingInitialInputType.isNotEmpty()) return pendingInitialInputName;
        const auto& ch = channels[0];
        if (ch.desiredName.isNotEmpty()
            && ch.desiredType != appAudioTypeName()
            && ch.desiredType != fileAudioTypeName()
            && ch.desiredType != renderApoTypeName())
            return ch.desiredName;
        const auto setup = deviceManager.getAudioDeviceSetup();
        if (setup.inputDeviceName.isNotEmpty()) return setup.inputDeviceName;
        if (auto* main = deviceManager.getCurrentAudioDevice()) return main->getName();
        return pendingInitialInputName;
    }
    juce::String initialOutputDesiredType() const
    {
        if (pendingInitialOutputType.isNotEmpty()) return pendingInitialOutputType;
        const auto& bus = outputBuses[0];
        if (bus.mode.load() == 2 && bus.desiredName.isNotEmpty())
            return bus.desiredType;
        if (pendingInitialOutputType.isNotEmpty()) return pendingInitialOutputType;
        return deviceManager.getCurrentAudioDeviceType();
    }
    juce::String initialOutputDesiredName() const
    {
        if (pendingInitialOutputType.isNotEmpty()) return pendingInitialOutputName;
        const auto& bus = outputBuses[0];
        if (bus.mode.load() == 2 && bus.desiredName.isNotEmpty())
            return bus.desiredName;
        const auto setup = deviceManager.getAudioDeviceSetup();
        if (setup.outputDeviceName.isNotEmpty()) return setup.outputDeviceName;
        if (auto* main = deviceManager.getCurrentAudioDevice()) return main->getName();
        return pendingInitialOutputName;
    }
    void fillInitialDeviceBox (bool inputSide, const juce::String& typeName,
                               const juce::String& selectedName)
    {
        auto& box = inputSide ? initialInputDeviceBox : initialOutputDeviceBox;
        auto& choices = inputSide ? initialInputChoices : initialOutputChoices;
        choices.clear();
        box.clear (juce::dontSendNotification);
        const bool pendingTypeOnly = inputSide
            ? (pendingInitialInputType.isNotEmpty() && pendingInitialInputName.isEmpty())
            : (pendingInitialOutputType.isNotEmpty() && pendingInitialOutputName.isEmpty());
        box.addItem (pendingTypeOnly
                         ? juce::String::fromUTF8 ("デバイスを選んでください")
                         : juce::String::fromUTF8 (inputSide ? "メインと同じ入力"
                                                             : "メインと同じ出力"), 1);
        int selectedId = 1;
        for (auto* type : deviceManager.getAvailableDeviceTypes())
        {
            if (type->getTypeName() != typeName) continue;
            for (auto& name : type->getDeviceNames (inputSide))
            {
                choices.push_back ({ typeName, name, {}, 0 });
                box.addItem (name, (int) choices.size() + 1);
                if (name == selectedName)
                    selectedId = (int) choices.size() + 1;
            }
        }
        if (selectedName.isNotEmpty() && selectedId == 1)
        {
            // 未発見でも意図を消さず表示する。選ぶまでは今の配線を変えない。
            choices.push_back ({ typeName, selectedName, {}, 0 });
            box.addItem (selectedName + juce::String::fromUTF8 ("（未発見）"),
                         (int) choices.size() + 1);
            selectedId = (int) choices.size() + 1;
        }
        box.setSelectedId (selectedId, juce::dontSendNotification);
    }

    // Active channels(v0.64.4): 入力/出力それぞれ使うL/Rペア。
    static juce::BigInteger activePairMask (int l, int r)
    {
        juce::BigInteger mask;
        mask.setBit (juce::jlimit (0, 63, l));
        mask.setBit (juce::jlimit (0, 63, r));
        return mask;
    }
    juce::StringArray initialChannelNames (bool inputSide)
    {
        juce::StringArray names;
        if (inputSide)
        {
            const int feed = feedForChannel[0].load();
            if (externalDevices[0] != nullptr)
                names = externalDevices[0]->getInputChannelNames();
            else if (feed >= 0 && feed < maxChannels
                     && externalDevices[(size_t) feed] != nullptr)
                names = externalDevices[(size_t) feed]->getInputChannelNames();
            else if (auto* main = deviceManager.getCurrentAudioDevice();
                     main != nullptr
                     && (channels[0].desiredName.isEmpty()
                         || (main->getTypeName() == channels[0].desiredType
                             && main->getName() == channels[0].desiredName)))
                names = main->getInputChannelNames();
        }
        else
        {
            const int feed = feedForBus[0].load();
            if (outputBuses[0].mode.load() == 2
                && outputBuses[0].device != nullptr)
                names = outputBuses[0].device->getOutputChannelNames();
            else if (outputBuses[0].mode.load() == 2
                     && feed >= 0 && feed < 3
                     && outputBuses[(size_t) feed].device != nullptr)
                names = outputBuses[(size_t) feed].device->getOutputChannelNames();
            else if (auto* main = deviceManager.getCurrentAudioDevice())
                names = main->getOutputChannelNames();
        }
        const int selectedMax = inputSide
            ? juce::jmax (initialInputChannelL.load(), initialInputChannelR.load())
            : juce::jmax (initialOutputChannelL.load(), initialOutputChannelR.load());
        // 実チャンネル名が取れたら実数で打ち切る(実在しない番号を選ばせない)。
        // 未発見時だけ汎用8chを出す(v0.64.4監査)。
        const int wanted = names.isEmpty() ? 8 : names.size();
        juce::ignoreUnused (selectedMax);
        while (names.size() < wanted)
            names.add ((inputSide ? "In " : "Out ")
                       + juce::String (names.size() + 1));
        return names;
    }
    void refreshMainPairRouting()
    {
        auto* main = deviceManager.getCurrentAudioDevice();
        mainInputUsesPair.store (main != nullptr
            && (channels[0].desiredName.isEmpty()
                || (main->getTypeName() == channels[0].desiredType
                    && main->getName() == channels[0].desiredName)));
        mainOutputUsesPair.store (outputBuses[0].mode.load() == 1
                                  || outputBuses[0].onMain.load());
    }
    void fillInitialChannelBoxes()
    {
        auto fill = [] (juce::ComboBox& box, const juce::StringArray& names,
                        bool inputSide, int selected)
        {
            box.clear (juce::dontSendNotification);
            for (int i = 0; i < names.size(); ++i)
                box.addItem ((inputSide ? "In" : "Out") + juce::String (i + 1)
                                 + ": " + names[i], i + 1);
            box.setSelectedId (juce::jlimit (1, names.size(), selected + 1),
                               juce::dontSendNotification);
        };
        const auto inNames = initialChannelNames (true);
        const auto outNames = initialChannelNames (false);
        fill (initialInputChannelLBox, inNames, true, initialInputChannelL.load());
        fill (initialInputChannelRBox, inNames, true, initialInputChannelR.load());
        fill (initialOutputChannelLBox, outNames, false, initialOutputChannelL.load());
        fill (initialOutputChannelRBox, outNames, false, initialOutputChannelR.load());
    }
    void onInitialActiveChannelChanged (bool inputSide)
    {
        if (refreshingInitialDeviceBoxes || applyingInitialDevices) return;
        const int oldL = inputSide ? initialInputChannelL.load()
                                   : initialOutputChannelL.load();
        const int oldR = inputSide ? initialInputChannelR.load()
                                   : initialOutputChannelR.load();
        const int newL = juce::jmax (0, (inputSide ? initialInputChannelLBox
                                                   : initialOutputChannelLBox)
                                           .getSelectedId() - 1);
        const int newR = juce::jmax (0, (inputSide ? initialInputChannelRBox
                                                   : initialOutputChannelRBox)
                                           .getSelectedId() - 1);
        if (newL == oldL && newR == oldR) return;
        if (inputSide)
        { initialInputChannelL.store (newL); initialInputChannelR.store (newR); }
        else
        { initialOutputChannelL.store (newL); initialOutputChannelR.store (newR); }
        juce::String error;
        auto* mainDev = deviceManager.getCurrentAudioDevice();
        const bool inputIsMain = mainDev != nullptr
            && (channels[0].desiredName.isEmpty()
                || (mainDev->getTypeName() == channels[0].desiredType
                    && mainDev->getName() == channels[0].desiredName));
        const bool outputIsMain = outputBuses[0].mode.load() == 1
            || outputBuses[0].onMain.load();
        if (inputSide && ! inputIsMain
            && channels[0].desiredName.isNotEmpty()
            && channels[0].desiredType != appAudioTypeName()
            && channels[0].desiredType != fileAudioTypeName()
            && channels[0].desiredType != renderApoTypeName()
            && (externalDevices[0] != nullptr || feedForChannel[0].load() >= 0))
        {
            closeExternalInput (0);
            applyInputSelection (0);
            if (feedForChannel[0].load() < 0)
                error = inputStatus[0];
        }
        else if (! inputSide && outputBuses[0].mode.load() == 2
                 && ! outputBuses[0].onMain.load()
                 && (outputBuses[0].device != nullptr
                     || feedForBus[0].load() >= 0))
        {
            applyOutputBus (0);
            for (int b = 1; b < 3; ++b)
                if (outputBuses[(size_t) b].mode.load() == 2
                    && ! outputBuses[(size_t) b].onMain.load()
                    && feedForBus[b].load() < 0)
                    applyOutputBus (b); // 共用で閉じた側を開き直す
            if (feedForBus[0].load() < 0 && ! outputBuses[0].onMain.load())
                error = busStatusText[0];
        }
        else if (mainDev != nullptr
                 && (inputSide ? inputIsMain : outputIsMain))
        {
            applyingInitialDevices = true;
            const auto oldSetup = deviceManager.getAudioDeviceSetup();
            auto setup = oldSetup;
            if (inputSide)
            {
                setup.inputChannels = activePairMask (newL, newR);
                setup.useDefaultInputChannels = false;
            }
            else
            {
                setup.outputChannels = activePairMask (newL, newR);
                setup.useDefaultOutputChannels = false;
            }
            error = deviceManager.setAudioDeviceSetup (setup, true);
            if (error.isEmpty())
            {
                auto* now = deviceManager.getCurrentAudioDevice();
                const auto active = now == nullptr ? juce::BigInteger()
                    : (inputSide ? now->getActiveInputChannels()
                                 : now->getActiveOutputChannels());
                if (now == nullptr || ! active[newL] || ! active[newR])
                    error = juce::String::fromUTF8 (
                        "選んだチャンネルがこのデバイスにありません");
            }
            if (error.isNotEmpty())
                deviceManager.setAudioDeviceSetup (oldSetup, true); // 旧配線へ戻す
            applyingInitialDevices = false;
            if (error.isEmpty())
            {
                populateInputDevices (true);
                populateOutputDevices();
            }
        }
        // それ以外(耳未割当/アプリ・ファイル入力等)は意図だけ保持し、
        // 次にその経路を開く時に適用する。
        if (error.isNotEmpty())
        {
            if (inputSide)
            { initialInputChannelL.store (oldL); initialInputChannelR.store (oldR); }
            else
            { initialOutputChannelL.store (oldL); initialOutputChannelR.store (oldR); }
            initialDeviceStatusOverride = juce::String::fromUTF8 (
                "⚠ Active channelsを変更できませんでした（元の選択に戻します）: ")
                + error;
            // 閉じた別入力/耳バスを元のペアで開き直す
            if (inputSide && channels[0].desiredName.isNotEmpty())
                applyInputSelection (0);
            if (! inputSide && outputBuses[0].mode.load() == 2)
            {
                applyOutputBus (0);
                for (int b = 1; b < 3; ++b)
                    if (outputBuses[(size_t) b].mode.load() == 2
                        && ! outputBuses[(size_t) b].onMain.load()
                        && feedForBus[b].load() < 0)
                        applyOutputBus (b);
            }
        }
        else
        {
            initialDeviceStatusOverride =
                juce::String::fromUTF8 (inputSide ? "入力" : "出力")
                + juce::String::fromUTF8 ("Active channels: ")
                + (inputSide ? "In" : "Out") + juce::String (newL + 1)
                + " / " + (inputSide ? "In" : "Out") + juce::String (newR + 1)
                + juce::String::fromUTF8 ("（L / R）");
            if (preservedMainDeviceType.isNotEmpty()
                && (inputSide ? inputIsMain : outputIsMain))
            {
                if (inputSide)
                    preservedMainInputChannels = activePairMask (newL, newR);
                else
                    preservedMainOutputChannels = activePairMask (newL, newR);
            }
            // 共用相手への影響を隠さない(v0.64.4監査)
            bool shared = false;
            if (inputSide)
                for (int c = 1; c < channelCount(); ++c)
                    if (feedForChannel[c].load() == 0) shared = true;
            else
                for (int b = 1; b < 3; ++b)
                    if (feedForBus[b].load() == 0) shared = true;
            if (shared)
                initialDeviceStatusOverride += juce::String::fromUTF8 (
                    "。同じデバイスを共用中の他ch／バスも同じチャンネルになります");
        }
        populateInitialDeviceBoxes();
    }
    void populateInitialDeviceBoxes (bool clearStatus = false)
    {
        if (clearStatus
            && ! initialDeviceStatusOverride.startsWith (juce::String::fromUTF8 ("⚠")))
            initialDeviceStatusOverride.clear();
        if (refreshingInitialDeviceBoxes) return;
        refreshingInitialDeviceBoxes = true;
        juce::StringArray typeNames;
        for (auto* type : deviceManager.getAvailableDeviceTypes())
        {
            type->scanForDevices();
            typeNames.add (type->getTypeName());
        }
        auto fillTypes = [&typeNames] (juce::ComboBox& box, juce::String desired)
        {
            auto shown = typeNames;
            if (desired.isNotEmpty() && ! shown.contains (desired))
                shown.add (desired);
            box.clear (juce::dontSendNotification);
            for (int i = 0; i < shown.size(); ++i)
                box.addItem (shown[i], i + 1);
            const int idx = shown.indexOf (desired);
            if (idx >= 0) box.setSelectedId (idx + 1, juce::dontSendNotification);
            else if (! shown.isEmpty()) box.setSelectedId (1, juce::dontSendNotification);
        };
        const auto inType = initialInputDesiredType();
        const auto outType = initialOutputDesiredType();
        fillTypes (initialInputTypeBox, inType);
        fillTypes (initialOutputTypeBox, outType);
        fillInitialDeviceBox (true, inType, initialInputDesiredName());
        fillInitialDeviceBox (false, outType, initialOutputDesiredName());
        refreshMainPairRouting();
        fillInitialChannelBoxes(); // Active channels(v0.64.4)
        juce::String note = juce::String::fromUTF8 (
            "入力と出力は別々に選べます（ASIO／Windows Audioも別々で可）。"
            "Active channelsも入力側・出力側で別々に選べます。");
        if (channels[0].desiredType == appAudioTypeName()
            || channels[0].desiredType == fileAudioTypeName()
            || channels[0].desiredType == renderApoTypeName())
            note += juce::String::fromUTF8 (
                " 現在ch1はアプリ音声/音声ファイル/APO吸収入力です。ここで選ぶと置き換わります。");
        if (outputBuses[0].mode.load() == 0)
            note += juce::String::fromUTF8 (
                " 現在耳バスは未割当です。出力デバイスを選ぶと耳へ出ます。");
        initialDeviceStatusLabel.setText (
            initialDeviceStatusOverride.isNotEmpty() ? initialDeviceStatusOverride : note,
            juce::dontSendNotification);
        refreshingInitialDeviceBoxes = false;
    }
    void onInitialDeviceTypeChanged (bool inputSide)
    {
        if (refreshingInitialDeviceBoxes || applyingInitialDevices) return;
        const auto typeName =
            (inputSide ? initialInputTypeBox : initialOutputTypeBox).getText();
        if (inputSide)
        { pendingInitialInputType = typeName; pendingInitialInputName.clear(); }
        else
        { pendingInitialOutputType = typeName; pendingInitialOutputName.clear(); }
        initialDeviceStatusOverride = juce::String::fromUTF8 (
            "種類を変えました。デバイスを選ぶと切り替わります（選ぶまでは今のまま）。");
        populateInitialDeviceBoxes();
    }
    void onInitialDeviceChanged (bool inputSide)
    {
        if (refreshingInitialDeviceBoxes || applyingInitialDevices) return;
        const auto& box = inputSide ? initialInputDeviceBox : initialOutputDeviceBox;
        const auto& choices = inputSide ? initialInputChoices : initialOutputChoices;
        const int idx = box.getSelectedId() - 2;
        InputChoice chosen;
        if (idx < 0 || idx >= (int) choices.size())
        {
            const bool pendingTypeOnly = inputSide
                ? (pendingInitialInputType.isNotEmpty() && pendingInitialInputName.isEmpty())
                : (pendingInitialOutputType.isNotEmpty() && pendingInitialOutputName.isEmpty());
            if (pendingTypeOnly)
            {
                if (inputSide)
                { pendingInitialInputType.clear(); pendingInitialInputName.clear(); }
                else
                { pendingInitialOutputType.clear(); pendingInitialOutputName.clear(); }
                initialDeviceStatusOverride.clear();
                populateInitialDeviceBoxes();
                return;
            }
            // 「メインと同じ入力/出力」を明示選択として適用する
            const auto setup = deviceManager.getAudioDeviceSetup();
            chosen = { deviceManager.getCurrentAudioDeviceType(),
                       inputSide ? setup.inputDeviceName : setup.outputDeviceName, {}, 0 };
            if (chosen.name.isEmpty())
                if (auto* main = deviceManager.getCurrentAudioDevice())
                    chosen.name = main->getName();
            if (chosen.name.isEmpty()) { populateInitialDeviceBoxes(); return; }
        }
        else
            chosen = choices[(size_t) idx];
        bool listed = false;
        for (auto* type : deviceManager.getAvailableDeviceTypes())
            if (type->getTypeName() == chosen.type)
            {
                type->scanForDevices();
                listed = type->getDeviceNames (inputSide).contains (chosen.name);
            }
        if (! listed)
        {
            initialDeviceStatusOverride = juce::String::fromUTF8 (
                "⚠ 選んだデバイスが見つかりません: ") + chosen.name
                + juce::String::fromUTF8 ("（今の配線は変えていません。接続してから選び直してください）");
            populateInitialDeviceBoxes();
            return;
        }
        InputChoice inChoice { initialInputDesiredType(), initialInputDesiredName(), {}, 0 };
        InputChoice outChoice { initialOutputDesiredType(), initialOutputDesiredName(), {}, 0 };
        if (inputSide) inChoice = chosen; else outChoice = chosen;
        if (inChoice.name.isEmpty() || outChoice.name.isEmpty())
        {
            // メイン未選択の初回など。選んだ側を保持し、もう片方を待つ。
            if (inputSide)
            { pendingInitialInputType = chosen.type; pendingInitialInputName = chosen.name; }
            else
            { pendingInitialOutputType = chosen.type; pendingInitialOutputName = chosen.name; }
            initialDeviceStatusOverride = juce::String::fromUTF8 ("もう片方（")
                + juce::String::fromUTF8 (inputSide ? "出力" : "入力")
                + juce::String::fromUTF8 ("デバイス）も選んでください。選んだ側は保持しています。");
            populateInitialDeviceBoxes();
            return;
        }
        const bool preserveInputSpecial = ! inputSide
            && pendingInitialInputName.isEmpty()
            && (channels[0].desiredType == appAudioTypeName()
                || channels[0].desiredType == fileAudioTypeName()
                || channels[0].desiredType == renderApoTypeName());
        const bool preserveEarUnassigned = inputSide
            && pendingInitialOutputName.isEmpty()
            && outputBuses[0].mode.load() == 0;
        const bool preserveEarSeparate = inputSide
            && outputBuses[0].mode.load() == 2;
        applyInitialDevicePair (inChoice, outChoice, preserveInputSpecial,
                                preserveEarUnassigned, preserveEarSeparate);
    }
    void applyInitialDevicePair (const InputChoice& inChoice,
                                 const InputChoice& outChoice,
                                 bool preserveInputSpecial,
                                 bool preserveEarUnassigned,
                                 bool preserveEarSeparate)
    {
        const auto savedInputType = channels[0].desiredType;
        const auto savedInputName = channels[0].desiredName;
        const int savedEarMode = outputBuses[0].mode.load();
        const auto savedEarType = outputBuses[0].desiredType;
        const auto savedEarName = outputBuses[0].desiredName;
        bool closedBus[3] = {};
        applyingInitialDevices = true;
        const auto oldType = deviceManager.getCurrentAudioDeviceType();
        const auto oldSetup = deviceManager.getAudioDeviceSetup();
        juce::AudioIODeviceType* inTypeObj = nullptr;
        juce::AudioIODeviceType* outTypeObj = nullptr;
        for (auto* type : deviceManager.getAvailableDeviceTypes())
        {
            if (type->getTypeName() == inChoice.type) inTypeObj = type;
            if (type->getTypeName() == outChoice.type) outTypeObj = type;
        }
        const bool sameDevice = inChoice.type == outChoice.type
                             && inChoice.name == outChoice.name;
        const bool sameTypeSeparate = inChoice.type == outChoice.type
            && inTypeObj != nullptr && inTypeObj->hasSeparateInputsAndOutputs();
        // メインへ移す機器を別デバイス入力/出力バスが掴んでいるとASIO等で
        // 二重オープン失敗になるため、先に閉じる(成功後に全て開き直す)。
        for (int c = 0; c < maxChannels; ++c)
            if (externalDevices[(size_t) c] != nullptr
                && ((channels[(size_t) c].desiredType == inChoice.type
                     && channels[(size_t) c].desiredName == inChoice.name)
                    || (channels[(size_t) c].desiredType == outChoice.type
                        && channels[(size_t) c].desiredName == outChoice.name)))
                closeExternalInput (c);
        for (int b = 0; b < 3; ++b)
            if (outputBuses[(size_t) b].device != nullptr
                && ((outputBuses[(size_t) b].desiredType == inChoice.type
                     && outputBuses[(size_t) b].desiredName == inChoice.name)
                    || (outputBuses[(size_t) b].desiredType == outChoice.type
                        && outputBuses[(size_t) b].desiredName == outChoice.name)))
            { closeOutputBus (b); closedBus[b] = true; }
        juce::String error;
        if (sameDevice || sameTypeSeparate)
        {
            const bool alreadyExact = oldType == inChoice.type
                && oldSetup.inputDeviceName == inChoice.name
                && oldSetup.outputDeviceName == outChoice.name
                && oldSetup.inputChannels == activePairMask (
                       initialInputChannelL.load(), initialInputChannelR.load())
                && oldSetup.outputChannels == activePairMask (
                       initialOutputChannelL.load(), initialOutputChannelR.load())
                && ! oldSetup.useDefaultInputChannels
                && ! oldSetup.useDefaultOutputChannels
                && deviceManager.getCurrentAudioDevice() != nullptr
                && deviceManager.getCurrentAudioDevice()
                       ->getActiveInputChannels()[initialInputChannelL.load()]
                && deviceManager.getCurrentAudioDevice()
                       ->getActiveOutputChannels()[initialOutputChannelL.load()];
            if (! alreadyExact)
            {
                if (oldType != inChoice.type)
                    deviceManager.setCurrentAudioDeviceType (inChoice.type, true);
                auto setup = deviceManager.getAudioDeviceSetup();
                setup.inputDeviceName = inChoice.name;
                setup.outputDeviceName = outChoice.name;
                setup.inputChannels = activePairMask (
                    initialInputChannelL.load(), initialInputChannelR.load());
                setup.outputChannels = activePairMask (
                    initialOutputChannelL.load(), initialOutputChannelR.load());
                setup.useDefaultInputChannels = false;
                setup.useDefaultOutputChannels = false;
                setup.sampleRate = oldSetup.sampleRate; // 48kHz等はできるだけ維持
                setup.bufferSize = oldSetup.bufferSize;
                error = deviceManager.setAudioDeviceSetup (setup, true);
            }
            if (error.isEmpty())
            {
                channels[0].desiredType = inChoice.type;
                channels[0].desiredName.clear(); // メイン入力を使う
                outputBuses[0].mode.store (1);    // 耳=メイン出力
                outputBuses[0].desiredType.clear();
                outputBuses[0].desiredName.clear();
            }
        }
        else
        {
            // 別機器/別種類: 通常は出力側をメインにし入力はch1別デバイス。
            // 耳バス別割当を保持する時だけ入力側をメインにし、耳は別割当のまま。
            const auto& mainChoice = preserveEarSeparate ? inChoice : outChoice;
            auto* mainTypeObj = preserveEarSeparate ? inTypeObj : outTypeObj;
            const bool alreadyExact = oldType == mainChoice.type
                && (preserveEarSeparate ? oldSetup.inputDeviceName == mainChoice.name
                                        : oldSetup.outputDeviceName == mainChoice.name)
                && (preserveEarSeparate
                        ? oldSetup.inputChannels == activePairMask (
                              initialInputChannelL.load(), initialInputChannelR.load())
                        : oldSetup.outputChannels == activePairMask (
                              initialOutputChannelL.load(), initialOutputChannelR.load()))
                && deviceManager.getCurrentAudioDevice() != nullptr;
            if (! alreadyExact)
            {
                if (oldType != mainChoice.type)
                    deviceManager.setCurrentAudioDeviceType (mainChoice.type, true);
                auto setup = deviceManager.getAudioDeviceSetup();
                if (mainTypeObj != nullptr && mainTypeObj->hasSeparateInputsAndOutputs())
                {
                    setup.inputDeviceName = juce::String();
                    setup.outputDeviceName = juce::String();
                    for (auto& name : mainTypeObj->getDeviceNames (true))
                        if (name == mainChoice.name) setup.inputDeviceName = name;
                    for (auto& name : mainTypeObj->getDeviceNames (false))
                        if (name == mainChoice.name) setup.outputDeviceName = name;
                    if (preserveEarSeparate) setup.inputDeviceName = mainChoice.name;
                    else setup.outputDeviceName = mainChoice.name;
                }
                else
                {
                    setup.inputDeviceName = mainChoice.name; // ASIO等は入出力同名必須
                    setup.outputDeviceName = mainChoice.name;
                }
                // 使う側だけActive channelsを開く(v0.64.4)。出力メイン時に
                // 出力機器の入力欄へ引っ張られないよう、反対側は空にする。
                if (preserveEarSeparate)
                {
                    setup.inputChannels = activePairMask (
                        initialInputChannelL.load(), initialInputChannelR.load());
                    setup.outputChannels.clear();
                }
                else
                {
                    setup.inputChannels.clear();
                    setup.outputChannels = activePairMask (
                        initialOutputChannelL.load(), initialOutputChannelR.load());
                }
                setup.useDefaultInputChannels = false;
                setup.useDefaultOutputChannels = false;
                setup.sampleRate = oldSetup.sampleRate;
                setup.bufferSize = oldSetup.bufferSize;
                error = deviceManager.setAudioDeviceSetup (setup, true);
                if (error.isNotEmpty())
                {   // 片側だけ開けないドライバ向け: 反対側は既定で開き直す
                    if (preserveEarSeparate) setup.useDefaultOutputChannels = true;
                    else setup.useDefaultInputChannels = true;
                    error = deviceManager.setAudioDeviceSetup (setup, true);
                }
            }
            if (error.isEmpty())
            {
                channels[0].desiredType = inChoice.type;
                channels[0].desiredName = preserveEarSeparate ? juce::String()
                                                              : inChoice.name;
                if (preserveEarSeparate)
                {
                    outputBuses[0].mode.store (2);
                    outputBuses[0].desiredType = outChoice.type;
                    outputBuses[0].desiredName = outChoice.name;
                }
                else
                {
                    outputBuses[0].mode.store (1);
                    outputBuses[0].desiredType.clear();
                    outputBuses[0].desiredName.clear();
                }
            }
        }
        if (error.isEmpty())
        {
            auto* now = deviceManager.getCurrentAudioDevice();
            if (now == nullptr)
                error = juce::String::fromUTF8 ("メイン デバイスが開いていません");
            else if (! preserveEarUnassigned && ! preserveEarSeparate
                     && (! now->getActiveOutputChannels()[initialOutputChannelL.load()]
                         || ! now->getActiveOutputChannels()[initialOutputChannelR.load()]))
                error = juce::String::fromUTF8 ("選んだ出力チャンネルがありません: ") + outChoice.name;
            else if ((sameDevice || sameTypeSeparate || preserveEarSeparate)
                     && ! preserveInputSpecial
                     && (! now->getActiveInputChannels()[initialInputChannelL.load()]
                         || ! now->getActiveInputChannels()[initialInputChannelR.load()]))
                error = juce::String::fromUTF8 ("選んだ入力チャンネルがありません: ") + inChoice.name;
            if (error.isNotEmpty())
            {
                // 意図を成功扱いにしない。ch1/耳バスの書き換えも戻す。
                channels[0].desiredType = savedInputType;
                channels[0].desiredName = savedInputName;
                outputBuses[0].mode.store (savedEarMode);
                outputBuses[0].desiredType = savedEarType;
                outputBuses[0].desiredName = savedEarName;
            }
        }
        if (error.isEmpty())
        {
            if (preserveInputSpecial)
            {
                channels[0].desiredType = savedInputType;
                channels[0].desiredName = savedInputName;
            }
            if (preserveEarUnassigned)
            {
                outputBuses[0].mode.store (0);
                outputBuses[0].desiredType.clear();
                outputBuses[0].desiredName.clear();
            }
            pendingInitialInputType.clear(); pendingInitialInputName.clear();
            pendingInitialOutputType.clear(); pendingInitialOutputName.clear();
            preservedMainDeviceType.clear();
            preservedMainInputName.clear();
            preservedMainOutputName.clear();
        }
        else
        {
            juce::String rollbackError;
            if (deviceManager.getCurrentAudioDeviceType() != oldType
                && oldType.isNotEmpty())
                deviceManager.setCurrentAudioDeviceType (oldType, true);
            if (oldSetup.outputDeviceName.isNotEmpty()
                || oldSetup.inputDeviceName.isNotEmpty())
                rollbackError = deviceManager.setAudioDeviceSetup (oldSetup, true);
            if (rollbackError.isNotEmpty())
                error += juce::String::fromUTF8 ("／旧デバイスへも戻せませんでした: ")
                       + rollbackError;
            // 閉じた別入力/バスを開き直す
            populateInputDevices (true);
            populateOutputDevices();
            for (int b = 0; b < 3; ++b)
                if (b == 0 || closedBus[b]) applyOutputBus (b);
            for (int b = 0; b < 3; ++b)
                if (outputBuses[(size_t) b].mode.load() == 2
                    && ! outputBuses[(size_t) b].onMain.load()
                    && feedForBus[b].load() < 0)
                    applyOutputBus (b); // 共用側救済
        }
        applyingInitialDevices = false;
        if (error.isNotEmpty())
        {
            pendingInitialInputType.clear(); pendingInitialInputName.clear();
            pendingInitialOutputType.clear(); pendingInitialOutputName.clear();
            initialDeviceStatusOverride = juce::String::fromUTF8 (
                "⚠ デバイスを開けませんでした: ") + error
                + juce::String::fromUTF8 ("（表示は今の配線に戻します）");
            populateInitialDeviceBoxes();
            soloStatusLabel.setText (initialDeviceStatusOverride,
                                     juce::dontSendNotification);
            return;
        }
        populateInputDevices (true);
        populateOutputDevices();
        for (int b = 0; b < 3; ++b)
            if (b == 0 || closedBus[b]) applyOutputBus (b);
        for (int b = 0; b < 3; ++b)
            if (outputBuses[(size_t) b].mode.load() == 2
                && ! outputBuses[(size_t) b].onMain.load()
                && feedForBus[b].load() < 0)
                applyOutputBus (b); // 共用側救済
        const bool separateInput = ! (sameDevice || sameTypeSeparate)
                                && ! preserveInputSpecial && ! preserveEarSeparate;
        const bool separateInputOk = ! separateInput
            || feedForChannel[0].load() >= 0;
        if (! separateInputOk)
        {
            channels[0].setAllBusMuted (true); // 意図しないメイン入力へ落とさない(全バスM v0.64.6)
            refreshMuteButtons();
        }
        juce::String rateText;
        if (auto* now = deviceManager.getCurrentAudioDevice())
            rateText = " " + juce::String (now->getCurrentSampleRate(), 0)
                     + "Hz buffer " + juce::String (now->getCurrentBufferSizeSamples());
        initialDeviceStatusOverride =
            (separateInputOk ? juce::String() : juce::String::fromUTF8 ("⚠ 入力を開けませんでした。ch1を全バス（耳/配/VC）ミュートしました: "))
            + juce::String::fromUTF8 ("入力: ")
            + (preserveInputSpecial ? savedInputName + " [" + savedInputType + "]"
                                    : inChoice.name + " [" + inChoice.type + "]")
            + juce::String::fromUTF8 (" ／ 出力: ")
            + outChoice.name + " [" + outChoice.type + "]" + rateText
            + ((sameDevice || sameTypeSeparate)
                   ? juce::String::fromUTF8 ("（メイン入出力）")
                   : preserveEarSeparate
                         ? juce::String::fromUTF8 ("（入力=メイン、耳は別デバイス出力のまま）")
                         : juce::String::fromUTF8 ("（出力=メイン、入力=ch1別デバイス入力。溜まり分だけ遅延増）"))
            + (preserveEarUnassigned
                   ? juce::String::fromUTF8 ("。耳バスは未割当のままです")
                   : juce::String())
            + juce::String::fromUTF8 ("。「メインと同じ」の他ch／バスもメイン変更に追随します。");
        populateInitialDeviceBoxes();
        soloStatusLabel.setText (initialDeviceStatusOverride,
                                 juce::dontSendNotification);
    }
    void applyOutputBus (int b)
    {
        auto& bus = outputBuses[(size_t) b];
        closeOutputBus (b);
        bus.onMain.store (false);
        auto setStatus = [this, b] (const juce::String& t)
        {
            busStatusText[b] = t;
            outputBuses[(size_t) b].statusLabel.setText (t, juce::dontSendNotification);
        };
        if (bus.mode.load() == 0)
        { setStatus (juce::String::fromUTF8 ("未割当（音は出ません）")); return; }
        if (bus.mode.load() == 1)
        { setStatus (juce::String::fromUTF8 ("メイン出力へ")); return; }
        // 別デバイス。メインと同一なら二重に開かない(v0.34.1: 割り当て
        // 自体は消さず保持する。メインを戻せば自動で開き直す。音は
        // 音声側でメイン出力へ合算する)
        if (auto* main = deviceManager.getCurrentAudioDevice();
            main != nullptr && main->getTypeName() == bus.desiredType
            && main->getName() == bus.desiredName)
        {
            bus.onMain.store (true); // 音声側はメイン出力へ合算する
            setStatus (juce::String::fromUTF8 ("メインと同じデバイスのためメイン出力へ（割り当ては保持。メインを変えると自動で別送り再開）: ")
                       + bus.desiredName);
            return;
        }
        for (int other = 0; other < 3; ++other)
        {
            if (other == b) continue;
            auto& ob = outputBuses[(size_t) other];
            if (ob.mode.load() == 2 && ob.device != nullptr
                && ob.desiredType == bus.desiredType
                && ob.desiredName == bus.desiredName)
            {
                if (b == 0)
                {   // 耳は出力Active channels指定で開き直す(v0.64.4)
                    closeOutputBus (other);
                    break;
                }
                // 同じ別デバイスは1つ開いて共用（ミックスが合算される）
                feedForBus[b].store (other);
                setStatus (juce::String::fromUTF8 ("他バスと共用: ") + bus.desiredName);
                return;
            }
        }
        juce::AudioIODeviceType* typeObj = nullptr;
        for (auto* t : deviceManager.getAvailableDeviceTypes())
            if (t->getTypeName() == bus.desiredType) typeObj = t;
        std::unique_ptr<juce::AudioIODevice> dev;
        if (typeObj != nullptr)
        {
            typeObj->scanForDevices();
            dev.reset (typeObj->createDevice (bus.desiredName, "")); // 出力専用
        }
        if (dev == nullptr)
        {
            setStatus (juce::String::fromUTF8 ("⚠ 開けませんでした: ") + bus.desiredName
                       + juce::String::fromUTF8 ("（このバスは無音）"));
            return;
        }
        const double mainSR = currentSampleRate > 0 ? currentSampleRate : 48000.0;
        double sr = 0.0;
        for (double r : dev->getAvailableSampleRates())
            if (std::abs (r - mainSR) < 1.0) sr = r;
        if (sr <= 0.0)
            for (double r : dev->getAvailableSampleRates())
                if (std::abs (r - 48000.0) < 1.0) sr = r;
        if (sr <= 0.0 && ! dev->getAvailableSampleRates().isEmpty())
            sr = dev->getAvailableSampleRates().getFirst();
        int buf = dev->getDefaultBufferSize();
        {
            int best = 0;
            for (int bs : dev->getAvailableBufferSizes())
                if (bs >= 128 && (best == 0 || bs < best)) best = bs;
            if (best > 0) buf = best;
        }
        juce::BigInteger outChans;
        if (b == 0)
        {
            outChans = activePairMask (initialOutputChannelL.load(),
                                       initialOutputChannelR.load());
            const int lo = juce::jmin (initialOutputChannelL.load(),
                                       initialOutputChannelR.load());
            bus.feed.destMap[0].store (
                initialOutputChannelL.load() == lo ? 0
                    : (initialOutputChannelL.load() == initialOutputChannelR.load() ? 0 : 1));
            bus.feed.destMap[1].store (
                initialOutputChannelR.load() == lo ? 0
                    : (initialOutputChannelL.load() == initialOutputChannelR.load() ? 0 : 1));
        }
        else
        {
            outChans.setRange (0, 2, true);
            bus.feed.destMap[0].store (0);
            bus.feed.destMap[1].store (1);
        }
        const juce::BigInteger inChans;
        const auto error = dev->open (inChans, outChans, sr, buf);
        if (error.isNotEmpty())
        {
            setStatus (juce::String::fromUTF8 ("⚠ 開けませんでした: ") + bus.desiredName
                       + " (" + error + juce::String::fromUTF8 (")（このバスは無音）"));
            return;
        }
        {
            const auto active = dev->getActiveOutputChannels();
            const int wantL = b == 0 ? initialOutputChannelL.load() : 0;
            const int wantR = b == 0 ? initialOutputChannelR.load() : 1;
            if (! active[wantL] || ! active[wantR])
            {
                dev->close();
                setStatus (juce::String::fromUTF8 (
                    "⚠ 選んだ出力チャンネルがありません: ") + bus.desiredName
                    + " Out" + juce::String (wantL + 1)
                    + "/Out" + juce::String (wantR + 1)
                    + juce::String::fromUTF8 ("（このバスは無音）"));
                return;
            }
            auto rank = [&active] (int bit)
            {
                int r = 0;
                for (int i = 0; i < bit; ++i) if (active[i]) ++r;
                return r;
            };
            bus.feed.destMap[0].store (rank (wantL));
            bus.feed.destMap[1].store (rank (wantR));
        }
        bus.feed.flushPending.store (true);
        dev->start (&bus.feed);
        bus.device = std::move (dev);
        feedForBus[b].store (b);
        setStatus (bus.desiredName + " " + juce::String (sr, 0) + "Hz buffer "
                   + juce::String (bus.device->getCurrentBufferSizeSamples())
                   + juce::String::fromUTF8 ("（溜まり分だけ遅延が増えます）"));
    }

    // ===== フェーダーレイヤー(v0.35) =====
    float layerGain (ChannelStrip& ch, int layer) const
    {
        return layer == 0 ? ch.talkbackGain.load()
             : layer == 2 ? ch.vcGain.load() : ch.streamGain.load();
    }
    // Mボタン表示を全ch選択中レイヤーへ追随させる(v0.64.6)。
    // レイヤー切替・追加/削除・読込・並べ替えの後に呼ぶ。ボタンは
    // 1個しかないため、表示は常に「今のレイヤーのM状態」になる。
    void refreshMuteButtons()
    {
        const int layer = juce::jlimit (0, 2, faderLayer.load());
        for (auto& ch : channels)
        {
            ch.muteButton.setToggleState (ch.busMutedAt (layer),
                                          juce::dontSendNotification);
            ch.muteButton.setColour (juce::TextButton::buttonOnColourId, ui::red);
            ch.muteButton.setTooltip (juce::String::fromUTF8 (
                    "ミュート（Mキー）: 選択中レイヤー「")
                + faderLayerNames[(size_t) layer]
                + juce::String::fromUTF8 (
                    "」だけを止めます。他のレイヤー（耳/配/VC）はそのままです。"
                    "レイヤーを切り替えるとM表示もそのレイヤーの状態に変わります。"));
        }
    }
    // メニュー表示用: どのレイヤーがM中か（例［M中:耳/配］）(v0.64.6)
    juce::String busMutedLabel (ChannelStrip& ch)
    {
        juce::StringArray who;
        for (int i = 0; i < 3; ++i)
            if (ch.busMutedAt (i)) who.add (faderLayerNames[(size_t) i]);
        return who.isEmpty() ? juce::String()
            : juce::String::fromUTF8 ("［M中:") + who.joinIntoString ("/") + "］";
    }
    void refreshFaderLayer()
    {
        const int layer = juce::jlimit (0, 2, faderLayer.load());
        static const char* names[3] = {
            "耳への返し", "デバイス音量（配信）", "VC送り（通話）" };
        static const char* statusTail[3] = {
            "（トークバック＝自分の耳への返し）",
            "（デバイス音量＝配信への送り）",
            "（VC送り＝通話への送り）" };
        const auto status = juce::String::fromUTF8 ("調整中: ")
            + faderLayerNames[(size_t) layer]
            + juce::String::fromUTF8 (statusTail[layer]);
        for (int i = 0; i < 3; ++i)
        {
            auto& b = faderLayerButtons[(size_t) i];
            b.setButtonText (faderLayerNames[(size_t) i]); // 自分で付けた名前(v0.58.1)
            b.setColour (juce::TextButton::buttonOnColourId,
                         ui::layerColour (i).darker (0.25f));
            b.setColour (juce::TextButton::textColourOffId, ui::layerColour (i));
            b.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            b.setToggleState (i == layer, juce::dontSendNotification);
        }
        for (auto& ch : channels)
        {
            ch.streamLabel.setText (juce::String::fromUTF8 (names[layer]),
                                    juce::dontSendNotification);
            ch.streamLabel.setColour (juce::Label::textColourId,
                                      ui::layerColour (layer)); // v0.38
            ch.streamSlider.setValue (layerGain (ch, layer),
                                      juce::dontSendNotification);
            // ストリップ内だけダブルクリックリセット無し(v0.60)
            ch.streamSlider.setDoubleClickReturnValue (false, 1.0);
            ch.streamSlider.setTooltip (status
                + juce::String::fromUTF8 ("。左のレイヤーボタンで切替（右クリックで名前変更）、各バスの値は保存されます。ダブルクリックでは戻りません。"));
        }
        refreshMuteButtons(); // M表示も選択中レイヤーへ追随(v0.64.6)
        repaint();
    }
    void setFaderLayer (int layer)
    {
        faderLayer.store (juce::jlimit (0, 2, layer));
        refreshFaderLayer();
        refreshMonitorTabs(); // v0.53 スペアナ対象表示
    }
    // レイヤー名の変更(v0.58.1 たみ指定): 耳/配/VCの名前は自分で
    // 決められる。右クリック→名前を変更／既定に戻す。保存は自動保存と
    // プロファイルの両方(createStateXmlのlayerName0〜2)。
    static juce::String defaultLayerName (int layer)
    {
        static const char* names[3] = { "耳", "配", "VC" };
        return juce::String::fromUTF8 (names[juce::jlimit (0, 2, layer)]);
    }
    void applyLayerName (int layer, const juce::String& raw)
    {
        if (layer < 0 || layer > 2) return;
        auto name = raw.trim();
        if (name.isEmpty()) name = defaultLayerName (layer); // 空は既定に戻す
        if (name.length() > 8) name = name.substring (0, 8); // レール幅の上限
        faderLayerNames[(size_t) layer] = name;
        refreshFaderLayer();
        refreshMonitorTabs(); // スペアナ対象表示も追随
        saveAutosaveNow();
    }
    void showLayerNameMenu (int layer, juce::Point<int> screenPos)
    {
        juce::PopupMenu menu;
        menu.addSectionHeader (juce::String::fromUTF8 ("レイヤー名: ")
                               + faderLayerNames[(size_t) layer]);
        menu.addItem (1, juce::String::fromUTF8 ("名前を変更"));
        menu.addItem (2, juce::String::fromUTF8 ("既定に戻す（")
                             + defaultLayerName (layer) + ")");
        menu.showMenuAsync (juce::PopupMenu::Options()
                                .withTargetScreenArea ({ screenPos.x, screenPos.y, 1, 1 }),
                            [this, layer] (int result)
                            {
                                if (result == 1) renameLayer (layer);
                                else if (result == 2)
                                    applyLayerName (layer, defaultLayerName (layer));
                            });
    }
    void renameLayer (int layer)
    {
        auto* alert = new juce::AlertWindow (
            juce::String::fromUTF8 ("レイヤー名を変更"),
            juce::String::fromUTF8 ("左レールのボタンに表示する名前です（8文字まで。長い名前は文字が小さくなります）。\n空にすると既定の名前に戻ります。"),
            juce::AlertWindow::NoIcon);
        alert->addTextEditor ("layerName", faderLayerNames[(size_t) layer],
                              juce::String::fromUTF8 ("名前"));
        alert->addButton (juce::String::fromUTF8 ("変更"), 1,
                          juce::KeyPress (juce::KeyPress::returnKey));
        alert->addButton (juce::String::fromUTF8 ("キャンセル"), 0,
                          juce::KeyPress (juce::KeyPress::escapeKey));
        alert->enterModalState (true,
            juce::ModalCallbackFunction::create (
                [this, alert, layer] (int result)
                {
                    const auto text = alert->getTextEditorContents ("layerName");
                    delete alert;
                    if (result == 1) applyLayerName (layer, text);
                }), false);
        if (auto* editor = alert->getTextEditor ("layerName"))
        {
            editor->setSelectAllWhenFocused (true);
            editor->grabKeyboardFocus();
        }
    }

    // 窓タイトル用バージョン表記(v0.38.1: 全窓で揃える)
    static juce::String versionSuffix()
    { return " v" + juce::JUCEApplication::getInstance()->getApplicationVersion(); }

    // ===== モニター画面/ドック(v0.52) =====
    void refreshMonitorTabs()
    {
        for (int i = 0; i < 3; ++i)
            monitorTabButtons[(size_t) i].setToggleState (i == monitorMode,
                                                          juce::dontSendNotification);
        monitorMinButton.setKind (monitorMinimised
            ? IconButton::Kind::plus : IconButton::Kind::minus);
        const int c = juce::jlimit (0, channelCount() - 1, fxChannel);
        juce::String title;
        if (monitorMode == 0) // スペアナ: レイヤー全体 / SOLO中はそのchのみ(v0.53)
        {
            juce::StringArray soloWho;
            for (int i = 0; i < channelCount(); ++i)
                if (channels[(size_t) i].solo.load())
                    soloWho.add ("ch" + juce::String (i + 1));
            if (! soloWho.isEmpty())
                title = juce::String::fromUTF8 ("対象: SOLO ")
                      + soloWho.joinIntoString ("+");
            else
            {
                title = juce::String::fromUTF8 ("対象: ")
                      + faderLayerNames[(size_t) juce::jlimit (0, 2, faderLayer.load())]
                      + juce::String::fromUTF8 ("全体");
            }
        }
        else if (monitorMode == 1)
            title = juce::String::fromUTF8 ("対象: ")
                  + channels[(size_t) c].nameEditor.getText()
                  + " (ch" + juce::String (c + 1) + ")";
        monitorTitleLabel.setText (title, juce::dontSendNotification);
    }
    // FX一覧の部品は1組しかないため、モニターFXタブとFX+窓で
    // 付け替える。付け替え時は必ず親を移してから配置し直す。
    void attachFxControlsToMonitor()
    {
        for (auto* comp : std::initializer_list<juce::Component*> {
                &scanButton, &categoryBox, &pluginBox, &addButton,
                &editorButton, &bypassButton, &upButton, &downButton,
                &removeButton, &statusLabel, &quickAddButton,
                &templateButton, &fxBusLabel, &fxBusBox, &fxDestLabel,
                &fxDestToggles[0], &fxDestToggles[1], &fxDestToggles[2],
                &earFxStatusLabel, &earFxFixButton, &chainList })
            addAndMakeVisible (comp);
        if (fxWindow != nullptr) fxWindow->setVisible (false);
    }
    void setMonitorMode (int mode)
    {
        monitorMode = juce::jlimit (0, 2, mode);
        monitorVisible = true;
        monitorMinimised = false; // タブを押したら中身を見せる
        if (monitorMode == 1) attachFxControlsToMonitor();
        refreshMonitorTabs();
        resized(); repaint();
    }
    // メニュー「設定」から基本設定へ飛ぶ(v0.52 プロファイル等の格納先)
    void openMonitorBasic() { setMonitorMode (2); }

    // ===== 色テーマ(v0.57 たみ指定) =====
    // 基調色と汎用アクセントだけ切り替え、ON/状態色は固定。
    // 開いている全窓(設定/FX/PAD/プラグイン窓含む)へ即時反映する。
    void setUiTheme (int idx)
    {
        uiTheme = ui::clampTheme (idx);
        ui::applyTheme (uiTheme);
        if (auto* lf = dynamic_cast<MixerLookAndFeel*> (&getLookAndFeel()))
            lf->refreshThemeColours();
        // 部品へ直接貼った色の貼り直し(汎用アクセント分)
        monitorTitleLabel.setColour (juce::Label::textColourId, ui::accent);
        busGuideLabel.setColour (juce::Label::textColourId, ui::accent);
        refreshFaderLayer(); // レイヤー色表示は状態色のまま貼り直す
        // 全トップレベル窓を再帰的に塗り直す。窓背景とタブ背景は
        // 生成時に色を保持しているため、ここで明示的に更新する。
        std::function<void (juce::Component*)> refreshTree =
            [&refreshTree] (juce::Component* c)
        {
            if (c == nullptr) return;
            if (auto* w = dynamic_cast<juce::DocumentWindow*> (c))
                w->setBackgroundColour (ui::bg);
            if (auto* tabs = dynamic_cast<juce::TabbedComponent*> (c))
                for (int i = 0; i < tabs->getNumTabs(); ++i)
                    tabs->setTabBackgroundColour (i, ui::panel);
            for (auto* child : c->getChildren())
                refreshTree (child);
            c->repaint();
        };
        refreshTree (this);
        auto& desktop = juce::Desktop::getInstance();
        for (int i = 0; i < desktop.getNumComponents(); ++i)
        {
            auto* top = desktop.getComponent (i);
            if (top != nullptr && top != getTopLevelComponent())
            {
                top->sendLookAndFeelChange();
                refreshTree (top);
            }
        }
        sendLookAndFeelChange();
        repaint();
    }

    // ===== メニューバー(v0.35、v0.52でウィンドウ側へ) =====
    juce::StringArray getMenuBarNames() override
    {
        return { juce::String::fromUTF8 ("設定"),
                 juce::String::fromUTF8 ("表示"),
                 juce::String::fromUTF8 ("プラグイン"),
                 juce::String::fromUTF8 ("ヘルプ") };
    }
    juce::PopupMenu getMenuForIndex (int index, const juce::String&) override
    {
        juce::PopupMenu menu;
        if (index == 0)
        {
            menu.addItem (1, juce::String::fromUTF8 ("設定（デバイス・遅延・出力分け）"));
            menu.addSeparator();
            // プロファイル/ダッキング/音声同期はメニュー格納(v0.52)。
            // 実体はモニター「基本設定」タブにあり、ここから開く。
            menu.addItem (20, juce::String::fromUTF8 ("プロファイル（基本設定を開く）"));
            menu.addItem (21, juce::String::fromUTF8 ("ダッキング（基本設定を開く）"));
            menu.addItem (22, juce::String::fromUTF8 ("音声同期（基本設定を開く）"));
            menu.addSeparator();
            // ホットキー割り当て(v0.36): 選択中チャンネルへの操作キー
            menu.addItem (11, juce::String::fromUTF8 ("M（ミュート）のキーを割り当て: 現在 ")
                                   + muteHotkey);
            menu.addItem (12, juce::String::fromUTF8 ("SOLOのキーを割り当て: 現在 ")
                                   + soloHotkey);
            menu.addItem (13, juce::String::fromUTF8 ("DIRECTのキーを割り当て: 現在 ")
                                   + directHotkey);
            // v0.37: 全体ホットキー(既定OFF)/スマホPAD/設定ファイル
            menu.addItem (14, juce::String::fromUTF8 ("全体ホットキー（ゲーム中でも効く）⚠誤作動注意"),
                          true, globalHotkeys);
            menu.addSeparator();
            menu.addItem (17, juce::String::fromUTF8 ("スマホPAD操作（同一Wi-Fi・トークン付きURL）"),
                          true, remoteRunning.load());
            // QR窓を閉じても、止めずに再表示できる(v0.38.1。以前は
            // 止めて開始し直すしかなく、トークンが変わって再読取が必要だった)
            menu.addItem (18, juce::String::fromUTF8 ("スマホPADのQR/URLを表示"),
                          remoteRunning.load());
            menu.addSeparator();
            menu.addItem (19, juce::String::fromUTF8 ("音声ファイル再生（プレイリスト）"));
            menu.addSeparator();
            menu.addItem (15, juce::String::fromUTF8 ("設定をファイルへ書き出す（別PCへ持ち運び）"));
            menu.addItem (16, juce::String::fromUTF8 ("設定ファイルを読み込む"));
        }
        else if (index == 1)
        {
            // ドック表示のチェック(v0.52): ×で消したエリアはここで戻す
            menu.addItem (23, juce::String::fromUTF8 ("モニター画面"),
                          true, monitorVisible);
            menu.addItem (24, juce::String::fromUTF8 ("モニターを最小化"),
                          monitorVisible, monitorMinimised);
            menu.addItem (25, juce::String::fromUTF8 ("モニターを上（チャンネルの上）"),
                          true, ! monitorBelowChannels);
            menu.addItem (26, juce::String::fromUTF8 ("モニターを下（チャンネルの下）"),
                          true, monitorBelowChannels);
            menu.addSeparator();
            menu.addItem (27, juce::String::fromUTF8 ("クイックボタン"),
                          true, quickVisible);
            menu.addItem (29, juce::String::fromUTF8 ("クイックボタンを左"),
                          true, quickOnLeft);
            menu.addItem (30, juce::String::fromUTF8 ("クイックボタンを右"),
                          true, ! quickOnLeft);
            menu.addSeparator();
            menu.addItem (28, juce::String::fromUTF8 ("メニューバーに遅延表示（全体／ズレ）"),
                          true, deviceInfoVisible);
            {   // 色テーマ(v0.57): ON/状態の色分けは全テーマ共通
                juce::PopupMenu themeMenu;
                for (int i = 0; i < ui::themeCount; ++i)
                    themeMenu.addItem (31 + i,
                        juce::String::fromUTF8 (ui::themeNames[i]),
                        true, uiTheme == i);
                menu.addSubMenu (juce::String::fromUTF8 ("色テーマ"), themeMenu);
            }
            menu.addSeparator();
            {   // チャンネル表示(v0.64.2): 非表示にしたchはここから戻す
                juce::PopupMenu stripMenu;
                for (int c = 0; c < channelCount(); ++c)
                {
                    auto& ch = channels[(size_t) c];
                    juce::PopupMenu chMenu;
                    chMenu.addItem (100 + c * 3 + 0,
                                    juce::String::fromUTF8 ("通常表示"),
                                    true, ch.stripDisplay == 0);
                    chMenu.addItem (100 + c * 3 + 1,
                                    juce::String::fromUTF8 ("最小化（細くする）"),
                                    true, ch.stripDisplay == 1);
                    chMenu.addItem (100 + c * 3 + 2,
                                    juce::String::fromUTF8 ("非表示"),
                                    true, ch.stripDisplay == 2);
                    const auto label = "ch" + juce::String (c + 1) + " "
                        + (ch.nameEditor.getText().isNotEmpty()
                               ? ch.nameEditor.getText()
                               : juce::String::fromUTF8 ("（名前なし）"))
                        + (ch.stripDisplay == 1
                               ? juce::String::fromUTF8 ("［最小化中］")
                               : ch.stripDisplay == 2
                               ? juce::String::fromUTF8 ("［非表示中］")
                               : juce::String())
                        + (ch.solo.load() ? juce::String::fromUTF8 ("［SOLO中］")
                                          : juce::String())
                        + busMutedLabel (ch); // どのレイヤーがM中か(v0.64.6)
                    stripMenu.addSubMenu (label, chMenu);
                }
                stripMenu.addSeparator();
                stripMenu.addItem (200,
                    juce::String::fromUTF8 ("すべて通常表示に戻す"));
                menu.addSubMenu (juce::String::fromUTF8 ("チャンネル表示（右クリックでも可）"),
                                 stripMenu);
            }
            menu.addItem (2, verticalLayout ? juce::String::fromUTF8 ("横表示にする")
                                            : juce::String::fromUTF8 ("縦表示にする"));
            menu.addItem (3, juce::String::fromUTF8 ("PAD窓を開く"));
            menu.addItem (19, juce::String::fromUTF8 ("プレイリスト"),
                          true, playlistDrawerShown);
        }
        else if (index == 2)
            menu.addItem (4, scanRunning.load()
                ? juce::String::fromUTF8 ("プラグイン再スキャンを中止")
                : juce::String::fromUTF8 ("プラグイン再スキャン"));
        else
            menu.addItem (5, juce::String::fromUTF8 ("使い方"));
        return menu;
    }
    void menuItemSelected (int id, int) override
    {
        if (id == 1) openMainSettings();
        else if (id == 2)
        {
            verticalLayout = ! verticalLayout;
            layoutButton.setToggleState (verticalLayout, juce::dontSendNotification);
            layoutButton.setButtonText (verticalLayout
                ? juce::String::fromUTF8 ("縦表示（クリックで横）")
                : juce::String::fromUTF8 ("横表示（クリックで縦）"));
            refreshChannelVisibility(); resized();
            // 向きが変わったら先頭へ(v0.38.1。メニュー経由で位置が残り、
            // 中身の外を指してストリップが空白になるのを防ぐ)
            stripsViewport.setViewPosition (0, 0);
            repaint();
        }
        else if (id == 3) openPadWindow();
        else if (id == 4) scanPlugins();
        else if (id == 5) openTutorial();
        else if (id >= 11 && id <= 13) beginHotkeyCapture (id - 11); // 0=M 1=SOLO 2=DIRECT
        else if (id == 14) setGlobalHotkeys (! globalHotkeys); // v0.37
        else if (id == 15) exportSettingsFile();
        else if (id == 16) importSettingsFile();
        else if (id == 17) { if (remoteRunning.load()) stopRemotePad(); else startRemotePad(); }
        else if (id == 18) { if (remoteRunning.load()) openRemotePadWindow (remoteUrlText); }
        else if (id == 19) openPlaylistWindow(); // v0.39
        else if (id >= 20 && id <= 22) openMonitorBasic(); // v0.52
        else if (id == 23)
        { monitorVisible = ! monitorVisible; resized(); repaint(); }
        else if (id == 24)
        { monitorMinimised = ! monitorMinimised; refreshMonitorTabs(); resized(); repaint(); }
        else if (id == 25) { monitorBelowChannels = false; resized(); repaint(); }
        else if (id == 26) { monitorBelowChannels = true; resized(); repaint(); }
        else if (id == 27) { quickVisible = ! quickVisible; resized(); repaint(); }
        else if (id == 28) { deviceInfoVisible = ! deviceInfoVisible; resized(); repaint(); }
        else if (id == 29) { quickOnLeft = true; quickVisible = true; resized(); repaint(); }
        else if (id == 30) { quickOnLeft = false; quickVisible = true; resized(); repaint(); }
        else if (id >= 31 && id < 31 + ui::themeCount) // 色テーマ(v0.57)
        { setUiTheme (id - 31); saveAutosaveNow(); }
        else if (id >= 100 && id < 100 + maxChannels * 3) // チャンネル表示(v0.64.2)
            setStripDisplay ((id - 100) / 3, (id - 100) % 3);
        else if (id == 200) // すべて通常表示に戻す(v0.64.2)
        {
            bool changed = false;
            for (int c = 0; c < channelCount(); ++c)
                if (channels[(size_t) c].stripDisplay != 0)
                { channels[(size_t) c].stripDisplay = 0; changed = true; }
            if (changed)
            {
                refreshChannelVisibility(); resized();
                stripsContent.repaint(); repaint();
                soloStatusLabel.setColour (juce::Label::textColourId, ui::muted);
                soloStatusLabel.setText (
                    juce::String::fromUTF8 ("すべてのチャンネルを通常表示に戻しました"),
                    juce::dontSendNotification);
                saveAutosaveNow();
            }
        }
    }

    // ===== 初回チュートリアル(v0.34) =====
    void openTutorial()
    {
        if (tutorialWindow != nullptr)
        {
            tutorialWindow->setVisible (true);
            tutorialWindow->toFront (true);
            return;
        }
        struct Content : public juce::Component
        {
            MainComponent& owner;
            juce::TextEditor text;
            juce::TextButton closeButton { juce::String::fromUTF8 ("閉じる") };
            explicit Content (MainComponent& o) : owner (o)
            {
                text.setMultiLine (true);
                text.setReadOnly (true);
                text.setScrollbarsShown (true);
                text.setFont (ui::fontNote()); // v0.45 説明文は大きく
                text.setLineSpacing (1.15f); // v0.46 縦長に見えるため詰める
                text.setIndents (16, 14);
                text.setText (juce::String::fromUTF8 (
                    "TVVSM（Tami Voice VST Stream Mixer）\n同じ処理済みの声を、ゲームにも配信にも届けるミキサーです。\n\n"
                    "1) デバイスを選ぶ\n"
                    "「設定」→「設定（デバイス・遅延・出力分け）」→「デバイス」タブ。\n"
                    "一番上の「入力・出力を別々に選ぶ」で、入力デバイスと出力デバイス、"
                    "使うActive channels（L/R）をそれぞれ"
                    "別々のドロップダウンで選べます（種類もASIO／Windows Audioを別々に可）。\n"
                    "最速はASIO同一デバイス（推奨ボタンあり）。ASIOでなくてもWindows Audioで使えます。\n\n"
                    "2) 声を聞く\n"
                    "設定のトークバックで耳へ返ります。\n"
                    "DIRECTは耳だけ素の声、配信は処理済みのまま。\n\n"
                    "モニター画面（上部）\n"
                    "タブでスペアナ／FX／基本設定を切替。プロファイル・"
                    "ダッキング・音声同期は基本設定の中（設定メニューからも開けます）。\n"
                    "見出しを掴むと移動、-で最小化、✕で消して表示メニューで戻せます。\n\n"
                    "3) FXを追加する\n"
                    "「FX+」から標準FXや自分のVST3を追加。\n"
                    "まず「標準: ゲイン」で練習がおすすめ。\n"
                    "標準EQはゲーム別プリセットを保存して切り替えられます（EQ窓下部）。\n"
                    "「声用テンプレート」で一式まとめても入れられます。\n\n"
                    "4) クイックボタン／PAD\n"
                    "FXを表のボタンやPADに出してON/OFF。\n"
                    "右クリックでホットキーも割り当てられます。\n\n"
                    "5) 出力分け（耳／配信／VC）\n"
                    "左の「耳」「配」「VC」でフェーダーとミュート（M）の対象が切り替わります。\n"
                    "Mは選択中レイヤーだけ止まります（他はそのまま出ます）。\n"
                    "設定「出力分け」で、配信は「配信バスをOBSへ送る」、\n"
                    "VCは「VCバスをAPOへ送る」をONにすると仮想ケーブルなしで届きます。\n"
                    "初回は同タブ下部でOBSプラグインとAPOの導入が必要です。\n"
                    "ゲーム音をEQして耳へ返す時は、同タブの「再生APO吸収」も導入してください"
                    "（導入しないと元音と二重に聞こえます。アプリ音声取り込みでも元音は消せません。"
                    "配信だけEQなら二重になりません）。\n\n"
                    "6) 音声ファイル再生\n"
                    "設定でaudio typeを「音声ファイル」にすると曲を流せます。\n"
                    "曲の追加はPC側、再生操作はスマホPADからも可。\n\n"
                    "触らないチャンネルはストリップを右クリックで最小化/非表示にできます\n"
                    "（音はそのまま。戻すのは右クリックかメニュー「表示」→「チャンネル表示」）。\n\n"
                    "困ったら: バチバチ音はバッファを1段大きく。\n"
                    "遅延が赤い時は設定の遅延内訳に対処が出ます。"),
                    false);
                addAndMakeVisible (text);
                closeButton.onClick = [this]
                {
                    owner.tutorialSeen = true;
                    owner.saveAutosaveNow();
                    if (auto* w = findParentComponentOfClass<juce::DocumentWindow>())
                        w->setVisible (false);
                };
                addAndMakeVisible (closeButton);
                setSize (720, 700); // v0.35 大きい文字でも収まる窓
            }
            void resized() override
            {
                auto area = getLocalBounds().reduced (14);
                closeButton.setBounds (area.removeFromBottom (48).removeFromRight (160));
                area.removeFromBottom (8);
                text.setBounds (area);
            }
        };
        struct Window : public juce::DocumentWindow
        {
            explicit Window (MainComponent& o)
                : DocumentWindow (juce::String::fromUTF8 ("使い方（チュートリアル）") + MainComponent::versionSuffix(),
                                  ui::bg, DocumentWindow::closeButton)
            {
                setUsingNativeTitleBar (true);
                setContentOwned (new Content (o), true);
                setResizable (true, false); // v0.35
                centreWithSize (getWidth(), getHeight());
                setVisible (true);
            }
            void closeButtonPressed() override
            {
                // ×で閉じても次回から出さない（使い方ボタンで再表示できる）
                if (auto* c = dynamic_cast<Content*> (getContentComponent()))
                {
                    c->owner.tutorialSeen = true;
                    c->owner.saveAutosaveNow();
                }
                setVisible (false);
            }
        };
        tutorialWindow = std::make_unique<Window> (*this);
    }

    // 設定窓(v0.27): audio type/入力デバイス/配信へ/トークバック/PANを集約。
    // 部品そのものを移すので表側スライダーとの二重管理・同期ずれが無い。
    void openChannelSettings (int c)
    {
        selectChannel (c);
        auto& win = settingsWindows[(size_t) c];
        if (win != nullptr)
        {
            win->setName (juce::String()
                          + channels[(size_t) c].nameEditor.getText()
                          + juce::String::fromUTF8 (" 設定") + versionSuffix());
            win->setVisible (true);
            win->toFront (true);
            return;
        }
        struct SettingsContent : public juce::Component
        {
            MainComponent& owner;
            int channel;
            juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
            juce::TextEditor note; // 説明文が全文見えるようスクロール可能に(v0.34)
            struct Page : public juce::Component
            {
                MainComponent& owner; int channel; int mode;
                juce::TextEditor* notePtr;
                Page (MainComponent& o, int c, int m, juce::TextEditor* n)
                    : owner (o), channel (c), mode (m), notePtr (n) {}
                void resized() override
                {
                    auto& ch = owner.channels[(size_t) channel];
                    auto area = getLocalBounds().reduced (16);
                    auto row = [&area] (juce::Label& lb, juce::Component& comp,
                                        int labelW = 170)
                    {
                        auto r = area.removeFromTop (52);
                        lb.setBounds (r.removeFromLeft (labelW));
                        comp.setBounds (r.reduced (0, 4));
                        area.removeFromTop (6);
                    };
                    if (mode == 0) // 入力
                    {
                        row (ch.typeLabel, ch.typeBox);
                        auto r = area.removeFromTop (52);
                        ch.deviceLabel.setBounds (r.removeFromLeft (170));
                        ch.deviceRefreshButton.setBounds (r.removeFromRight (84).reduced (0, 4));
                        ch.deviceBox.setBounds (r.reduced (0, 4));
                        area.removeFromTop (6);
                        row (ch.inputLabel, ch.inputBox); // 入力選択も設定の中(v0.41)
                        row (ch.inGainLabel, ch.inGainSlider);
                    }
                    else if (mode == 1) // 耳・送り
                    {
                        row (ch.talkbackLabel, ch.talkbackSlider);
                        row (ch.talkbackTapLabel, ch.talkbackTapBox, 210);
                        row (ch.vcLabel, ch.vcSlider);
                        row (ch.panLabel, ch.panSlider);
                    }
                    else if (mode == 2) // 同期
                    {
                        row (ch.syncTrimLabel, ch.syncTrimSlider);
                        auto r = area.removeFromTop (52);
                        ch.syncNowButton.setBounds (r.removeFromLeft (180).reduced (0, 4));
                        ch.syncInfoLabel.setBounds (r);
                    }
                    else if (notePtr != nullptr)
                        notePtr->setBounds (area);
                }
            };
            SettingsContent (MainComponent& o, int c) : owner (o), channel (c)
            {
                auto& ch = owner.channels[(size_t) c];
                auto* inputPage = new Page (o, c, 0, nullptr);
                auto* sendPage  = new Page (o, c, 1, nullptr);
                auto* syncPage  = new Page (o, c, 2, nullptr);
                auto* notePage  = new Page (o, c, 3, &note);
                for (auto* comp : std::initializer_list<juce::Component*> {
                        &ch.typeLabel, &ch.typeBox, &ch.deviceLabel, &ch.deviceBox,
                        &ch.deviceRefreshButton, &ch.inputLabel, &ch.inputBox,
                        &ch.inGainLabel, &ch.inGainSlider })
                    inputPage->addAndMakeVisible (comp);
                for (auto* comp : std::initializer_list<juce::Component*> {
                        &ch.talkbackLabel, &ch.talkbackSlider, &ch.panLabel, &ch.panSlider,
                        &ch.vcLabel, &ch.vcSlider,
                        &ch.talkbackTapLabel, &ch.talkbackTapBox })
                    sendPage->addAndMakeVisible (comp);
                for (auto* comp : std::initializer_list<juce::Component*> {
                        &ch.syncTrimLabel, &ch.syncTrimSlider,
                        &ch.syncNowButton, &ch.syncInfoLabel })
                    syncPage->addAndMakeVisible (comp);
                note.setMultiLine (true);
                note.setReadOnly (true);
                note.setScrollbarsShown (true);
                note.setFont (ui::fontNote()); // v0.45 説明文は大きく
                note.setLineSpacing (1.15f); // v0.46 縦長に見えるため詰める
                note.setIndents (16, 14);
                note.setColour (juce::TextEditor::backgroundColourId, ui::inset);
                note.setColour (juce::TextEditor::textColourId, ui::text);
                note.setText (juce::String::fromUTF8 (
                    "【入力】\n"
                    "・audio typeで入力の種類を選ぶ\n"
                    "・アプリ音声は再生中のアプリだけ出る（出なければ「更新」）\n"
                    "・APO吸収（再生デバイス）=未使用デバイスへ向けたゲーム音の受け口\n"
                    "・ゲーム音EQを耳へ返す時はAPO吸収を導入しないと元音と二重に聞こえる"
                    "（アプリ音声でも元音は消せない）。配信だけEQなら二重にならない\n"
                    "・音声ファイルを選ぶと曲をこのchへ流せる\n"
                    "・入力ゲイン=FX前の増幅、PAN=左右\n\n"
                    "【耳・送り】\n"
                    "・トークバック=耳への返し（0で無音）\n"
                    "・デバイス音量=配信への量（表フェーダーのレイヤーを配信にした時）\n"
                    "・VC送り=VCバスへの量\n"
                    "・取り出し=耳の返しをFX前／FX後／空間系のみから選ぶ\n"
                    "・DIRECT（バイパス図）=耳は素の声、配信／VCは処理済み。耳の音量は初期状態では耳フェーダーの量のまま（基本設定で押した時に1.00へもできる）\n\n"
                    "【同期】\n"
                    "・同期微調整=主軸とのずれをmsで手直し"),
                    false);
                notePage->addAndMakeVisible (note);
                tabs.setTabBarDepth (44); // v0.35 大きいタブ
                tabs.addTab (juce::String::fromUTF8 ("入力"), ui::panel, inputPage, true);
                tabs.addTab (juce::String::fromUTF8 ("耳・送り"), ui::panel, sendPage, true);
                tabs.addTab (juce::String::fromUTF8 ("同期"), ui::panel, syncPage, true);
                tabs.addTab (juce::String::fromUTF8 ("説明"), ui::panel, notePage, true);
                addAndMakeVisible (tabs);
                setWantsKeyboardFocus (true); // 設定窓でもホットキー(v0.36.1)
                addKeyListener (&owner);
                setSize (720, 580); // v0.37 説明タブが読める大きさに
            }
            void resized() override { tabs.setBounds (getLocalBounds()); }
        };
        struct SettingsWindow : public juce::DocumentWindow
        {
            SettingsWindow (MainComponent& o, int c)
                : DocumentWindow (juce::String()
                                      + o.channels[(size_t) c].nameEditor.getText()
                                      + juce::String::fromUTF8 (" 設定") + MainComponent::versionSuffix(),
                                  ui::bg, DocumentWindow::closeButton)
            {
                setUsingNativeTitleBar (true);
                setContentOwned (new SettingsContent (o, c), true);
                setResizable (true, false); // v0.35
                centreWithSize (getWidth(), getHeight());
                setVisible (true);
            }
            void closeButtonPressed() override { setVisible (false); }
        };
        win = std::make_unique<SettingsWindow> (*this, c);
    }


    // ===== APO自動導入(v0.62) =====
    // 状態表示とボタンの有効/無効を導入記録に合わせる。導入/復元は
    // 管理者確認と待ちがあるため別スレッドで実行し、結果だけ戻す。
    // OBSプラグイン導入(v0.63、配置先修正v0.63.1): ProgramData配下へ
    // 入れる。書けない環境では管理者確認で昇格するため、待ちでUIを
    // 固めないよう別スレッドで実行する。反映はOBS再起動後。
    void refreshObsInstallUi()
    {
        const auto st = obsInstall::queryState();
        juce::String status;
        juce::Colour colour = ui::text;
        if (! st.supported)
            status = juce::String::fromUTF8 ("状態: OBSプラグイン導入はWindowsでのみ使えます。");
        else if (st.installed && st.updateAvailable)
        {
            status = juce::String::fromUTF8 (
                "状態: 導入済み（新しい版があります）。「OBSプラグインを導入」で更新できます。\n")
                + juce::String::fromUTF8 (st.path.c_str());
            colour = ui::yellow;
        }
        else if (st.installed)
        {
            status = juce::String::fromUTF8 (
                "状態: 導入済み。OBSでソース追加から「TVVSM 配信バス」を選んでください。\n")
                + juce::String::fromUTF8 (st.path.c_str());
            colour = ui::green;
        }
        else
            status = juce::String::fromUTF8 (
                "状態: 未導入。「OBSプラグインを導入」を押してください。\n")
                + juce::String::fromUTF8 (st.path.c_str());
        obsInstallStatusLabel.setText (status, juce::dontSendNotification);
        obsInstallStatusLabel.setColour (juce::Label::textColourId, colour);
        obsInstallButton.setEnabled (st.supported && ! obsInstallBusy);
        obsRemoveButton.setEnabled (st.supported && st.installed
                                    && ! obsInstallBusy);
        obsInstallRefreshButton.setEnabled (! obsInstallBusy);
    }
    void doObsInstall() { runObsOperation (true); }
    void doObsRemove() { runObsOperation (false); }
    void runObsOperation (bool install)
    {
        if (obsInstallBusy) return;
        obsInstallBusy = true;
        obsInstallButton.setEnabled (false);
        obsRemoveButton.setEnabled (false);
        obsInstallRefreshButton.setEnabled (false);
        obsInstallStatusLabel.setText (
            juce::String::fromUTF8 (
                "処理中…（管理者確認が出たら許可してください）"),
            juce::dontSendNotification);
        obsInstallStatusLabel.setColour (juce::Label::textColourId,
                                         ui::text);
        auto alive = apoInstallAlive; // 破棄後の通知防止(APOと共用)
        std::thread ([this, alive, install]
        {
            const auto result = install ? obsInstall::install()
                                        : obsInstall::remove();
            if (! alive->load()) return;
            juce::MessageManager::callAsync (
                [this, alive, result]
                {
                    if (! alive->load()) return;
                    obsInstallBusy = false;
                    refreshObsInstallUi();
                    obsInstallStatusLabel.setText (
                        juce::String::fromUTF8 (result.message.c_str()),
                        juce::dontSendNotification);
                    obsInstallStatusLabel.setColour (
                        juce::Label::textColourId,
                        result.ok ? ui::green : ui::yellow);
                });
        }).detach();
    }

    void refreshApoInstallUi()
    {
        if (apoInstallBusy) return;
        const auto st = apoInstall::queryState();
        apoInstallStateCache = st;
        const int prevId = apoMicBox.getSelectedId();
        const std::wstring prevGuid =
            prevId >= 1 && prevId <= (int) apoMicGuids.size()
                ? apoMicGuids[(size_t) prevId - 1] : std::wstring();
        apoMicBox.clear (juce::dontSendNotification);
        apoMicGuids.clear();
        int selectId = 0, firstActiveId = 0;
        for (size_t i = 0; i < st.endpoints.size(); ++i)
        {
            const auto& ep = st.endpoints[i];
            const char* stateText = ep.state == 1 ? "［有効］"
                                  : ep.state == 2 ? "［無効］"
                                  : ep.state == 4 ? "［接続なし］"
                                  : ep.state == 8 ? "［抜かれている］"
                                                  : "［不明］";
            apoMicBox.addItem (juce::String::fromUTF8 (ep.name.c_str())
                                   + juce::String::fromUTF8 (stateText),
                               (int) i + 1);
            apoMicGuids.push_back (ep.guid);
            if (firstActiveId == 0 && ep.state == 1)
                firstActiveId = (int) i + 1;
            if (! st.endpointGuid.empty()
                && ep.guid == st.endpointGuid)
                selectId = (int) i + 1;
            else if (selectId == 0 && ! prevGuid.empty()
                     && ep.guid == prevGuid)
                selectId = (int) i + 1;
        }
        if (selectId == 0) selectId = firstActiveId;
        if (selectId == 0 && ! st.endpoints.empty()) selectId = 1;
        if (selectId > 0)
            apoMicBox.setSelectedId (selectId, juce::dontSendNotification);

        juce::String status;
        juce::Colour colour = ui::text;
        bool canInstall = false, canUninstall = false, canSelectMic = false;
        if (! st.supported)
        {
            status = juce::String::fromUTF8 ("状態: APO導入はWindowsでのみ使えます。");
        }
        else if (st.incomplete)
        {
            status = juce::String::fromUTF8 (
                "状態: 導入記録が不完全です（自動では触りません）。\n"
                "記録は残してあります。この表示を報告してください。");
            colour = ui::yellow;
        }
        else if (st.installed)
        {
            status = juce::String::fromUTF8 ("状態: 導入済み — ")
                     + juce::String::fromUTF8 (st.endpointName.c_str())
                     + juce::String::fromUTF8 ("（")
                     + juce::String::fromUTF8 (st.slotName.c_str())
                     + juce::String::fromUTF8 ("）");
            if (st.slotRewritten)
            {
                status += juce::String::fromUTF8 (
                    "\n※スロットが書き換わっています。「元に戻す」で確認が出ます。");
                colour = ui::yellow;
            }
            else if (! st.slotMatches)
            {
                status += juce::String::fromUTF8 (
                    "\n※スロット実値が一致しません。再起動前か確認してください。");
                colour = ui::yellow;
            }
            else if (! st.dllExists)
            {
                status += juce::String::fromUTF8 (
                    "\nDLLが見つかりません。「元に戻す」→PC再起動→「APOを導入」で入れ直してください。");
                colour = ui::yellow;
            }
            else
            {
                status += juce::String::fromUTF8 (
                    "\nDLL: あり。入れ直しは「元に戻す」→PC再起動→「APOを導入」の順です。");
                colour = ui::green;
            }
            canUninstall = true;
        }
        else if (st.orphan)
        {
            status = juce::String::fromUTF8 (
                "状態: 記録なしでAPOが入っています（自動では触りません）。\n"
                "二重導入を避けるため「APOを導入」は止めています。");
            colour = ui::yellow;
        }
        else
        {
            status = juce::String::fromUTF8 ("状態: 未導入\n")
                     + juce::String::fromUTF8 (st.endpoints.empty()
                         ? "録音デバイスが見つかりません。"
                         : "対象マイクを選んで「APOを導入」を押してください（管理者確認が出ます）。");
            canInstall = selectId > 0;
            canSelectMic = selectId > 0;
        }
        apoInstallStatusLabel.setText (status, juce::dontSendNotification);
        apoInstallStatusLabel.setColour (juce::Label::textColourId, colour);
        apoInstallButton.setEnabled (canInstall);
        apoUninstallButton.setEnabled (canUninstall);
        apoMicBox.setEnabled (canSelectMic);
        apoInstallRefreshButton.setEnabled (true);
    }

    void confirmApoInstall()
    {
        if (apoInstallBusy) return;
        const int id = apoMicBox.getSelectedId();
        if (id < 1 || id > (int) apoMicGuids.size()) return;
        const std::wstring guid = apoMicGuids[(size_t) id - 1];
        auto* alert = new juce::AlertWindow (
            juce::String::fromUTF8 ("APOを導入"),
            juce::String::fromUTF8 ("「") + apoMicBox.getText()
                + juce::String::fromUTF8 (
                    "」にAPOを導入します。\n"
                    "・管理者確認（UAC）が出たら許可してください\n"
                    "・触る設定はバックアップされ「元に戻す」で戻せます\n"
                    "・未署名APOのため、Windowsの保護付きオーディオ"
                    "（DisableProtectedAudioDG）を無効化します"
                    "（「元に戻す」で戻ります）\n"
                    "・ゲインは1.000（素通し）にそろえます"
                    "（元の値はバックアップされます）\n"
                    "・既存のドライバAPOは上書きしません\n"
                    "・導入後はPC再起動が必要です\n\n続けますか？"),
            juce::AlertWindow::QuestionIcon);
        alert->addButton (juce::String::fromUTF8 ("導入する"), 1);
        alert->addButton (juce::String::fromUTF8 ("やめる"), 0);
        alert->enterModalState (true,
            juce::ModalCallbackFunction::create ([this, alert, guid] (int result)
            {
                delete alert;
                if (result == 1) runApoOperation (true, guid, false);
            }), false);
    }

    void confirmApoUninstall()
    {
        if (apoInstallBusy) return;
        auto* alert = new juce::AlertWindow (
            juce::String::fromUTF8 ("元に戻す"),
            juce::String::fromUTF8 ("「")
                + juce::String::fromUTF8 (apoInstallStateCache.endpointName.c_str())
                + juce::String::fromUTF8 (
                    "」のAPOを外し、導入前の設定に戻します。\n"
                    "・管理者確認（UAC）が出たら許可してください\n"
                    "・反映にはPC再起動が必要です\n\n続けますか？"),
            juce::AlertWindow::QuestionIcon);
        alert->addButton (juce::String::fromUTF8 ("元に戻す"), 1);
        alert->addButton (juce::String::fromUTF8 ("やめる"), 0);
        alert->enterModalState (true,
            juce::ModalCallbackFunction::create ([this, alert] (int result)
            {
                delete alert;
                if (result == 1) runApoOperation (false, std::wstring(), false);
            }), false);
    }

    void runApoOperation (bool install, std::wstring guid, bool force)
    {
        if (apoInstallBusy) return;
        apoInstallBusy = true;
        apoInstallButton.setEnabled (false);
        apoUninstallButton.setEnabled (false);
        apoInstallRefreshButton.setEnabled (false);
        apoMicBox.setEnabled (false);
        apoInstallStatusLabel.setText (
            juce::String::fromUTF8 ("処理中…（管理者確認が出たら許可してください）"),
            juce::dontSendNotification);
        apoInstallStatusLabel.setColour (juce::Label::textColourId, ui::text);
        auto alive = apoInstallAlive;
        std::thread ([this, alive, install, guid, force]
        {
            const auto result = install ? apoInstall::runInstall (guid, force)
                                        : apoInstall::runUninstall (force);
            if (! alive->load()) return;
            juce::MessageManager::callAsync (
                [this, alive, install, guid, result]
                {
                    if (! alive->load()) return;
                    finishApoOperation (install, guid, result);
                });
        }).detach();
    }

    void finishApoOperation (bool install, const std::wstring& guid,
                             const apoInstall::Result& result)
    {
        apoInstallBusy = false;
        refreshApoInstallUi();
        if (result.code == apoInstall::codeNeedsForce)
        {
            auto* alert = new juce::AlertWindow (
                juce::String::fromUTF8 (install ? "APO導入の確認" : "元に戻す確認"),
                juce::String::fromUTF8 (result.message.c_str())
                    + (apoInstall::isAdmin()
                           ? juce::String()
                           : juce::String::fromUTF8 ("\n（もう一度管理者確認が出ます）")),
                juce::AlertWindow::WarningIcon);
            alert->addButton (juce::String::fromUTF8 (
                                  install ? "それでも導入する" : "それでも元に戻す"), 1);
            alert->addButton (juce::String::fromUTF8 ("やめる"), 0);
            alert->enterModalState (true,
                juce::ModalCallbackFunction::create (
                    [this, alert, install, guid] (int chosen)
                    {
                        delete alert;
                        if (chosen == 1) runApoOperation (install, guid, true);
                    }), false);
            return;
        }
        juce::AlertWindow::showMessageBoxAsync (
            result.code == apoInstall::codeOk ? juce::AlertWindow::InfoIcon
                                              : juce::AlertWindow::WarningIcon,
            juce::String::fromUTF8 (install ? "APOを導入" : "元に戻す"),
            juce::String::fromUTF8 (result.message.c_str()));
    }


    // ===== 再生APO吸収の導入(v0.64.10) =====
    // マイクAPO導入と同じ流れ(状態表示/確認/別スレッド実行/force確認)。
    void refreshRenderApoInstallUi()
    {
        if (renderApoInstallBusy) return;
        const auto st = renderApoInstall::queryState();
        renderApoInstallStateCache = st;
        const int prevId = renderApoDeviceBox.getSelectedId();
        const std::wstring prevGuid =
            prevId >= 1 && prevId <= (int) renderApoDeviceGuids.size()
                ? renderApoDeviceGuids[(size_t) prevId - 1] : std::wstring();
        renderApoDeviceBox.clear (juce::dontSendNotification);
        renderApoDeviceGuids.clear();
        int selectId = 0, firstActiveId = 0;
        for (size_t i = 0; i < st.endpoints.size(); ++i)
        {
            const auto& ep = st.endpoints[i];
            const char* stateText = ep.state == 1 ? "［有効］"
                                  : ep.state == 2 ? "［無効］"
                                  : ep.state == 4 ? "［接続なし］"
                                  : ep.state == 8 ? "［抜かれている］"
                                                  : "［不明］";
            renderApoDeviceBox.addItem (juce::String::fromUTF8 (ep.name.c_str())
                                            + juce::String::fromUTF8 (stateText),
                                        (int) i + 1);
            renderApoDeviceGuids.push_back (ep.guid);
            if (firstActiveId == 0 && ep.state == 1)
                firstActiveId = (int) i + 1;
            if (! st.endpointGuid.empty() && ep.guid == st.endpointGuid)
                selectId = (int) i + 1;
            else if (selectId == 0 && ! prevGuid.empty() && ep.guid == prevGuid)
                selectId = (int) i + 1;
        }
        if (selectId == 0) selectId = firstActiveId;
        if (selectId == 0 && ! st.endpoints.empty()) selectId = 1;
        if (selectId > 0)
            renderApoDeviceBox.setSelectedId (selectId, juce::dontSendNotification);

        juce::String status;
        juce::Colour colour = ui::text;
        bool canInstall = false, canUninstall = false, canSelect = false;
        if (! st.supported)
        {
            status = juce::String::fromUTF8 ("状態: 再生APO導入はWindowsでのみ使えます。");
        }
        else if (st.incomplete)
        {
            status = juce::String::fromUTF8 (
                "状態: 導入記録が不完全です（自動では触りません）。\n"
                "記録は残してあります。この表示を報告してください。");
            colour = ui::yellow;
        }
        else if (st.installed)
        {
            status = juce::String::fromUTF8 ("状態: 導入済み — ")
                     + juce::String::fromUTF8 (st.endpointName.c_str())
                     + juce::String::fromUTF8 ("（")
                     + juce::String::fromUTF8 (st.slotName.c_str())
                     + juce::String::fromUTF8 ("）");
            if (st.slotRewritten)
            {
                status += juce::String::fromUTF8 (
                    "\n※スロットが書き換わっています。「元に戻す」で確認が出ます。");
                colour = ui::yellow;
            }
            else if (! st.slotMatches)
            {
                status += juce::String::fromUTF8 (
                    "\n※スロット実値が一致しません。再起動前か確認してください。");
                colour = ui::yellow;
            }
            else if (! st.dllExists)
            {
                status += juce::String::fromUTF8 (
                    "\nDLLが見つかりません。「元に戻す」→PC再起動→「再生APOを導入」で入れ直してください。");
                colour = ui::yellow;
            }
            else
            {
                status += juce::String::fromUTF8 (
                    "\nDLL: あり。ゲームの出力先をこのデバイスへ向け、ch入力で「APO吸収」を選んでください。");
                colour = ui::green;
            }
            canUninstall = true;
        }
        else if (st.orphan)
        {
            status = juce::String::fromUTF8 (
                "状態: 記録なしで再生APOが入っています（自動では触りません）。\n"
                "二重導入を避けるため「再生APOを導入」は止めています。");
            colour = ui::yellow;
        }
        else
        {
            status = juce::String::fromUTF8 ("状態: 未導入\n")
                     + juce::String::fromUTF8 (st.endpoints.empty()
                         ? "再生デバイスが見つかりません。"
                         : "未使用の再生デバイスを選んで「再生APOを導入」を押してください（管理者確認が出ます）。");
            canInstall = selectId > 0;
            canSelect = selectId > 0;
        }
        renderApoInstallStatusLabel.setText (status, juce::dontSendNotification);
        renderApoInstallStatusLabel.setColour (juce::Label::textColourId, colour);
        renderApoInstallButton.setEnabled (canInstall);
        renderApoUninstallButton.setEnabled (canUninstall);
        renderApoDeviceBox.setEnabled (canSelect);
        renderApoInstallRefreshButton.setEnabled (true);
    }

    void confirmRenderApoInstall()
    {
        if (renderApoInstallBusy) return;
        const int id = renderApoDeviceBox.getSelectedId();
        if (id < 1 || id > (int) renderApoDeviceGuids.size()) return;
        const std::wstring guid = renderApoDeviceGuids[(size_t) id - 1];
        auto* alert = new juce::AlertWindow (
            juce::String::fromUTF8 ("再生APOを導入"),
            juce::String::fromUTF8 ("「") + renderApoDeviceBox.getText()
                + juce::String::fromUTF8 (
                    "」に再生APOを導入します。\n"
                    "・使っていない再生デバイスを選んでください"
                    "（吸収中はそのデバイス自体が無音になります）\n"
                    "・管理者確認（UAC）が出たら許可してください\n"
                    "・触る設定はバックアップされ「元に戻す」で戻せます\n"
                    "・未署名APOのため、Windowsの保護付きオーディオ"
                    "（DisableProtectedAudioDG）を無効化します"
                    "（マイクAPOと共有。両方外すと元の値に戻ります）\n"
                    "・既存のドライバAPOは上書きしません\n"
                    "・導入後はPC再起動が必要です\n\n続けますか？"),
            juce::AlertWindow::QuestionIcon);
        alert->addButton (juce::String::fromUTF8 ("導入する"), 1);
        alert->addButton (juce::String::fromUTF8 ("やめる"), 0);
        alert->enterModalState (true,
            juce::ModalCallbackFunction::create ([this, alert, guid] (int result)
            {
                delete alert;
                if (result == 1) runRenderApoOperation (true, guid, false);
            }), false);
    }

    void confirmRenderApoUninstall()
    {
        if (renderApoInstallBusy) return;
        auto* alert = new juce::AlertWindow (
            juce::String::fromUTF8 ("元に戻す"),
            juce::String::fromUTF8 ("「")
                + juce::String::fromUTF8 (renderApoInstallStateCache.endpointName.c_str())
                + juce::String::fromUTF8 (
                    "」の再生APOを外し、導入前の設定に戻します。\n"
                    "・管理者確認（UAC）が出たら許可してください\n"
                    "・反映にはPC再起動が必要です\n\n続けますか？"),
            juce::AlertWindow::QuestionIcon);
        alert->addButton (juce::String::fromUTF8 ("元に戻す"), 1);
        alert->addButton (juce::String::fromUTF8 ("やめる"), 0);
        alert->enterModalState (true,
            juce::ModalCallbackFunction::create ([this, alert] (int result)
            {
                delete alert;
                if (result == 1) runRenderApoOperation (false, std::wstring(), false);
            }), false);
    }

    void runRenderApoOperation (bool install, std::wstring guid, bool force)
    {
        if (renderApoInstallBusy) return;
        renderApoInstallBusy = true;
        renderApoInstallButton.setEnabled (false);
        renderApoUninstallButton.setEnabled (false);
        renderApoInstallRefreshButton.setEnabled (false);
        renderApoDeviceBox.setEnabled (false);
        renderApoInstallStatusLabel.setText (
            juce::String::fromUTF8 ("処理中…（管理者確認が出たら許可してください）"),
            juce::dontSendNotification);
        renderApoInstallStatusLabel.setColour (juce::Label::textColourId, ui::text);
        auto alive = apoInstallAlive;
        std::thread ([this, alive, install, guid, force]
        {
            const auto result = install ? renderApoInstall::runInstall (guid, force)
                                        : renderApoInstall::runUninstall (force);
            if (! alive->load()) return;
            juce::MessageManager::callAsync (
                [this, alive, install, guid, result]
                {
                    if (! alive->load()) return;
                    finishRenderApoOperation (install, guid, result);
                });
        }).detach();
    }

    void finishRenderApoOperation (bool install, const std::wstring& guid,
                                   const renderApoInstall::Result& result)
    {
        renderApoInstallBusy = false;
        refreshRenderApoInstallUi();
        if (result.code == renderApoInstall::codeNeedsForce)
        {
            auto* alert = new juce::AlertWindow (
                juce::String::fromUTF8 (install ? "再生APO導入の確認" : "元に戻す確認"),
                juce::String::fromUTF8 (result.message.c_str())
                    + (renderApoInstall::isAdmin()
                           ? juce::String()
                           : juce::String::fromUTF8 ("\n（もう一度管理者確認が出ます）")),
                juce::AlertWindow::WarningIcon);
            alert->addButton (juce::String::fromUTF8 (
                                  install ? "それでも導入する" : "それでも元に戻す"), 1);
            alert->addButton (juce::String::fromUTF8 ("やめる"), 0);
            alert->enterModalState (true,
                juce::ModalCallbackFunction::create (
                    [this, alert, install, guid] (int chosen)
                    {
                        delete alert;
                        if (chosen == 1) runRenderApoOperation (install, guid, true);
                    }), false);
            return;
        }
        juce::AlertWindow::showMessageBoxAsync (
            result.code == renderApoInstall::codeOk ? juce::AlertWindow::InfoIcon
                                                    : juce::AlertWindow::WarningIcon,
            juce::String::fromUTF8 (install ? "再生APOを導入" : "元に戻す"),
            juce::String::fromUTF8 (result.message.c_str()));
    }

    // メイン設定窓(v0.30): デバイス設定・バッファ提案・遅延内訳を集約。
    // 部品そのものを移すので二重管理・同期ずれが無い。
    void openMainSettings()
    {
        populateOutputDevices(); // 後から接続した出力デバイスも一覧に出す(v0.34)
        populateInitialDeviceBoxes (true); // 入力/出力別々ドロップダウン(v0.64.3)
        refreshApoInstallUi();   // APO導入状態を取り直す(v0.62)
        refreshRenderApoInstallUi(); // 再生APO導入状態も取り直す(v0.64.10)
        refreshObsInstallUi();   // OBS導入状態も取り直す(v0.63)
        if (mainSettingsWindow != nullptr)
        {
            mainSettingsWindow->setVisible (true);
            mainSettingsWindow->toFront (true);
            return;
        }
        struct Content : public juce::Component
        {
            MainComponent& owner;
            juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
            juce::TextEditor note; // 説明文が全文見えるようスクロール可能に(v0.34)
            juce::Label busTitle;
            juce::Viewport busViewport; // 出力分けタブは縦スクロール(v0.64.10)
            juce::Component* busPagePtr = nullptr;
            struct Page : public juce::Component
            {
                MainComponent& owner; int mode;
                juce::TextEditor* notePtr; juce::Label* busTitlePtr;
                Page (MainComponent& o, int m, juce::TextEditor* n, juce::Label* b)
                    : owner (o), mode (m), notePtr (n), busTitlePtr (b) {}
                void resized() override
                {
                    auto area = getLocalBounds().reduced (16);
                    if (mode == 0) // デバイス
                    {
                        // 入力/出力別々ドロップダウン(v0.64.3)を一番上へ
                        owner.initialDeviceTitleLabel.setBounds (area.removeFromTop (34));
                        {
                            auto r = area.removeFromTop (48);
                            owner.initialInputLabel.setBounds (r.removeFromLeft (190));
                            owner.initialInputTypeBox.setBounds (
                                r.removeFromLeft (260).reduced (0, 4));
                            r.removeFromLeft (10);
                            owner.initialInputDeviceBox.setBounds (r.reduced (0, 4));
                        }
                        {
                            auto r = area.removeFromTop (44);
                            owner.initialInputChannelLabel.setBounds (r.removeFromLeft (190));
                            owner.initialInputChannelLBox.setBounds (
                                r.removeFromLeft (260).reduced (0, 4));
                            r.removeFromLeft (10);
                            owner.initialInputChannelRBox.setBounds (r.reduced (0, 4));
                        }
                        {
                            auto r = area.removeFromTop (48);
                            owner.initialOutputLabel.setBounds (r.removeFromLeft (190));
                            owner.initialOutputTypeBox.setBounds (
                                r.removeFromLeft (260).reduced (0, 4));
                            r.removeFromLeft (10);
                            owner.initialOutputDeviceBox.setBounds (r.reduced (0, 4));
                        }
                        {
                            auto r = area.removeFromTop (44);
                            owner.initialOutputChannelLabel.setBounds (r.removeFromLeft (190));
                            owner.initialOutputChannelLBox.setBounds (
                                r.removeFromLeft (260).reduced (0, 4));
                            r.removeFromLeft (10);
                            owner.initialOutputChannelRBox.setBounds (r.reduced (0, 4));
                        }
                        owner.initialDeviceStatusLabel.setBounds (area.removeFromTop (56));
                        owner.selector.setBounds (area.removeFromTop (330));
                        owner.bufferAdviceLabel.setBounds (area.removeFromTop (56));
                        auto r = area.removeFromTop (52);
                        owner.minBufferButton.setBounds (r.removeFromLeft (240).reduced (0, 4));
                        r.removeFromLeft (10);
                        owner.asioFastButton.setBounds (r.removeFromLeft (380).reduced (0, 4));
                        auto r2 = area.removeFromTop (52);
                        owner.feedTargetLabel.setBounds (r2.removeFromLeft (190));
                        owner.feedTargetSlider.setBounds (r2.removeFromLeft (420));
                    }
                    else if (mode == 1) // 遅延(v0.59: 表から格納した詳細もここ)
                    {
                        owner.infoLabel.setBounds (area.removeFromTop (84));
                        area.removeFromTop (8);
                        owner.latencyDetailLabel.setBounds (area);
                    }
                    else if (mode == 2) // 出力分け
                    {
                        if (busTitlePtr != nullptr)
                            busTitlePtr->setBounds (area.removeFromTop (40));
                        owner.busGuideLabel.setBounds (area.removeFromTop (80)); // v0.37
                        area.removeFromTop (8);
                        for (auto& bus : owner.outputBuses)
                        {
                            auto r = area.removeFromTop (54);
                            bus.label.setBounds (r.removeFromLeft (220));
                            bus.gainSlider.setBounds (r.removeFromRight (210));
                            bus.box.setBounds (r.reduced (0, 4));
                            bus.statusLabel.setBounds (area.removeFromTop (30)
                                                           .withTrimmedLeft (220));
                            area.removeFromTop (10);
                        }
                        {   // 配信バス→OBS直結(v0.63)
                            auto r = area.removeFromTop (44);
                            owner.obsStreamToggle.setBounds (r.removeFromLeft (360));
                            owner.obsStatusLabel.setBounds (r);
                        }
                        {   // VCバス→APO送信(v0.61)
                            auto r = area.removeFromTop (44);
                            owner.apoVcToggle.setBounds (r.removeFromLeft (360));
                            owner.apoStatusLabel.setBounds (r);
                        }
                        {   // APO自動導入(v0.62)
                            area.removeFromTop (14);
                            owner.apoInstallTitleLabel.setBounds (
                                area.removeFromTop (32));
                            auto r = area.removeFromTop (48);
                            owner.apoMicLabel.setBounds (r.removeFromLeft (150));
                            owner.apoMicBox.setBounds (r.reduced (0, 4));
                            owner.apoInstallStatusLabel.setBounds (
                                area.removeFromTop (48));
                            auto br = area.removeFromTop (52);
                            owner.apoInstallButton.setBounds (
                                br.removeFromLeft (200).reduced (0, 4));
                            br.removeFromLeft (12);
                            owner.apoUninstallButton.setBounds (
                                br.removeFromLeft (200).reduced (0, 4));
                            br.removeFromLeft (12);
                            owner.apoInstallRefreshButton.setBounds (
                                br.removeFromLeft (200).reduced (0, 4));
                            owner.apoInstallNoteLabel.setBounds (
                                area.removeFromTop (40));
                        }
                        {   // OBSプラグイン自動導入(v0.63)
                            area.removeFromTop (14);
                            owner.obsInstallTitleLabel.setBounds (
                                area.removeFromTop (32));
                            owner.obsInstallStatusLabel.setBounds (
                                area.removeFromTop (40));
                            auto br = area.removeFromTop (52);
                            owner.obsInstallButton.setBounds (
                                br.removeFromLeft (260).reduced (0, 4));
                            br.removeFromLeft (12);
                            owner.obsRemoveButton.setBounds (
                                br.removeFromLeft (200).reduced (0, 4));
                            br.removeFromLeft (12);
                            owner.obsInstallRefreshButton.setBounds (
                                br.removeFromLeft (200).reduced (0, 4));
                            owner.obsInstallNoteLabel.setBounds (
                                area.removeFromTop (32));
                        }
                        {   // 再生APO吸収の導入(v0.64.10)
                            area.removeFromTop (14);
                            owner.renderApoInstallTitleLabel.setBounds (
                                area.removeFromTop (32));
                            auto r = area.removeFromTop (48);
                            owner.renderApoDeviceLabel.setBounds (r.removeFromLeft (190));
                            owner.renderApoDeviceBox.setBounds (r.reduced (0, 4));
                            owner.renderApoInstallStatusLabel.setBounds (
                                area.removeFromTop (48));
                            auto br = area.removeFromTop (52);
                            owner.renderApoInstallButton.setBounds (
                                br.removeFromLeft (220).reduced (0, 4));
                            br.removeFromLeft (12);
                            owner.renderApoUninstallButton.setBounds (
                                br.removeFromLeft (200).reduced (0, 4));
                            br.removeFromLeft (12);
                            owner.renderApoInstallRefreshButton.setBounds (
                                br.removeFromLeft (200).reduced (0, 4));
                            owner.renderApoInstallNoteLabel.setBounds (
                                area.removeFromTop (76));
                            owner.renderCaptureStatusLabel.setBounds (
                                area.removeFromTop (36));
                        }
                    }
                    else if (notePtr != nullptr)
                        notePtr->setBounds (area);
                }
            };
            explicit Content (MainComponent& o) : owner (o)
            {
                auto* devicePage = new Page (o, 0, nullptr, nullptr);
                auto* latencyPage = new Page (o, 1, nullptr, nullptr);
                auto* busPage = new Page (o, 2, nullptr, &busTitle);
                busPagePtr = busPage;
                auto* notePage = new Page (o, 3, &note, nullptr);
                devicePage->addAndMakeVisible (owner.initialDeviceTitleLabel);
                devicePage->addAndMakeVisible (owner.initialInputLabel);
                devicePage->addAndMakeVisible (owner.initialInputTypeBox);
                devicePage->addAndMakeVisible (owner.initialInputDeviceBox);
                devicePage->addAndMakeVisible (owner.initialInputChannelLabel);
                devicePage->addAndMakeVisible (owner.initialInputChannelLBox);
                devicePage->addAndMakeVisible (owner.initialInputChannelRBox);
                devicePage->addAndMakeVisible (owner.initialOutputLabel);
                devicePage->addAndMakeVisible (owner.initialOutputTypeBox);
                devicePage->addAndMakeVisible (owner.initialOutputDeviceBox);
                devicePage->addAndMakeVisible (owner.initialOutputChannelLabel);
                devicePage->addAndMakeVisible (owner.initialOutputChannelLBox);
                devicePage->addAndMakeVisible (owner.initialOutputChannelRBox);
                devicePage->addAndMakeVisible (owner.initialDeviceStatusLabel);
                devicePage->addAndMakeVisible (owner.selector);
                devicePage->addAndMakeVisible (owner.bufferAdviceLabel);
                devicePage->addAndMakeVisible (owner.minBufferButton);
                devicePage->addAndMakeVisible (owner.asioFastButton);
                devicePage->addAndMakeVisible (owner.feedTargetLabel);
                devicePage->addAndMakeVisible (owner.feedTargetSlider);
                latencyPage->addAndMakeVisible (owner.infoLabel);
                latencyPage->addAndMakeVisible (owner.latencyDetailLabel);
                busTitle.setText (juce::String::fromUTF8 (
                    "出力分け（耳／配信／VC）: バスごとにデバイスと音量"),
                    juce::dontSendNotification);
                busTitle.setFont (ui::fontHeading());
                busPage->addAndMakeVisible (busTitle);
                busPage->addAndMakeVisible (owner.busGuideLabel); // v0.37
                for (auto& bus : owner.outputBuses)
                {
                    busPage->addAndMakeVisible (bus.label);
                    busPage->addAndMakeVisible (bus.box);
                    busPage->addAndMakeVisible (bus.gainSlider);
                    busPage->addAndMakeVisible (bus.statusLabel);
                }
                busPage->addAndMakeVisible (owner.obsStreamToggle); // v0.63
                busPage->addAndMakeVisible (owner.obsStatusLabel);
                busPage->addAndMakeVisible (owner.apoVcToggle); // v0.61
                busPage->addAndMakeVisible (owner.apoStatusLabel);
                busPage->addAndMakeVisible (owner.apoInstallTitleLabel); // v0.62
                busPage->addAndMakeVisible (owner.apoMicLabel);
                busPage->addAndMakeVisible (owner.apoMicBox);
                busPage->addAndMakeVisible (owner.apoInstallStatusLabel);
                busPage->addAndMakeVisible (owner.apoInstallButton);
                busPage->addAndMakeVisible (owner.apoUninstallButton);
                busPage->addAndMakeVisible (owner.apoInstallRefreshButton);
                busPage->addAndMakeVisible (owner.apoInstallNoteLabel);
                busPage->addAndMakeVisible (owner.obsInstallTitleLabel); // v0.63
                busPage->addAndMakeVisible (owner.obsInstallStatusLabel);
                busPage->addAndMakeVisible (owner.obsInstallButton);
                busPage->addAndMakeVisible (owner.obsRemoveButton);
                busPage->addAndMakeVisible (owner.obsInstallRefreshButton);
                busPage->addAndMakeVisible (owner.obsInstallNoteLabel);
                busPage->addAndMakeVisible (owner.renderApoInstallTitleLabel); // v0.64.10
                busPage->addAndMakeVisible (owner.renderApoDeviceLabel);
                busPage->addAndMakeVisible (owner.renderApoDeviceBox);
                busPage->addAndMakeVisible (owner.renderApoInstallStatusLabel);
                busPage->addAndMakeVisible (owner.renderApoInstallButton);
                busPage->addAndMakeVisible (owner.renderApoUninstallButton);
                busPage->addAndMakeVisible (owner.renderApoInstallRefreshButton);
                busPage->addAndMakeVisible (owner.renderApoInstallNoteLabel);
                busPage->addAndMakeVisible (owner.renderCaptureStatusLabel);
                note.setMultiLine (true);
                note.setReadOnly (true);
                note.setScrollbarsShown (true);
                note.setFont (ui::fontNote()); // v0.45 説明文は大きく
                note.setLineSpacing (1.15f); // v0.46 縦長に見えるため詰める
                note.setIndents (16, 14);
                note.setColour (juce::TextEditor::backgroundColourId, ui::inset);
                note.setColour (juce::TextEditor::textColourId, ui::text);
                note.setText (juce::String::fromUTF8 (
                    "【遅延を短くする】\n"
                    "・最速はメイン入出力をASIO同一デバイスで開く形\n"
                    "・「推奨: ASIO最速」ボタンで一括切替できる\n"
                    "・バッファは小さいほど速い。バチバチしたら1段大きく\n\n"
                    "【出力分け（耳／配信／VC）】\n"
                    "・配信バス=「配信バスをOBSへ送る」ON＋OBSソース「TVVSM 配信バス」（仮想ケーブル不要。プラグインは出力分けタブ下部で導入）\n"
                    "・または仮想ケーブル→OBSのマイク\n"
                    "・VCバス=別の仮想ケーブル→Discordのマイク\n"
                    "・または出力分けタブ下部の「VCバスをAPOへ送る」で実マイク経由（仮想ケーブル不要。APOは同タブの「APOを導入」で入れる）\n"
                    "・仮想デバイスは一覧先頭に★で出る\n"
                    "・見つからなければ仮想ケーブルの導入が必要（同梱なし）\n\n"
                    "【注意】\n"
                    "・未割当のバスは無音（APO送信ONのVCバスとOBS送信ONの配信バスは未割当でも届く）\n"
                    "・APO送信中は相手にVCバスの音が届く（VC送り0は無音）。入力が同じマイクの共有モード取得だとループするのでASIO等で。ハウリングしたらすぐOFF\n"
                    "・別デバイス送りは少し遅延が増える（耳はメインが最速）\n"
                    "【ゲーム音EQ・APO吸収】\n"
                    "・ゲーム音をEQして耳へ返す時は、再生APO吸収を導入しないと"
                    "元音と二重に聞こえる（アプリ音声取り込みでも元音は消せない）\n"
                    "・配信だけEQする（耳へ返さない）場合は二重にならない\n"
                    "・手順: 未使用再生デバイスへ再生APO導入→PC再起動→音量ミキサーで"
                    "ゲーム出力先をそのデバイスへ→ch入力「APO吸収」→耳フェーダー+EQ\n"
                    "・同じデバイスを複数バスで選ぶと合算される\n"
                    "・配信／VCを「メインと同じ出力」にすると二重に聞こえる"),
                    false);
                notePage->addAndMakeVisible (note);
                tabs.setTabBarDepth (44); // v0.35 大きいタブ
                tabs.addTab (juce::String::fromUTF8 ("デバイス"), ui::panel, devicePage, true);
                tabs.addTab (juce::String::fromUTF8 ("遅延"), ui::panel, latencyPage, true);
                busViewport.setViewedComponent (busPage, true);
                busViewport.setScrollBarsShown (true, false);
                tabs.addTab (juce::String::fromUTF8 ("出力分け"), ui::panel, &busViewport, false);
                tabs.addTab (juce::String::fromUTF8 ("説明"), ui::panel, notePage, true);
                addAndMakeVisible (tabs);
                setWantsKeyboardFocus (true); // 設定窓でもホットキー(v0.36.1)
                addKeyListener (&owner);
                setSize (880, 990); // v0.35 タブ化、v0.62 APO導入欄、v0.63 OBS欄の分だけ縦を伸ばした
            }
            void resized() override
            {
                tabs.setBounds (getLocalBounds());
                // 出力分けの中身は窓より縦に長いので、幅は表示幅に合わせ
                // 高さは中身分を確保してViewportでスクロールさせる。
                if (busPagePtr != nullptr)
                    busPagePtr->setSize (juce::jmax (0, busViewport.getWidth() - 16),
                                         juce::jmax (1240, busViewport.getHeight()));
            }
        };
        struct Window : public juce::DocumentWindow
        {
            explicit Window (MainComponent& o)
                : DocumentWindow (juce::String::fromUTF8 ("設定（デバイス・遅延）") + MainComponent::versionSuffix(),
                                  ui::bg, DocumentWindow::closeButton)
            {
                setUsingNativeTitleBar (true);
                setContentOwned (new Content (o), true);
                setResizeLimits (760, 900, 10000, 10000);
                centreWithSize (getWidth(), getHeight());
                setVisible (true);
            }
            void closeButtonPressed() override { setVisible (false); }
        };
        mainSettingsWindow = std::make_unique<Window> (*this);
    }

    // バッファ最小化の提案(v0.30): 現在デバイスの最小バッファへ切り替える。
    void applyMinimumBuffer()
    {
        auto* device = deviceManager.getCurrentAudioDevice();
        if (device == nullptr)
        {
            soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ デバイスが選択されていません"),
                                     juce::dontSendNotification);
            return;
        }
        const auto sizes = device->getAvailableBufferSizes();
        int minSize = 0;
        for (int b : sizes)
            if (b > 0 && (minSize == 0 || b < minSize)) minSize = b;
        if (minSize <= 0)
        {
            soloStatusLabel.setText (juce::String::fromUTF8 (
                "⚠ このデバイスはバッファサイズを選べません（ドライバ側の設定で変えてください）"),
                juce::dontSendNotification);
            return;
        }
        auto setup = deviceManager.getAudioDeviceSetup();
        setup.bufferSize = minSize;
        const auto error = deviceManager.setAudioDeviceSetup (setup, true);
        if (error.isNotEmpty())
        {
            soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ バッファ変更に失敗: ") + error,
                                     juce::dontSendNotification);
            return;
        }
        // ASIO等はドライバ側で固定されていて、要求が通っても実際は
        // 変わらないことがある(v0.30.1)。実際の値を確認してから伝える。
        auto* now = deviceManager.getCurrentAudioDevice();
        const int actual = now != nullptr ? now->getCurrentBufferSizeSamples() : 0;
        soloStatusLabel.setText (actual == minSize
            ? juce::String::fromUTF8 ("バッファを最小（") + juce::String (minSize)
                  + juce::String::fromUTF8 ("）にしました。バチバチしたら1段大きくしてください")
            : juce::String::fromUTF8 ("⚠ 最小（") + juce::String (minSize)
                  + juce::String::fromUTF8 ("）を要求しましたが実際は ")
                  + juce::String (actual)
                  + juce::String::fromUTF8 (" です（ドライバ側で固定されている可能性があります）"),
            juce::dontSendNotification);
    }

    // 推奨ワンボタン(v0.31): メイン入出力をASIO同一デバイス+最小バッファ+
    // 48kHz(あれば)へ切り替える。各chでASIO入力を選ぶだけではメイン出力が
    // Windows Audioのまま別デバイス扱いになり、溜まり分が残って速くならない。
    // 同一ASIOデバイスをメインにすれば、そのchは溜まりなしの最速経路になる。
    void applyAsioFastest()
    {
        juce::AudioIODeviceType* asioType = nullptr;
        for (auto* t : deviceManager.getAvailableDeviceTypes())
            if (t->getTypeName().containsIgnoreCase ("ASIO"))
                asioType = t;
        if (asioType == nullptr)
        {
            soloStatusLabel.setText (juce::String::fromUTF8 (
                "⚠ ASIOドライバが見つかりません（機器のASIOドライバを入れてください）"),
                juce::dontSendNotification);
            return;
        }
        asioType->scanForDevices();
        const auto names = asioType->getDeviceNames (true);
        if (names.isEmpty())
        {
            soloStatusLabel.setText (juce::String::fromUTF8 (
                "⚠ ASIOデバイスが見つかりません（機器の接続とドライバを確認してください）"),
                juce::dontSendNotification);
            return;
        }
        // 優先順: 各chで選ばれているASIOデバイス > 現在のメイン名と同名 > 先頭
        juce::String chosen;
        for (int c = 0; c < channelCount() && chosen.isEmpty(); ++c)
            if (channels[(size_t) c].desiredType.containsIgnoreCase ("ASIO")
                && names.contains (channels[(size_t) c].desiredName))
                chosen = channels[(size_t) c].desiredName;
        if (chosen.isEmpty())
            if (auto* cur = deviceManager.getCurrentAudioDevice();
                cur != nullptr && names.contains (cur->getName()))
                chosen = cur->getName();
        if (chosen.isEmpty()) chosen = names[0];
        // サンプルレート/バッファの候補を実デバイスから取る
        double wantSR = currentSampleRate > 0 ? currentSampleRate : 48000.0;
        int wantBuf = 0;
        if (std::unique_ptr<juce::AudioIODevice> probe { asioType->createDevice (chosen, chosen) })
        {
            bool has48k = false, hasCurrent = false;
            for (double r : probe->getAvailableSampleRates())
            {
                if (std::abs (r - 48000.0) < 1.0) has48k = true;
                if (std::abs (r - wantSR) < 1.0) hasCurrent = true;
            }
            if (has48k) wantSR = 48000.0;
            else if (! hasCurrent && ! probe->getAvailableSampleRates().isEmpty())
                wantSR = probe->getAvailableSampleRates().getFirst();
            for (int b : probe->getAvailableBufferSizes())
                if (b >= 64 && (wantBuf == 0 || b < wantBuf)) wantBuf = b;
            if (wantBuf == 0)
                for (int b : probe->getAvailableBufferSizes())
                    if (b > 0 && (wantBuf == 0 || b < wantBuf)) wantBuf = b;
        }
        // 同じASIO機器を別デバイス入力として開いていると、メインで
        // 開き直す時にドライバが掴まれていて失敗しやすい。先に閉じ、
        // 切替後の再列挙で「メインと同じ」へ寄せる（失敗時は開き直す）。
        for (int c = 0; c < channelCount(); ++c)
            if (channels[(size_t) c].desiredName == chosen
                && channels[(size_t) c].desiredType.containsIgnoreCase ("ASIO"))
                closeExternalInput (c);
        bool closedBus[3] = {};
        for (int b = 0; b < 3; ++b)
            if (outputBuses[(size_t) b].device != nullptr
                && outputBuses[(size_t) b].desiredName == chosen
                && outputBuses[(size_t) b].desiredType.containsIgnoreCase ("ASIO"))
            { closeOutputBus (b); closedBus[b] = true; }
        const auto oldType = deviceManager.getCurrentAudioDeviceType();
        const auto oldSetup = deviceManager.getAudioDeviceSetup();
        applyingAsioFast = true; // 切替途中の再列挙で別入力を開き直さない
        deviceManager.setCurrentAudioDeviceType (asioType->getTypeName(), true);
        auto setup = deviceManager.getAudioDeviceSetup();
        setup.inputDeviceName = chosen;
        // ASIOは入出力同名が通常だが、念のため出力一覧に無ければ先頭を使う
        const auto outNames = asioType->getDeviceNames (false);
        setup.outputDeviceName = outNames.contains (chosen) ? chosen
                                 : (outNames.isEmpty() ? chosen : outNames[0]);
        setup.sampleRate = wantSR;
        if (wantBuf > 0) setup.bufferSize = wantBuf;
        setup.inputChannels = activePairMask (initialInputChannelL.load(),
                                              initialInputChannelR.load());
        if (outputBuses[0].mode.load() == 2)
        {   // 耳別割当時は出力pairをメイン側へ書かない(v0.64.4監査)
            setup.useDefaultOutputChannels = true;
        }
        else
        {
            setup.outputChannels = activePairMask (initialOutputChannelL.load(),
                                                   initialOutputChannelR.load());
            setup.useDefaultOutputChannels = false;
        }
        setup.useDefaultInputChannels = false;
        auto error = deviceManager.setAudioDeviceSetup (setup, true);
        auto* now = deviceManager.getCurrentAudioDevice();
        if (error.isEmpty() && now != nullptr
            && (! now->getActiveInputChannels()[initialInputChannelL.load()]
                || ! now->getActiveInputChannels()[initialInputChannelR.load()]
                || (outputBuses[0].mode.load() != 2
                    && (! now->getActiveOutputChannels()[initialOutputChannelL.load()]
                        || ! now->getActiveOutputChannels()[initialOutputChannelR.load()]))))
            error = juce::String::fromUTF8 ("選んだActive channelsがこの機器にありません");
        if (error.isNotEmpty() || now == nullptr
            || ! now->getTypeName().containsIgnoreCase ("ASIO"))
        {
            // 旧メインへ戻す(v0.64.4監査)
            if (oldType.isNotEmpty()
                && deviceManager.getCurrentAudioDeviceType() != oldType)
                deviceManager.setCurrentAudioDeviceType (oldType, true);
            if (oldSetup.inputDeviceName.isNotEmpty()
                || oldSetup.outputDeviceName.isNotEmpty())
                deviceManager.setAudioDeviceSetup (oldSetup, true);
            applyingAsioFast = false;
            soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ ASIO切替に失敗: ")
                + (error.isNotEmpty() ? error
                                      : juce::String::fromUTF8 ("デバイスを開けませんでした")),
                juce::dontSendNotification);
            populateInputDevices (true); // 閉じた別入力を開き直す
            applyAllOutputBuses();
            return;
        }
        applyingAsioFast = false;
        preservedMainDeviceType.clear();
        preservedMainInputName.clear();
        preservedMainOutputName.clear();
        soloStatusLabel.setText (juce::String::fromUTF8 ("ASIO最速に切替: ")
            + now->getName() + " " + juce::String (now->getCurrentSampleRate(), 0)
            + "Hz buffer " + juce::String (now->getCurrentBufferSizeSamples())
            + (outputBuses[0].mode.load() == 1
                   ? juce::String::fromUTF8 ("（耳の出力先もこの機器です。バチバチしたらバッファを1段大きく）")
                   : juce::String::fromUTF8 ("（耳バスは別割当/未割当のままです。バチバチしたらバッファを1段大きく）")),
            juce::dontSendNotification);
        // 同一デバイスになったchはメイン入力へ寄せ、溜まりを無くす
        populateInputDevices (true);
        applyAllOutputBuses(); // stale onMain/共用取り残しを再評価
        populateInitialDeviceBoxes();
    }

    // SOLO状態を表に明示する。現段階は物理出力1系統なので、
    // SOLO中はその出力自体がSOLOだけになることも隠さず表示する。
    void updateSoloStatus()
    {
        juce::StringArray who;
        bool anyAudibleSolo = false;
        for (int c = 0; c < channelCount(); ++c)
            if (channels[(size_t) c].solo.load())
            {
                who.add ("ch" + juce::String (c + 1));
                // SOLOは耳側だけの仕様なので、無音判定は耳M基準(v0.64.6)。
                // 配/VCだけM中でも耳では聞こえるため「無音」と言わない。
                if (! channels[(size_t) c].busMutedAt (0)) anyAudibleSolo = true;
            }
        if (who.isEmpty())
        {
            soloStatusLabel.setColour (juce::Label::textColourId, ui::muted);
            soloStatusLabel.setText (mixMonitor.load()
                ? juce::String::fromUTF8 ("SOLOなし（ミックスも耳で聞く: 大きい方だけ、二重加算なし）")
                : juce::String::fromUTF8 ("SOLOなし（耳=トークバックのみ。0なら返らない）"),
                juce::dontSendNotification);
            refreshMonitorTabs(); // v0.53
            return;
        }
        juce::String text = juce::String::fromUTF8 ("SOLO中：") + who.joinIntoString ("+")
            + juce::String::fromUTF8 ("だけ聞こえます（音量は耳フェーダー追従）／他はモニターミュート");
        if (! anyAudibleSolo)
            text += juce::String::fromUTF8 (" ※耳レイヤーM中のため無音");
        soloStatusLabel.setColour (juce::Label::textColourId, ui::amber);
        soloStatusLabel.setText (text, juce::dontSendNotification);
        refreshMonitorTabs(); // v0.53 スペアナ対象表示
    }

    // FX+窓・スペアナ・FX一覧が対象にするチャンネル
    void selectChannel (int c)
    {
        c = juce::jlimit (0, channelCount() - 1, c);
        spectrumChannel.store (c);
        if (fxChannel != c)
        {
            fxChannel = c;
            chainList.updateContent();
            chainList.deselectAllRows();
            if (fxWindow != nullptr && fxWindow->isVisible())
                fxWindow->setName (juce::String::fromUTF8 ("FX+ ")
                                   + channels[(size_t) c].nameEditor.getText()
                                   + versionSuffix());
        }
        if (fxBusTarget != 0) // バス専用一覧のままchが変わったことを知らせる
            statusLabel.setText (
                "[" + channels[(size_t) fxChannel].nameEditor.getText() + "] "
                    + fxTargetName (fxBusTarget)
                    + juce::String::fromUTF8 ("のFX一覧（")
                    + juce::String ((int) fxChain().size())
                    + juce::String::fromUTF8 ("件）"),
                juce::dontSendNotification);
        refreshMonitorTabs(); // v0.52 モニターの対象ch表示
        stripsContent.repaint(); // 青枠をすぐ移す(v0.54)
        repaint();
    }
    // チェーン引き(v0.64.5 バス別FX): target 0=共通 1=耳だけ 2=配信だけ 3=VCだけ
    static std::vector<std::unique_ptr<PluginSlot>>& chainOf (ChannelStrip& ch, int target)
    {
        return target <= 0 ? ch.chain
                           : ch.busChains[(size_t) juce::jlimit (1, 3, target) - 1];
    }
    static juce::String fxTargetName (int target)
    {
        switch (juce::jlimit (0, 3, target))
        {
            case 1: return juce::String::fromUTF8 ("耳だけ");
            case 2: return juce::String::fromUTF8 ("配信だけ");
            case 3: return juce::String::fromUTF8 ("VCだけ");
            default: return juce::String::fromUTF8 ("共通");
        }
    }
    // FX+窓・一覧が今指しているチェーン。切替先へ一覧/追加/削除/並替/
    // 編集/クイック追加がそのまま流れる(v0.64.5)。
    std::vector<std::unique_ptr<PluginSlot>>& fxChain()
    { return chainOf (channels[(size_t) fxChannel], fxBusTarget); }
    // 保持中VSTへの仮ID(負値): ch・バス・位置を詰める(v0.64.5。
    // 旧形式は実行中だけの値なので保存形式には影響しない)
    static int preservedId (int c, int bus, int pos)
    { return -(1 + (c * 4 + juce::jlimit (0, 3, bus)) * 1000 + pos); }
    static void decodePreservedId (int id, int& c, int& bus, int& pos)
    {
        const int v = -id - 1;
        pos = v % 1000;
        bus = (v / 1000) % 4;
        c = v / 4000;
    }

    // ===== チャンネル追加・削除(v0.29、最大8ch) =====
    int channelCount() const { return juce::jlimit (1, maxChannels, numChannels.load()); }

    void rebuildDuckBoxes()
    {
        const int n = channelCount();
        int src = juce::jlimit (0, n - 1, duckSource.load());
        int tgt = juce::jlimit (0, n - 1, duckTarget.load());
        if (n > 1 && src == tgt) tgt = (src + 1) % n;
        duckSource.store (src);
        duckTarget.store (tgt);
        for (auto* box : { &duckSourceBox, &duckTargetBox })
        {
            box->clear (juce::dontSendNotification);
            for (int c = 0; c < n; ++c)
                box->addItem ("ch" + juce::String (c + 1), c + 1);
        }
        duckSourceBox.setSelectedId (src + 1, juce::dontSendNotification);
        duckTargetBox.setSelectedId (tgt + 1, juce::dontSendNotification);
    }

    // 音声同期(v0.32): 主軸の選択肢をチャンネル数に合わせる
    void rebuildSyncBoxes()
    {
        const int n = channelCount();
        const int master = juce::jlimit (0, n - 1, syncMaster.load());
        syncMaster.store (master);
        syncMasterBox.clear (juce::dontSendNotification);
        for (int c = 0; c < n; ++c)
            syncMasterBox.addItem ("ch" + juce::String (c + 1), c + 1);
        syncMasterBox.setSelectedId (master + 1, juce::dontSendNotification);
        syncModeBox.setSelectedId (juce::jlimit (0, 2, syncMode.load()) + 1,
                                   juce::dontSendNotification);
    }

    // 今の推定遅延で1chを主軸へ寄せる基準量を決める（UIスレッド）。
    // 主軸より遅いchは早められないので基準0（微調整のプラス分だけ遅らせる）。
    void snapSyncChannel (int c)
    {
        if (c < 0 || c >= channelCount()) return;
        if (syncMode.load() == 0) // OFFで押したら手動に切り替える
        {
            syncMode.store (1);
            syncModeBox.setSelectedId (2, juce::dontSendNotification);
        }
        const int master = juce::jlimit (0, channelCount() - 1, syncMaster.load());
        auto& ch = channels[(size_t) c];
        const float base = c == master ? 0.0f
            : juce::jlimit (0.0f, 200.0f,
                            channels[(size_t) master].estLatencyMs.load()
                                - ch.estLatencyMs.load());
        ch.syncBaseMs.store (base);
        ch.syncSnapPending.store (true); // 音声側でクロスフェードして寄せる
        soloStatusLabel.setText (juce::String::fromUTF8 ("ch") + juce::String (c + 1)
            + juce::String::fromUTF8 ("を主軸ch") + juce::String (master + 1)
            + juce::String::fromUTF8 ("へ同期しました（基準 ")
            + juce::String (base, 1) + juce::String::fromUTF8 ("ms＋微調整 ")
            + juce::String (ch.syncTrimMs.load(), 1)
            + juce::String::fromUTF8 ("ms。ずれたら設定の同期微調整で手直し）"),
            juce::dontSendNotification);
    }
    void snapSyncAll()
    {
        for (int c = 0; c < channelCount(); ++c) snapSyncChannel (c);
    }

    void refreshChannelVisibility()
    {
        const int n = channelCount();
        for (int c = 0; c < maxChannels; ++c)
        {
            auto& ch = channels[(size_t) c];
            const bool vis = c < n && ch.stripDisplay != 2; // 非表示(v0.64.2)
            const bool normal = vis && ch.stripDisplay == 0;
            // 最小化中は名前(縦表示のみ欄、横表示はpaintの縦書き)と
            // ミュートだけ残す。フェーダー等は誤操作防止も兼ねて隠す。
            ch.nameEditor.setVisible (normal || (vis && verticalLayout));
            ch.muteButton.setVisible (vis);
            ch.minimizeButton.setVisible (vis);
            ch.minimizeButton.setKind (ch.stripDisplay == 1
                                           ? IconButton::Kind::plus
                                           : IconButton::Kind::minus);
            ch.minimizeButton.setTooltip (juce::String::fromUTF8 (
                ch.stripDisplay == 1 ? "このデバイス欄を通常表示に戻す"
                                     : "このデバイス欄を最小化（音はそのまま）"));
            for (auto* comp : std::initializer_list<juce::Component*> {
                    &ch.deviceSummaryLabel, &ch.streamSlider,
                    &ch.soloButton, &ch.fxButton, &ch.gearButton,
                    &ch.directButton })
                comp->setVisible (normal);
            ch.streamLabel.setVisible (normal); // 横表示でも「デバイス音量」を出す(v0.30.2)
            ch.removeButton.setVisible (normal && n > 1); // 最後の1chは消せない
            if (! vis) { ch.bounds = {}; ch.meterBounds = {}; }
        }
        addChannelButton.setVisible (n < maxChannels);
        refreshFaderLayer(); // v0.35 追加/削除後も表フェーダーを保存値へ
    }

    // ストリップ表示の切替(v0.64.2): 0=通常 1=最小化 2=非表示。
    // 音には触らない。非表示にした対象chは、見えているchへ対象を移す
    // (FX一覧・スペアナが無言で見えないchを指し続けないため)。
    // 全部非表示の時は対象はそのまま(表示メニューから戻せる)。
    // 見えているchがあるのに、対象(fxChannel)が非表示chを指したままに
    // しない(v0.64.2監査)。全部非表示の時だけ対象はそのまま残す。
    void ensureFxChannelVisible()
    {
        if (fxChannel < 0 || fxChannel >= channelCount()
            || channels[(size_t) fxChannel].stripDisplay != 2)
            return;
        for (int i = 0; i < channelCount(); ++i)
            if (channels[(size_t) i].stripDisplay != 2)
            { selectChannel (i); return; }
    }
    void setStripDisplay (int c, int state)
    {
        if (c < 0 || c >= channelCount()) return;
        state = juce::jlimit (0, 2, state);
        auto& ch = channels[(size_t) c];
        if (ch.stripDisplay == state) return;
        ch.stripDisplay = state;
        refreshChannelVisibility();
        ensureFxChannelVisible(); // 非表示化・1つ戻す、どちらでも寄せる
        resized();
        stripsContent.repaint();
        repaint();
        const auto name = ch.nameEditor.getText().isNotEmpty()
                              ? ch.nameEditor.getText()
                              : "ch" + juce::String (c + 1);
        soloStatusLabel.setColour (juce::Label::textColourId, ui::muted);
        soloStatusLabel.setText (
            name + (state == 1
                ? juce::String::fromUTF8 ("を最小化しました（音はそのまま。「＋」ボタンか右クリックで戻せます）")
                : state == 2
                ? juce::String::fromUTF8 ("を非表示にしました（音はそのまま。メニュー「表示」→「チャンネル表示」から戻せます）")
                : juce::String::fromUTF8 ("を通常表示に戻しました")),
            juce::dontSendNotification);
        saveAutosaveNow(); // 表示状態も設定として残す
    }

    // ストリップ右クリック(v0.64.2 たみ指定): 最小化/非表示/通常へ。
    void showStripContextMenu (int c, juce::Point<int> screenPos)
    {
        if (c < 0 || c >= channelCount()) return;
        selectChannel (c);
        auto& ch = channels[(size_t) c];
        juce::PopupMenu menu;
        menu.addSectionHeader (
            (ch.nameEditor.getText().isNotEmpty() ? ch.nameEditor.getText()
                                                  : "ch" + juce::String (c + 1))
            + juce::String::fromUTF8 ("（音はそのまま）"));
        menu.addItem (1, juce::String::fromUTF8 ("通常表示"),
                      true, ch.stripDisplay == 0);
        menu.addItem (2, juce::String::fromUTF8 ("最小化（細くする）"),
                      true, ch.stripDisplay == 1);
        menu.addItem (3, juce::String::fromUTF8 ("非表示にする"),
                      true, ch.stripDisplay == 2);
        menu.addSeparator();
        // ストリップ並べ替え(v0.64.5 たみ指定): 隣と入れ替える
        menu.addItem (6, juce::String::fromUTF8 (verticalLayout ? "上へ移動（並べ替え）" : "左へ移動（並べ替え）"),
                      c > 0);
        menu.addItem (7, juce::String::fromUTF8 (verticalLayout ? "下へ移動（並べ替え）" : "右へ移動（並べ替え）"),
                      c + 1 < channelCount());
        menu.addSeparator();
        menu.addItem (4, juce::String::fromUTF8 ("設定を開く（入力・耳/送り・同期）"));
        menu.addItem (5, juce::String::fromUTF8 ("FX+を開く"));
        menu.showMenuAsync (juce::PopupMenu::Options()
                                .withTargetScreenArea ({ screenPos.x, screenPos.y, 1, 1 }),
                            [this, c] (int result)
                            {
                                if (c < 0 || c >= channelCount()) return;
                                if (result >= 1 && result <= 3)
                                    setStripDisplay (c, result - 1);
                                else if (result == 4) openChannelSettings (c);
                                else if (result == 5) openFxWindow (c);
                                else if (result == 6) moveChannelAdjacent (c, -1);
                                else if (result == 7) moveChannelAdjacent (c, +1);
                            });
    }

    // ストリップ並べ替え(v0.64.5 たみ指定): 隣のchと内容を入れ替える。
    // 部品は固定なので、削除時の詰め替えと同じ方式で内容だけ移す。
    // ch番号を指す参照(ダッキング/同期主軸/BEEP対象/保持中VST/仮ID/
    // 選択中ch)も一緒に入れ替え、音の行き先がずれないようにする。
    void moveChannelAdjacent (int c, int delta)
    {
        const int n = channelCount();
        const int d = c + delta;
        if (c < 0 || c >= n || d < 0 || d >= n) return;
        closeBeepEditors();
        for (auto& win : settingsWindows) win.reset();
        quickEditWindow.reset();
        if (fxWindow != nullptr) fxWindow->setVisible (false);

        struct Snap
        {
            int stripDisplay = 0;
            juce::String name, desiredType, desiredName;
            bool fileInput = false;
            int inputSource = 0, inputBoxId = 1;
            double inGain = 0, stream = 1, talkback = 0, pan = 0, vc = 1;
            float inGainDb = 0, streamGain = 1, talkbackGain = 0, panValue = 0, vcGain = 1;
            bool direct = false, solo = false;
            bool busMuted[3] = { false, false, false }; // レイヤー別M(v0.64.6)
            float lastVcL = 0, lastVcR = 0, lastStreamL = 0, lastStreamR = 0;
            int talkbackTap = 1;
            double syncTrim = 0; float syncTrimMs = 0, syncBaseMs = 0;
            float lastInGain = 1, fxFade = 1, lastOutL = 0, lastOutR = 0;
            float detectPeak = 0, meterPeak = 0;
            std::vector<std::unique_ptr<PluginSlot>> chain;
            std::array<std::vector<std::unique_ptr<PluginSlot>>, 3> busChains;
        };
        auto take = [] (ChannelStrip& ch)
        {
            Snap sn;
            sn.stripDisplay = ch.stripDisplay;
            sn.name = ch.nameEditor.getText();
            sn.desiredType = ch.desiredType; sn.desiredName = ch.desiredName;
            sn.fileInput = ch.fileInput.load();
            sn.inputSource = ch.inputSource.load();
            sn.inputBoxId = ch.inputBox.getSelectedId();
            sn.inGain = ch.inGainSlider.getValue(); sn.inGainDb = ch.inGainDb.load();
            sn.stream = ch.streamSlider.getValue(); sn.streamGain = ch.streamGain.load();
            sn.talkback = ch.talkbackSlider.getValue(); sn.talkbackGain = ch.talkbackGain.load();
            sn.pan = ch.panSlider.getValue(); sn.panValue = ch.panValue.load();
            sn.vc = ch.vcSlider.getValue(); sn.vcGain = ch.vcGain.load();
            sn.direct = ch.direct.load(); sn.solo = ch.solo.load();
            for (int b = 0; b < 3; ++b) sn.busMuted[b] = ch.busMutedAt (b);
            sn.lastVcL = ch.lastVcL.load(); sn.lastVcR = ch.lastVcR.load();
            sn.lastStreamL = ch.lastStreamL.load(); sn.lastStreamR = ch.lastStreamR.load();
            sn.talkbackTap = ch.talkbackTap.load();
            sn.syncTrim = ch.syncTrimSlider.getValue();
            sn.syncTrimMs = ch.syncTrimMs.load(); sn.syncBaseMs = ch.syncBaseMs.load();
            sn.lastInGain = ch.lastInGain.load(); sn.fxFade = ch.fxFade.load();
            sn.lastOutL = ch.lastOutL.load(); sn.lastOutR = ch.lastOutR.load();
            sn.detectPeak = ch.detectPeak.load(); sn.meterPeak = ch.meterPeak.load();
            sn.chain = std::move (ch.chain);
            sn.busChains = std::move (ch.busChains); // バス別FXも内容と一緒に移す(v0.64.5)
            return sn;
        };
        auto put = [] (ChannelStrip& ch, Snap&& sn)
        {
            ch.stripDisplay = sn.stripDisplay;
            ch.nameEditor.setText (sn.name, false);
            ch.desiredType = sn.desiredType; ch.desiredName = sn.desiredName;
            ch.fileInput.store (sn.fileInput);
            ch.inputSource.store (sn.inputSource);
            ch.inputBox.setSelectedId (sn.inputBoxId, juce::dontSendNotification);
            ch.inGainSlider.setValue (sn.inGain, juce::dontSendNotification);
            ch.inGainDb.store (sn.inGainDb);
            ch.streamSlider.setValue (sn.stream, juce::dontSendNotification);
            ch.streamGain.store (sn.streamGain);
            ch.talkbackSlider.setValue (sn.talkback, juce::dontSendNotification);
            ch.talkbackGain.store (sn.talkbackGain);
            ch.panSlider.setValue (sn.pan, juce::dontSendNotification);
            ch.panValue.store (sn.panValue);
            ch.vcSlider.setValue (sn.vc, juce::dontSendNotification);
            ch.vcGain.store (sn.vcGain);
            ch.direct.store (sn.direct);
            ch.directButton.setToggleState (sn.direct, juce::dontSendNotification);
            for (int b = 0; b < 3; ++b)
                ch.busMuted[(size_t) b].store (sn.busMuted[b]);
            ch.solo.store (sn.solo);
            // Mボタン表示は並べ替え後のrefreshChannelVisibilityで
            // 選択中レイヤーへ合わせ直す(v0.64.6)。
            ch.soloButton.setToggleState (sn.solo, juce::dontSendNotification);
            ch.lastVcL.store (sn.lastVcL); ch.lastVcR.store (sn.lastVcR);
            ch.lastStreamL.store (sn.lastStreamL); ch.lastStreamR.store (sn.lastStreamR);
            ch.talkbackTap.store (sn.talkbackTap);
            ch.talkbackTapBox.setSelectedId (sn.talkbackTap + 1, juce::dontSendNotification);
            ch.syncTrimSlider.setValue (sn.syncTrim, juce::dontSendNotification);
            ch.syncTrimMs.store (sn.syncTrimMs); ch.syncBaseMs.store (sn.syncBaseMs);
            // 遅延線はUIから直接resetしない(v0.64.5監査: 音声側process()と
            // 競合)。予約を立て、音声側が通す直前に空にして寄せ直す。
            ch.syncResetPending.store (true);
            ch.syncSnapPending.store (true);
            ch.lastTbL.store (0.0f); ch.lastTbR.store (0.0f);
            ch.lastInGain.store (sn.lastInGain); ch.fxFade.store (sn.fxFade);
            ch.lastOutL.store (sn.lastOutL); ch.lastOutR.store (sn.lastOutR);
            ch.detectPeak.store (sn.detectPeak); ch.meterPeak.store (sn.meterPeak);
            ch.chain = std::move (sn.chain);
            ch.busChains = std::move (sn.busChains);
        };

        // 入力の開き直しは対象chと、その入力を共用しているchだけ
        // (v0.64.5監査)。無関係chは閉じない。閉じている間feed=-1で
        // メイン入力が流れ込まないよう、対象+共用chへゲートを掛けて
        // 無音にし、開き直し後に必ず外す(失敗時も外す)。
        bool affected[maxChannels] = {};
        affected[c] = affected[d] = true;
        for (int i = 0; i < n; ++i)
            if (feedForChannel[i].load() == c || feedForChannel[i].load() == d)
                affected[i] = true; // 共用先が閉じると巻き込まれるch
        struct GateGuard
        {
            MainComponent& owner; const bool* affected;
            GateGuard (MainComponent& o, const bool* a) : owner (o), affected (a) {}
            ~GateGuard()
            {
                for (int i = 0; i < maxChannels; ++i)
                    if (affected[i])
                        owner.channels[(size_t) i].swapGate.store (false);
            }
        } gateGuard { *this, affected };
        for (int i = 0; i < n; ++i)
            if (affected[i]) channels[(size_t) i].swapGate.store (true);
        closeExternalInput (c);
        closeExternalInput (d);
        {
            const juce::ScopedLock lock (chainLock);
            auto a = take (channels[(size_t) c]);
            auto b = take (channels[(size_t) d]);
            put (channels[(size_t) c], std::move (b));
            put (channels[(size_t) d], std::move (a));
        }
        std::swap (selectedChoice[c], selectedChoice[d]);
        std::swap (openedIdentity[c], openedIdentity[d]);
        std::swap (inputStatus[c], inputStatus[d]);
        auto swapRef = [c, d] (int v) { return v == c ? d : v == d ? c : v; };
        duckSource.store (swapRef (duckSource.load()));
        duckTarget.store (swapRef (duckTarget.load()));
        syncMaster.store (swapRef (syncMaster.load()));
        if (fxChannel == c) fxChannel = d; else if (fxChannel == d) fxChannel = c;
        spectrumChannel.store (swapRef (spectrumChannel.load()));
        for (auto& k : preservedFailedFx) k.channel = swapRef (k.channel);
        for (auto& def : quickButtons)
            for (int& id : def.targetIds)
                if (id < 0)
                {
                    int pc, pb, pp;
                    decodePreservedId (id, pc, pb, pp);
                    id = preservedId (swapRef (pc), pb, pp);
                }
        for (int i = 0; i < n; ++i)
            for (int target = 0; target < 4; ++target)
                for (auto& slot : chainOf (channels[(size_t) i], target))
                    if (slot->kind == SlotKind::beep)
                    {
                        const int t = (int) std::round (slot->params[2].load());
                        if (t >= 2) slot->params[2].store ((float) (swapRef (t - 2) + 2));
                    }
        rebuildDuckBoxes();
        rebuildSyncBoxes();
        refreshChannelVisibility();
        populateInputDevices (false);
        // 対象chを先に開き、共用chは後で共用し直す。救済ループに
        // 任せると共用chが先に同じデバイスを開こうとして失敗し、
        // メイン入力へ落ちたままになることがある(v0.64.5監査)。
        suppressInputRescue = true;
        applyInputSelection (c);
        applyInputSelection (d);
        for (int i = 0; i < n; ++i)
            if (affected[i] && i != c && i != d)
                applyInputSelection (i); // 共用していたchを開き直す
        suppressInputRescue = false;
        updateSoloStatus();
        chainList.updateContent();
        chainList.deselectAllRows();
        refreshQuick();
        resized();
        repaint();
        selectChannel (d);
        soloStatusLabel.setColour (juce::Label::textColourId, ui::muted);
        soloStatusLabel.setText (channels[(size_t) d].nameEditor.getText()
                                     + juce::String::fromUTF8 ("を移動しました（音・FX・送り量はそのまま）"),
                                 juce::dontSendNotification);
        saveAutosaveNow();
    }

    // ストリップを初期状態へ戻す（追加時・削除で空いた末尾用）
    void resetChannelDefaults (int c)
    {
        auto& ch = channels[(size_t) c];
        {
            const juce::ScopedLock lock (chainLock);
            ch.chain.clear();
            for (auto& bc : ch.busChains) bc.clear(); // バス別FXも初期化(v0.64.5)
        }
        ch.stripDisplay = 0; // 追加・空き末尾は通常表示から(v0.64.2)
        ch.nameEditor.setText ("ch" + juce::String (c + 1), false);
        ch.desiredType.clear();
        ch.desiredName.clear();
        ch.fileInput.store (false); // v0.39
        ch.inputSource.store (0);
        ch.inputBox.setSelectedId (1, juce::dontSendNotification);
        auto setSlider = [] (juce::Slider& sl, std::atomic<float>& target, double v)
        {
            sl.setValue (v, juce::dontSendNotification);
            target.store ((float) sl.getValue());
        };
        setSlider (ch.inGainSlider, ch.inGainDb, 0.0);
        setSlider (ch.streamSlider, ch.streamGain, 1.0);
        setSlider (ch.talkbackSlider, ch.talkbackGain, 0.0);
        setSlider (ch.panSlider, ch.panValue, 0.0);
        setSlider (ch.vcSlider, ch.vcGain, 1.0); // VC送り(v0.34)
        ch.direct.store (false);
        ch.directButton.setToggleState (false, juce::dontSendNotification);
        ch.lastVcL.store (0.0f); ch.lastVcR.store (0.0f);
        ch.lastStreamL.store (0.0f); ch.lastStreamR.store (0.0f);
        ch.setAllBusMuted (false); // 初期化は全バスM解除(v0.64.6)。追加時は呼び側で全バスMにする
        ch.solo.store (false);
        ch.muteButton.setToggleState (false, juce::dontSendNotification);
        ch.soloButton.setToggleState (false, juce::dontSendNotification);
        ch.meterPeak.store (0.0f);
        // トークバック取り出し・同期も初期状態へ(v0.32)
        ch.talkbackTap.store (1);
        ch.talkbackTapBox.setSelectedId (2, juce::dontSendNotification);
        setSlider (ch.syncTrimSlider, ch.syncTrimMs, 0.0);
        ch.syncBaseMs.store (0.0f);
        ch.syncAppliedMs.store (0.0f);
        ch.syncSnapPending.store (false);
        ch.syncResetPending.store (true); // 遅延線は音声側で空にする(v0.64.5監査)
        ch.swapGate.store (false);
        ch.lastTbL.store (0.0f); ch.lastTbR.store (0.0f);
        // 前に使っていた時の平滑化ゲインを持ち越さない(v0.29.1)
        ch.lastInGain.store (1.0f);
        ch.fxFade.store (1.0f);
        ch.lastOutL.store (0.0f); ch.lastOutR.store (0.0f);
        ch.detectPeak.store (0.0f);
        selectedChoice[c] = -1;
        openedIdentity[c].clear();
        inputStatus[c] = juce::String::fromUTF8 ("メイン入力");
    }

    // BEEP編集窓のミュート対象は開いた時のチャンネル数で固定されるため、
    // 増減したら閉じて開き直してもらう(v0.29.1。表示と実際の対象のずれ防止)
    void closeBeepEditors()
    {
        for (auto& ch : channels)
            for (int target = 0; target < 4; ++target)
                for (auto& slot : chainOf (ch, target))
                    if (slot->kind == SlotKind::beep)
                        slot->builtinEditor.reset();
    }

    void addChannel()
    {
        const int n = channelCount();
        if (n >= maxChannels) return;
        closeBeepEditors();
        resetChannelDefaults (n);
        // 新chは全バスM中で開始する(v0.29.1、v0.64.6で全バス明示)。
        // 初期入力はメインIN1・配信へ1.0なので、そのままだとch1の声が
        // 二重になって急に大きくなる。耳/配/VCどのレイヤーで見ても
        // M点灯から始まり、使うレイヤーごとにMを外す。
        channels[(size_t) n].setAllBusMuted (true);
        numChannels.store (n + 1);
        rebuildDuckBoxes();
        rebuildSyncBoxes();
        refreshChannelVisibility();
        populateInputDevices (true); // アプリ再起動等でPIDが変わっていたら繋ぎ直す(v0.30.1)
        applyInputSelection (n);
        updateSoloStatus();
        resized();
        // 追加したストリップが見える位置までスクロール(v0.38)
        stripsViewport.setViewPosition (
            verticalLayout ? 0 : stripsContent.getWidth(),
            verticalLayout ? stripsContent.getHeight() : 0);
        selectChannel (n);
        soloStatusLabel.setText (juce::String::fromUTF8 ("ch") + juce::String (n + 1)
                                     + juce::String::fromUTF8 ("を追加しました（全バスM中で開始。入力を選んで、使うレイヤーごとにMを外してください）"),
                                 juce::dontSendNotification);
    }

    void removeChannel (int c)
    {
        const int n = channelCount();
        if (n <= 1 || c < 0 || c >= n) return;
        // 対象が入れ替わる窓は閉じる
        closeBeepEditors();
        for (auto& win : settingsWindows) win.reset();
        quickEditWindow.reset();
        if (fxWindow != nullptr) fxWindow->setVisible (false);
        // 削除chのFXを指すクイックボタン対象を外す（ボタン自体は残す）
        std::vector<int> removedIds;
        for (int target = 0; target < 4; ++target)
            for (auto& slot : chainOf (channels[(size_t) c], target))
                removedIds.push_back (slot->id);
        for (auto& def : quickButtons)
        {
            def.targetIds.erase (std::remove_if (def.targetIds.begin(), def.targetIds.end(),
                [&removedIds] (int id)
                { return std::find (removedIds.begin(), removedIds.end(), id) != removedIds.end(); }),
                def.targetIds.end());
            // 保持中VSTへの仮ID(負値)も詰める(v0.29.1)
            std::vector<int> remapped;
            for (int id : def.targetIds)
            {
                if (id >= 0) { remapped.push_back (id); continue; }
                int pc, pb, pp;
                decodePreservedId (id, pc, pb, pp);
                if (pc == c) continue;
                remapped.push_back (preservedId (pc > c ? pc - 1 : pc, pb, pp));
            }
            def.targetIds = std::move (remapped);
        }
        // 保持中の失敗VSTも詰める
        preservedFailedFx.erase (std::remove_if (preservedFailedFx.begin(), preservedFailedFx.end(),
            [c] (const PreservedFailedFx& k) { return k.channel == c; }),
            preservedFailedFx.end());
        for (auto& k : preservedFailedFx) if (k.channel > c) --k.channel;
        // BEEPミュート対象のch指定を詰める（削除ch指定は「自分のchだけ」へ）
        for (int i = 0; i < n; ++i)
        {
            if (i == c) continue;
            for (int target = 0; target < 4; ++target)
            for (auto& slot : chainOf (channels[(size_t) i], target))
                if (slot->kind == SlotKind::beep)
                {
                    const int t = (int) std::round (slot->params[2].load());
                    if (t >= 2)
                    {
                        const int tc = t - 2;
                        slot->params[2].store (tc == c ? 0.0f
                                               : tc > c ? (float) (t - 1) : (float) t);
                    }
                }
        }
        // ダッキングの主軸/下げる側を詰める
        auto remapDuck = [c, n] (int v)
        {
            if (v == c) return 0;
            return v > c ? v - 1 : juce::jmin (v, n - 2);
        };
        duckSource.store (remapDuck (duckSource.load()));
        duckTarget.store (remapDuck (duckTarget.load()));
        syncMaster.store (remapDuck (syncMaster.load())); // 同期の主軸も詰める(v0.32)
        // 別デバイス入力は一旦全部閉じて、詰めた後に開き直す。
        // 先に数を減らし、音声側が末尾ストリップを使わないようにする。
        numChannels.store (n - 1);
        for (int i = 0; i < maxChannels; ++i) closeExternalInput (i);
        // 後ろのチャンネル内容を前へ詰める（部品は固定、内容だけ移す）
        for (int i = c; i + 1 < n; ++i)
        {
            auto& dst = channels[(size_t) i];
            auto& src = channels[(size_t) i + 1];
            dst.stripDisplay = src.stripDisplay; // 表示状態も内容と一緒に移す(v0.64.2)
            dst.nameEditor.setText (src.nameEditor.getText(), false);
            dst.desiredType = src.desiredType;
            dst.desiredName = src.desiredName;
            dst.fileInput.store (src.fileInput.load()); // v0.39
            dst.inputSource.store (src.inputSource.load());
            dst.inputBox.setSelectedId (src.inputBox.getSelectedId(), juce::dontSendNotification);
            auto copySlider = [] (juce::Slider& d, std::atomic<float>& dt,
                                  juce::Slider& s2, std::atomic<float>& st)
            {
                d.setValue (s2.getValue(), juce::dontSendNotification);
                dt.store (st.load());
            };
            copySlider (dst.inGainSlider, dst.inGainDb, src.inGainSlider, src.inGainDb);
            copySlider (dst.streamSlider, dst.streamGain, src.streamSlider, src.streamGain);
            copySlider (dst.talkbackSlider, dst.talkbackGain, src.talkbackSlider, src.talkbackGain);
            copySlider (dst.panSlider, dst.panValue, src.panSlider, src.panValue);
            copySlider (dst.vcSlider, dst.vcGain, src.vcSlider, src.vcGain); // v0.34
            dst.direct.store (src.direct.load());
            dst.directButton.setToggleState (src.direct.load(), juce::dontSendNotification);
            dst.lastVcL.store (src.lastVcL.load());
            dst.lastVcR.store (src.lastVcR.load());
            dst.lastStreamL.store (src.lastStreamL.load());
            dst.lastStreamR.store (src.lastStreamR.load());
            // トークバック取り出し・同期設定も内容と一緒に移す(v0.32)。
            // 遅延線の中身は別chの音なので移さずリセットする（残響の混入防止）。
            dst.talkbackTap.store (src.talkbackTap.load());
            dst.talkbackTapBox.setSelectedId (src.talkbackTap.load() + 1,
                                              juce::dontSendNotification);
            copySlider (dst.syncTrimSlider, dst.syncTrimMs, src.syncTrimSlider, src.syncTrimMs);
            dst.syncBaseMs.store (src.syncBaseMs.load());
            dst.syncSnapPending.store (true);
            dst.syncResetPending.store (true); // 遅延線は音声側で空にする(v0.64.5監査)
            dst.lastTbL.store (0.0f); dst.lastTbR.store (0.0f);
            for (int b = 0; b < 3; ++b) // レイヤー別Mも内容と一緒に詰める(v0.64.6)
                dst.busMuted[(size_t) b].store (src.busMutedAt (b));
            dst.solo.store (src.solo.load());
            // Mボタン表示は削除後のrefreshChannelVisibilityで合わせ直す。
            dst.soloButton.setToggleState (src.solo.load(), juce::dontSendNotification);
            // 平滑化ゲインも内容と一緒に移す(v0.29.1。移さないと詰めた先の
            // 旧ゲインから1ブロックだけ音量が跳ねる)
            dst.lastInGain.store (src.lastInGain.load());
            dst.fxFade.store (src.fxFade.load());
            dst.lastOutL.store (src.lastOutL.load());
            dst.lastOutR.store (src.lastOutR.load());
            dst.detectPeak.store (src.detectPeak.load());
            dst.meterPeak.store (src.meterPeak.load());
            const juce::ScopedLock lock (chainLock);
            dst.chain = std::move (src.chain);
            dst.busChains = std::move (src.busChains); // バス別FXも詰める(v0.64.5)
        }
        resetChannelDefaults (n - 1);
        // 選択中チャンネルも詰める(v0.29.1)。手前を消した時にFX一覧・
        // スペアナが無言で別チャンネルへ移らないようにする。
        if (c < fxChannel) --fxChannel;
        if (fxChannel >= n - 1) fxChannel = juce::jmax (0, n - 2);
        {
            int sp = spectrumChannel.load();
            if (c < sp) --sp;
            spectrumChannel.store (juce::jlimit (0, n - 2, sp));
        }
        ensureFxChannelVisible(); // 詰めた先が非表示chなら対象を寄せる(v0.64.2)
        rebuildDuckBoxes();
        rebuildSyncBoxes();
        refreshChannelVisibility();
        populateInputDevices (false);
        for (int i = 0; i < channelCount(); ++i) applyInputSelection (i);
        updateSoloStatus();
        chainList.updateContent();
        chainList.deselectAllRows();
        refreshQuick();
        resized();
        repaint();
    }


    void prepareToPlay (int samplesPerBlock, double sampleRate) override
    {
        currentBlockSize = samplesPerBlock;
        currentSampleRate = sampleRate;
        spectrum.sampleRate.store (sampleRate);
        monitorSpectrum.sampleRate.store (sampleRate); // v0.52
        for (auto& ch : biquadState) for (auto& st : ch) st = {};
        for (auto* buf : { &inBuf, &mixBuf, &earBuf, &streamBuf, &vcBuf, &fileBuf })
            buf->setSize (2, juce::jmax (1, samplesPerBlock), false, false, true); // fileBufも事前確保(v0.39.1)
        monitorSpecBuf.setSize (1, juce::jmax (1, samplesPerBlock), false, false, true);
        apoVcSender.prepare (samplesPerBlock, sampleRate); // v0.61 事前確保
        obsStreamSender.prepare (samplesPerBlock, sampleRate); // v0.63
        for (auto& buf : feedSumBufs)
            buf.setSize (2, juce::jmax (1, samplesPerBlock), false, false, true);
        for (auto& buf : chanBufs)
            buf.setSize (2, juce::jmax (1, samplesPerBlock), false, false, true);
        for (auto* bufs : { &preBufs, &tbBufs, &wetBufs, &tmpBufs })
            for (auto& buf : *bufs)
                buf.setSize (2, juce::jmax (1, samplesPerBlock), false, false, true);
        for (auto& perBus : busChanBufs)
            for (auto& buf : perBus)
                buf.setSize (2, juce::jmax (1, samplesPerBlock), false, false, true);
        // デバイス切替で古い音が遅延線に残らないようにする(v0.32)。
        // 遅延量は次のブロックでクロスフェードして再適用される。
        // reset自体は音声側に任せる(v0.64.5監査)。
        for (auto& ch : channels)
        {
            ch.syncResetPending.store (true);
            ch.syncSnapPending.store (true);
        }
        for (auto& buf : extBufs)
            buf.setSize (2, juce::jmax (8192, samplesPerBlock), false, false, true);
        for (auto& feed : feeds) feed.flushPending.store (true);
        const juce::ScopedLock lock (chainLock);
        for (auto& ch : channels)
            for (int target = 0; target < 4; ++target)
                for (auto& slot : chainOf (ch, target))
                    if (slot->plugin != nullptr)
                    {
                        slot->plugin->setPlayConfigDetails (2, 2, sampleRate, samplesPerBlock);
                        slot->plugin->prepareToPlay (sampleRate, samplesPerBlock);
                    }
    }


    void processBuiltin (PluginSlot& slot, juce::AudioBuffer<float>& view, int ownChannel = 0)
    {
        const double sr = currentSampleRate > 0 ? currentSampleRate : 48000.0;
        const int num = view.getNumSamples();
        auto p = [&slot] (int i) { return slot.params[(size_t) i].load(); };
        if (slot.kind == SlotKind::gain)
        {
            view.applyGain (juce::Decibels::decibelsToGain (p (0)));
            return;
        }
        if (slot.kind == SlotKind::eq)
        {
            // params[0]=ローカットHz, [1..8]=62..8kゲイン, [9]=ハイカットHz
            std::array<BiquadCoeffs, 10> cf;
            auto make = [sr] (double freq, double gainDb, double q, int type)
            {
                const double w = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.45, freq) / sr;
                const double alpha = std::sin (w) / (2.0 * q);
                const double cw = std::cos (w);
                const double A = std::pow (10.0, gainDb / 40.0);
                double b0,b1,b2,a0,a1,a2;
                if (type == 1)      { b0=(1+cw)/2; b1=-(1+cw); b2=(1+cw)/2; a0=1+alpha; a1=-2*cw; a2=1-alpha; }
                else if (type == 2) { b0=(1-cw)/2; b1=(1-cw);  b2=(1-cw)/2; a0=1+alpha; a1=-2*cw; a2=1-alpha; }
                else { b0=1+alpha*A; b1=-2*cw; b2=1-alpha*A; a0=1+alpha/A; a1=-2*cw; a2=1-alpha/A; }
                return BiquadCoeffs { (float)(b0/a0), (float)(b1/a0), (float)(b2/a0), (float)(a1/a0), (float)(a2/a0) };
            };
            // params: band*3 = freq/gain/Q, [30]=LC mode, [31]=HC mode, [32]=slope
            const int stages = p (32) < 0.5f ? 1 : (p (32) < 1.5f ? 2 : 4);
            for (int b = 0; b < 10; ++b)
            {
                const float freq = p (b * 3), gain = p (b * 3 + 1), q = juce::jmax (0.3f, p (b * 3 + 2));
                int type = 0;
                if (b == 0 && p (30) < 0.5f) type = 1;
                if (b == 9 && p (31) < 0.5f) type = 2;
                cf[(size_t) b] = make (freq, gain, q, type);
            }
            const bool lcSlope = p (30) < 0.5f, hcSlope = p (31) < 0.5f; // v0.33: atomic読みを外へ
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* d = view.getWritePointer (ch);
                for (int i = 0; i < num; ++i)
                {
                    float y = d[i];
                    for (int b = 0; b < 10; ++b)
                    {
                        const int reps = ((b == 0 && lcSlope) || (b == 9 && hcSlope)) ? stages : 1;
                        for (int r = 0; r < reps; ++r)
                        {
                            auto& st = slot.bqState[(size_t) ch][(size_t) (b * 3 + r % 3)];
                            const float out = cf[(size_t) b].b0 * y + cf[(size_t) b].b1 * st.x1
                                + cf[(size_t) b].b2 * st.x2 - cf[(size_t) b].a1 * st.y1 - cf[(size_t) b].a2 * st.y2;
                            st.x2 = st.x1; st.x1 = y; st.y2 = st.y1; st.y1 = out; y = out;
                        }
                    }
                    d[i] = y;
                }
            }
            return;
        }
        if (slot.kind == SlotKind::noise)
        {
            // 低遅延ノイズ抑制: ノイズフロアをゆっくり追跡し、SNRで柔らかく下げる
            const float amount = juce::jlimit (0.0f, 1.0f, p (0) / 100.0f);
            // v0.33: 係数はブロック内定数なのでサンプル毎のexpを外へ
            const float floorFast = std::exp (-1.0f / (0.3f * (float) sr));
            const float floorMid  = std::exp (-1.0f / (2.0f * (float) sr));
            const float floorSlow = std::exp (-1.0f / (180.0f * (float) sr));
            const float envAtk = std::exp (-1.0f / (0.005f * (float) sr));
            const float envRel = std::exp (-1.0f / (0.100f * (float) sr));
            const float gc = std::exp (-1.0f / (0.020f * (float) sr));
            for (int i = 0; i < num; ++i)
            {
                float x[2] = { view.getSample (0, i), view.getSample (1, i) };
                const float level = juce::jmax (std::abs (x[0]), std::abs (x[1]));
                // 声が入っている間にフロアを速く上げると、持続音そのものを
                // ノイズと誤認して数秒で声を沈めてしまう。静かな時だけ素早く
                // 学習し、大きい音の間はほぼ保持する（環境ノイズ自体の
                // 変化には数分スケールでゆっくり追従）。
                const float coeff = level < slot.noiseFloor ? floorFast
                                  : level < slot.noiseFloor * 3.0f ? floorMid
                                  : floorSlow;
                slot.noiseFloor = juce::jlimit (1.0e-5f, 0.5f,
                    coeff * slot.noiseFloor + (1.0f - coeff) * level);
                const float ec = level > slot.env ? envAtk : envRel;
                slot.env = ec * slot.env + (1.0f - ec) * level;
                const float snr = slot.env / juce::jmax (slot.noiseFloor * 2.0f, 1.0e-6f);
                const float target = juce::jlimit (0.0f, 1.0f, snr * snr / (1.0f + snr * snr));
                const float gTarget = 1.0f - amount * (1.0f - target);
                slot.smoothedGain = gc * slot.smoothedGain + (1.0f - gc) * gTarget;
                view.setSample (0, i, x[0] * slot.smoothedGain);
                view.setSample (1, i, x[1] * slot.smoothedGain);
            }
            return;
        }
        if (slot.kind == SlotKind::deesser)
        {
            // params[0]=強さ% [1]=ターゲット周波数(歯擦音中心,初期4.5kHz)
            // [2]=保護周波数(これより下は落とさない音痩せ対策,初期3kHz) [3]=閾値dB(初期-48)
            const float amount = juce::jlimit (0.0f, 1.0f, p (0) / 100.0f);
            const float freq = juce::jlimit (3000.0f, 7000.0f, p (1) > 0 ? p (1) : 4500.0f);
            const float protect = juce::jlimit (2000.0f, 5000.0f, p (2) > 0 ? p (2) : 3000.0f);
            const float w = 2.0f * juce::MathConstants<float>::pi * freq / (float) sr;
            const float alpha = std::sin (w) / (2.0f * 0.8f); // 広めの帯域でサ行を拾う
            const float cw = std::cos (w);
            const float b0 = alpha, a0 = 1.0f + alpha, a1 = -2.0f * cw, a2 = 1.0f - alpha;
            // 保護用ハイパス(引き算信号にだけかける)
            const float wp = 2.0f * juce::MathConstants<float>::pi * protect / (float) sr;
            const float alphap = std::sin (wp) / (2.0f * 0.7071f);
            const float cwp = std::cos (wp);
            const float hpB0 = (1.0f + cwp) * 0.5f, hpB1 = -(1.0f + cwp), hpB2 = (1.0f + cwp) * 0.5f;
            const float hpA0 = 1.0f + alphap, hpA1 = -2.0f * cwp, hpA2 = 1.0f - alphap;
            // v0.33: 係数・閾値はブロック内定数
            const float ac = std::exp (-1.0f / (0.002f * (float) sr));
            const float rc = std::exp (-1.0f / (0.060f * (float) sr));
            const float thDb = juce::jlimit (-60.0f, -10.0f, p (3) != 0.0f ? p (3) : -48.0f);
            const float thLin = juce::Decibels::decibelsToGain (thDb);
            for (int i = 0; i < num; ++i)
            {
                float band[2];
                for (int ch = 0; ch < 2; ++ch)
                {
                    auto& st = slot.bqState[(size_t) ch][0];
                    const float x = view.getSample (ch, i);
                    band[ch] = (b0 * x - b0 * st.x2 - a1 * st.y1 - a2 * st.y2) / a0;
                    st.x2 = st.x1; st.x1 = x; st.y2 = st.y1; st.y1 = band[ch];
                }
                const float level = juce::jmax (std::abs (band[0]), std::abs (band[1]));
                slot.env = level > slot.env ? ac * slot.env + (1-ac) * level
                                            : rc * slot.env + (1-rc) * level;
                const float reduction = juce::jlimit (0.0f, 0.98f,
                    amount * juce::jmax (0.0f, slot.env - thLin) * 130.0f); // v0.19: 効き半分
                for (int ch = 0; ch < 2; ++ch)
                {
                    auto& hs = slot.bqState[(size_t) ch][1];
                    const float sub = band[ch] * reduction;
                    const float hpOut = (hpB0 * sub + hpB1 * hs.x1 + hpB2 * hs.x2
                                         - hpA1 * hs.y1 - hpA2 * hs.y2) / hpA0;
                    hs.x2 = hs.x1; hs.x1 = sub; hs.y2 = hs.y1; hs.y1 = hpOut;
                    view.setSample (ch, i, view.getSample (ch, i) - hpOut);
                }
            }
            return;
        }
        if (slot.kind == SlotKind::delay)
        {
            const int maxDelay = (int) (sr * 2.0);
            for (int ch = 0; ch < 2; ++ch)
                if ((int) slot.delayBuf[ch].size() != maxDelay)
                    slot.delayBuf[ch].assign ((size_t) maxDelay, 0.0f);
            slot.delayPos = juce::jlimit (0, maxDelay - 1, slot.delayPos);
            const int d = juce::jlimit (1, maxDelay - 1,
                (int) ((p (0) > 0 ? p (0) : 375.0f) * 0.001f * (float) sr));
            const float fb = juce::jlimit (0.0f, 0.85f, p (1) / 100.0f);
            const float mix = juce::jlimit (0.0f, 1.0f, p (2) / 100.0f);
            const float damp = juce::jlimit (0.0f, 1.0f, p (3) / 100.0f);
            const bool pingpong = p (4) > 0.5f;
            const float width = juce::jlimit (0.0f, 1.0f, p (5) / 100.0f);
            const int dtype = juce::jlimit (0, 2, (int) std::round (p (8))); // 0デジタル 1アナログ 2モジュレーション
            const float intensityRaw = juce::jlimit (0.0f, 1.0f, p (9) / 100.0f);
            const float intensity = std::sqrt (intensityRaw);
            for (int i = 0; i < num; ++i)
            {
                slot.lfoPhase += (0.6f + intensity * 1.4f) / (float) sr;
                if (slot.lfoPhase > 1.0f) slot.lfoPhase -= 1.0f;
                const float lfo = dtype == 2 ? std::sin (slot.lfoPhase * 2.0f * juce::MathConstants<float>::pi) : 0.0f; // v0.33
                float wetCh[2], dryCh[2];
                for (int ch = 0; ch < 2; ++ch)
                {
                    auto& buf = slot.delayBuf[ch];
                    const float modSamples = dtype == 2 ? lfo * (0.001f + intensity * 0.007f) * (float) sr : 0.0f;
                    const float readF = (float) slot.delayPos - (float) d + modSamples;
                    const int r0 = ((int) std::floor (readF) % maxDelay + maxDelay) % maxDelay;
                    const int r1 = (r0 + 1) % maxDelay;
                    const float frac = readF - std::floor (readF);
                    wetCh[ch] = buf[(size_t) r0] * (1.0f - frac) + buf[(size_t) r1] * frac;
                    dryCh[ch] = view.getSample (ch, i);
                }
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float fbIn = pingpong ? wetCh[1 - ch] : wetCh[ch];
                    const float dampEff = dtype == 1 ? juce::jlimit (0.0f, 1.0f, damp + intensity * 0.6f) : damp;
                    slot.combLp[ch][0] = fbIn * (1.0f - dampEff * 0.85f)
                                       + slot.combLp[ch][0] * dampEff * 0.85f;
                    float fbSig = slot.combLp[ch][0] * fb;
                    if (dtype == 1) fbSig = std::tanh (fbSig * (1.0f + intensity * 1.5f)) / (1.0f + intensity * 0.5f);
                    slot.delayBuf[ch][(size_t) slot.delayPos] = dryCh[ch] + fbSig;
                    const float wetOut = wetCh[ch] * width + wetCh[1 - ch] * (1.0f - width) * 0.5f;
                    view.setSample (ch, i, dryCh[ch] + wetOut * mix);
                }
                slot.delayPos = (slot.delayPos + 1) % maxDelay;
            }
            return;
        }
        if (slot.kind == SlotKind::reverb)
        {
            // FDNリバーブ: 長めの遅延線8本をフィードバック行列で混ぜ合わせる
            const float mix = juce::jlimit (0.0f, 1.0f, p (0) / 100.0f);
            const float decay = juce::jlimit (0.1f, 0.92f, p (1) / 100.0f);
            const float size = juce::jlimit (0.3f, 2.0f, (p (3) > 0 ? p (3) : 100.0f) / 100.0f);
            const float damp = juce::jlimit (0.0f, 1.0f, p (4) / 100.0f);
            const float width = juce::jlimit (0.0f, 1.0f, (p (5) > 0 ? p (5) : 100.0f) / 100.0f);
            const int rtype = juce::jlimit (0, 3, (int) std::round (p (6)));
            const float typeSize[4] = { 0.55f, 0.85f, 1.5f, 0.35f };   // ルーム/プレート/ホール/スプリング
            const float typeDecay[4] = { 0.8f, 1.0f, 1.15f, 0.75f };
            const float typeDamp[4] = { 0.55f, 0.3f, 0.45f, 0.7f };
            // 遅延線の長さ(ms) 互いに素っぽい値
            const float lineMs[8] = { 29.7f, 37.1f, 41.3f, 43.7f, 53.9f, 59.3f, 67.1f, 73.9f };
            int lineLen[8];
            for (int c = 0; c < 8; ++c)
            {
                const float rate = juce::jlimit (0.2f, 3.0f, (p (7) > 0 ? p (7) : 100.0f) / 100.0f);
                lineLen[c] = juce::jmax (128, (int) (lineMs[c] * 0.001f * size * typeSize[rtype] / rate * (float) sr));
                const int maxLen = juce::jmax (128, (int) (lineMs[c] * 0.001f * 2.0f * 1.5f / 0.2f * (float) sr) + 64);
                if ((int) slot.combBuf[0][c].size() < maxLen)
                    slot.combBuf[0][c].assign ((size_t) maxLen, 0.0f);
            }
            const float rt60 = 0.4f + decay * decay * 4.0f * typeDecay[rtype]; // 天井+25% // 秒
            float lineGain[8]; // v0.33: サンプル毎のpowをブロック先頭へ
            for (int c = 0; c < 8; ++c)
                lineGain[c] = std::pow (10.0f, -3.0f * (float) lineLen[c] / ((float) sr * rt60));
            const float dampEff = juce::jlimit (0.0f, 1.0f, 0.45f + damp * 0.45f + typeDamp[rtype] * 0.15f);
            for (int i = 0; i < num; ++i)
            {
                const float dryL = view.getSample (0, i);
                const float dryR = view.getSample (1, i);
                const float inMono = (dryL + dryR) * 0.5f;
                slot.lfoPhase += 0.35f / (float) sr;
                if (slot.lfoPhase > 1.0f) slot.lfoPhase -= 1.0f;
                float lineOut[8];
                for (int c = 0; c < 8; ++c)
                {
                    auto& buf = slot.combBuf[0][c];
                    const int len = lineLen[c];
                    const int bufLen = (int) buf.size();
                    const float mod = std::sin ((slot.lfoPhase + (float) c * 0.125f)
                        * 2.0f * juce::MathConstants<float>::pi) * 0.0006f * (float) sr;
                    // 書き込み位置から len サンプル前を読む。len で割った余りの位置を
                    // 前後にずらすと、負側で直前に書いた音を読んでしまうため、
                    // バッファ全体をリングとして使う。
                    const float readF = (float) slot.combPos[0][c] - (float) len + mod;
                    const int r0 = ((int) std::floor (readF) % bufLen + bufLen) % bufLen;
                    const int r1 = (r0 + 1) % bufLen;
                    const float frac = readF - std::floor (readF);
                    lineOut[c] = buf[(size_t) r0] * (1.0f - frac) + buf[(size_t) r1] * frac;
                }
                // Hadamard行列で混ぜ合わせ (1/sqrt(8) 正規化)。
                // v0.33: FWHTバタフライ化(64乗算+ビット数え→24加減算、結果は同一)
                float mixed[8];
                for (int c = 0; c < 8; ++c) mixed[c] = lineOut[c];
                for (int step = 1; step < 8; step <<= 1)
                    for (int base = 0; base < 8; base += step << 1)
                        for (int k = 0; k < step; ++k)
                        {
                            const float a = mixed[base + k];
                            const float b = mixed[base + k + step];
                            mixed[base + k] = a + b;
                            mixed[base + k + step] = a - b;
                        }
                for (int c = 0; c < 8; ++c) mixed[c] *= 0.35355f;
                float wetL = 0.0f, wetR = 0.0f;
                for (int c = 0; c < 8; ++c)
                {
                    auto& buf = slot.combBuf[0][c];
                    const int bufLen = (int) buf.size();
                    const int pos = slot.combPos[0][c] % bufLen;
                    const float g = lineGain[c];
                    slot.combLp[0][c] = mixed[c] * (1.0f - dampEff * 0.85f)
                                      + slot.combLp[0][c] * dampEff * 0.85f;
                    buf[(size_t) pos] = inMono * 0.35f + slot.combLp[0][c] * g;
                    slot.combPos[0][c] = (pos + 1) % bufLen;
                    if (c % 2 == 0) wetL += lineOut[c]; else wetR += lineOut[c];
                }
                wetL *= 0.25f; wetR *= 0.25f;
                const float mid = (wetL + wetR) * 0.5f;
                const float side = (wetL - wetR) * 0.5f * width;
                const float outL = mid + side, outR = mid - side;
                slot.wetLp[0] = outL * 0.22f + slot.wetLp[0] * 0.78f;
                slot.wetLp[1] = outR * 0.22f + slot.wetLp[1] * 0.78f;
                view.setSample (0, i, dryL * (1.0f - mix * 0.4f) + std::tanh (slot.wetLp[0] * 2.25f) * mix);
                view.setSample (1, i, dryR * (1.0f - mix * 0.4f) + std::tanh (slot.wetLp[1] * 2.25f) * mix);
            }
            return;
        }

        if (slot.kind == SlotKind::saturation)
        {
            // 低遅延サチュレーション: tanhの柔らかい歪みを原音に混ぜる。
            // 強さ0では原音そのまま（効き量も0になる）で、上げると
            // ドライブと混ぜ量が一緒に増える。出力は自動で補正して
            // ピークが跳ねないようにする（シミュレーション確認済み）。
            const float strength = juce::jlimit (0.0f, 1.0f, p (0) / 100.0f);
            const float mix = juce::jlimit (0.0f, 1.0f, (p (1) > 0 ? p (1) : 70.0f) / 100.0f);
            const float roundness = juce::jlimit (0.0f, 1.0f, p (2) / 100.0f);
            const float drive = 1.0f + 3.5f * strength * strength;
            const float makeup = std::pow (drive, -0.65f);
            const float blend = mix * juce::jlimit (0.0f, 1.0f, strength * 1.8f);
            // 丸さ: ウェット側だけ高音を少し落とす一極ローパス
            const float lpCoeff = 1.0f - roundness * 0.55f;
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* d = view.getWritePointer (ch);
                for (int i = 0; i < num; ++i)
                {
                    const float dry = d[i];
                    float wet = std::tanh (drive * dry) * makeup;
                    slot.wetLp[ch] = wet * lpCoeff + slot.wetLp[ch] * (1.0f - lpCoeff);
                    wet = slot.wetLp[ch];
                    d[i] = dry * (1.0f - blend) + wet * blend;
                }
            }
            return;
        }
        if (slot.kind == SlotKind::telephone)
        {
            // 電話ボイス: 帯域を絞ってモノ化し、少しざらつかせる。
            // クイックボタンでのON/OFF向き。ミックスを下げると原音と混ざる。
            const float lowHz = juce::jlimit (100.0f, 1000.0f, p (0) > 0 ? p (0) : 400.0f);
            const float highHz = juce::jlimit (juce::jmax (1000.0f, lowHz * 1.5f), 8000.0f,
                                               p (1) > 0 ? p (1) : 3400.0f);
            const float grit = juce::jlimit (0.0f, 1.0f, p (2) / 100.0f);
            const float mix = juce::jlimit (0.0f, 1.0f, (p (3) > 0 ? p (3) : 100.0f) / 100.0f);
            const float outGain = juce::Decibels::decibelsToGain (p (4));
            auto makeCoeffs = [sr] (double freq, bool highpass)
            {
                const double w = 2.0 * juce::MathConstants<double>::pi
                               * juce::jlimit (20.0, sr * 0.45, freq) / sr;
                const double alpha = std::sin (w) / (2.0 * 0.7071);
                const double cw = std::cos (w);
                double b0, b1, b2;
                if (highpass) { b0 = (1.0 + cw) / 2.0; b1 = -(1.0 + cw); b2 = (1.0 + cw) / 2.0; }
                else          { b0 = (1.0 - cw) / 2.0; b1 =  (1.0 - cw); b2 = (1.0 - cw) / 2.0; }
                const double a0 = 1.0 + alpha;
                return BiquadCoeffs { (float) (b0 / a0), (float) (b1 / a0), (float) (b2 / a0),
                                      (float) (-2.0 * cw / a0), (float) ((1.0 - alpha) / a0) };
            };
            const auto hp = makeCoeffs (lowHz, true);
            const auto lp = makeCoeffs (highHz, false);
            const float drive = 1.0f + grit * 3.0f;
            const float makeup = std::pow (drive, -0.65f);
            for (int i = 0; i < num; ++i)
            {
                const float dryL = view.getSample (0, i);
                const float dryR = view.getSample (1, i);
                float y = (dryL + dryR) * 0.5f; // 電話らしくモノ化
                // ローカット2段 + ハイカット2段 (bqState[0][0..3] を使う)
                const BiquadCoeffs stages[4] = { hp, hp, lp, lp };
                for (int st = 0; st < 4; ++st)
                {
                    auto& state = slot.bqState[0][(size_t) st];
                    const auto& c = stages[st];
                    const float out = c.b0 * y + c.b1 * state.x1 + c.b2 * state.x2
                                    - c.a1 * state.y1 - c.a2 * state.y2;
                    state.x2 = state.x1; state.x1 = y;
                    state.y2 = state.y1; state.y1 = out;
                    y = out;
                }
                if (grit > 0.01f)
                    y = std::tanh (drive * y) * makeup;
                y *= outGain;
                view.setSample (0, i, dryL * (1.0f - mix) + y * mix);
                view.setSample (1, i, dryR * (1.0f - mix) + y * mix);
            }
            return;
        }

        if (slot.kind == SlotKind::beep)
        {
            // BEEP音: 有効化中はミュート対象を消してビープを出す（追加時はバイパス開始）。
            // params[0]=周波数Hz [1]=音量dB [2]=ミュート対象
            //   0=自分のchだけ 1=全ch 2+t=ch(t+1)だけ (v0.29で可変化、旧値互換)
            // 対象に自分のchが含まれる時は自分の音をビープに置き換え、
            // 含まれない時(相手だけ消す時)は自分の音にビープを重ねる。
            // 相手chのミュートはミックス段で行う(beepMixMute)。
            // 立ち上がり/立ち下がりとも5msほどクロスフェードしてクリック音を避ける(v0.28.1)。
            // 押下開始時はsmoothedGainを0へ戻すので、2回目以降もランプが効く。
            // 離した後もsmoothedGainが残っている間だけここが呼ばれ、原音へ滑らかに戻る。
            const bool restart = slot.beepRestartPending.exchange (false);
            const float freq = juce::jlimit (100.0f, 4000.0f, p (0) > 0 ? p (0) : 1000.0f);
            const float amp = juce::Decibels::decibelsToGain (juce::jlimit (-60.0f, 0.0f, p (1)));
            const float coeff = std::exp (-1.0f / (0.005f * (float) sr));
            const float gainTarget = slot.bypassed.load() ? 0.0f : 1.0f;
            if (restart && gainTarget > 0.0f) // 高速トグルで既にOFFならフェードアウトを壊さない
            { slot.smoothedGain = 0.0f; slot.lfoPhase = 0.0f; }
            const int target = juce::jlimit (0, 9, (int) std::round (p (2)));
            const bool muteOwn = target == 0 || target == 1
                                 || (target >= 2 && ownChannel == target - 2);
            for (int i = 0; i < num; ++i)
            {
                slot.smoothedGain = coeff * slot.smoothedGain + (1.0f - coeff) * gainTarget;
                slot.lfoPhase += freq / (float) sr;
                if (slot.lfoPhase >= 1.0f) slot.lfoPhase -= 1.0f;
                const float y = std::sin (slot.lfoPhase * 2.0f * juce::MathConstants<float>::pi)
                              * amp * slot.smoothedGain;
                if (muteOwn) // 原音とビープをクロスフェード（切替時の段差を出さない）
                {
                    const float dryMix = 1.0f - slot.smoothedGain;
                    view.setSample (0, i, view.getSample (0, i) * dryMix + y);
                    view.setSample (1, i, view.getSample (1, i) * dryMix + y);
                }
                else // 相手だけ消す: 自分の音は残してビープを重ねる（フェード付き）
                {
                    view.setSample (0, i, view.getSample (0, i) + y);
                    view.setSample (1, i, view.getSample (1, i) + y);
                }
            }
            if (gainTarget == 0.0f && slot.smoothedGain < 0.001f)
                slot.smoothedGain = 0.0f; // フェード完了。次回押下は0から
            return;
        }
        if (slot.kind == SlotKind::pitch)
        {
            // pitch変更: 遅延線の読み位置をずらす簡易方式（2タップを窓で
            // クロスフェード）。params[0]=半音 -12..+12 [1]=ミックス%。
            // フィードバックは無いので発振しない。窓2048サンプルで
            // 平均1024サンプル（48kHzで約21ms）遅れる。
            const float semis = juce::jlimit (-12.0f, 12.0f, p (0));
            const float mix = juce::jlimit (0.0f, 1.0f, p (1) / 100.0f); // 0%=原音のみ 100%=pitch側のみ
            const float formant = juce::jlimit (-12.0f, 12.0f, p (2)); // params[2]=フォルマント半音相当
            const float ratio = std::pow (2.0f, semis / 12.0f);
            // フォルマント(v0.15): ピーキング強調は明るさしか変わらなかったため、
            // フォルマント分だけ余分にピッチシフトした信号を混ぜる方式へ変更。
            // +で小さく明るい声(女性っぽい方向)、-で大きく暗い声の方向。
            // 0では混ぜ量0で従来通り。
            // 混ぜ量は最大0.4(v0.15.1): 0.75だと余分側が支配的になり、
            // 例えばpitch-6+フォルマント+6で原音ピッチに戻ってしまうため、
            // 主ピッチ側が常に勝つ範囲に抑える。レベルは非相関混合で
            // RMSが落ちる分を補正(上限1.15倍、0→±1での音量段差なし)。
            const float formantRatio = std::pow (2.0f, (semis + formant) / 12.0f);
            const float formantBlend = juce::jlimit (0.0f, 0.65f, std::abs (formant) / 10.0f); // v0.17: 効果的に勝ってよい
            const float formantGain = juce::jmin (1.25f,
                1.0f / std::sqrt ((1.0f - formantBlend) * (1.0f - formantBlend)
                                  + formantBlend * formantBlend));
            const int window = 2048;
            const int bufLen = 4096;
            for (int ch = 0; ch < 2; ++ch)
                if ((int) slot.delayBuf[ch].size() < bufLen)
                    slot.delayBuf[ch].assign ((size_t) bufLen, 0.0f);
            for (int i = 0; i < num; ++i)
            {
                const float dryL = view.getSample (0, i);
                const float dryR = view.getSample (1, i);
                slot.delayBuf[0][(size_t) slot.delayPos] = dryL;
                slot.delayBuf[1][(size_t) slot.delayPos] = dryR;
                float wet[2] = { 0.0f, 0.0f };
                float wetF[2] = { 0.0f, 0.0f };
                for (int tap = 0; tap < 2; ++tap)
                {
                    float ph = slot.pitchPhase + (tap == 0 ? 0.0f : 0.5f);
                    if (ph >= 1.0f) ph -= 1.0f;
                    const float w = 0.5f - 0.5f * std::cos (ph * 2.0f * juce::MathConstants<float>::pi);
                    const float readF = (float) slot.delayPos - ph * (float) window;
                    const int r0 = ((int) std::floor (readF) % bufLen + bufLen) % bufLen;
                    const int r1 = (r0 + 1) % bufLen;
                    const float frac = readF - std::floor (readF);
                    for (int ch = 0; ch < 2; ++ch)
                        wet[ch] += w * (slot.delayBuf[ch][(size_t) r0] * (1.0f - frac)
                                      + slot.delayBuf[ch][(size_t) r1] * frac);
                }
                if (formantBlend > 0.001f)
                {
                    for (int tap = 0; tap < 2; ++tap)
                    {
                        float ph = slot.formantPhase + (tap == 0 ? 0.0f : 0.5f);
                        if (ph >= 1.0f) ph -= 1.0f;
                        const float w = 0.5f - 0.5f * std::cos (ph * 2.0f * juce::MathConstants<float>::pi);
                        const float readF = (float) slot.delayPos - ph * (float) window;
                        const int r0 = ((int) std::floor (readF) % bufLen + bufLen) % bufLen;
                        const int r1 = (r0 + 1) % bufLen;
                        const float frac = readF - std::floor (readF);
                        for (int ch = 0; ch < 2; ++ch)
                            wetF[ch] += w * (slot.delayBuf[ch][(size_t) r0] * (1.0f - frac)
                                            + slot.delayBuf[ch][(size_t) r1] * frac);
                    }
                    for (int ch = 0; ch < 2; ++ch)
                        wet[ch] = (wet[ch] * (1.0f - formantBlend) + wetF[ch] * formantBlend) * formantGain;
                }
                // 2タップ窓混合でRMSが約0.65倍に落ちる分を補正し、100%で原音に負けない
                const float wetGain = 1.35f;
                view.setSample (0, i, dryL * (1.0f - mix) + wet[0] * wetGain * mix);
                view.setSample (1, i, dryR * (1.0f - mix) + wet[1] * wetGain * mix);
                slot.delayPos = (slot.delayPos + 1) % bufLen;
                slot.pitchPhase += (1.0f - ratio) / (float) window;
                if (slot.pitchPhase >= 1.0f) slot.pitchPhase -= 1.0f;
                if (slot.pitchPhase < 0.0f) slot.pitchPhase += 1.0f;
                slot.formantPhase += (1.0f - formantRatio) / (float) window;
                if (slot.formantPhase >= 1.0f) slot.formantPhase -= 1.0f;
                if (slot.formantPhase < 0.0f) slot.formantPhase += 1.0f;
            }
            return;
        }
        if (slot.kind == SlotKind::popguard)
        {
            // 破裂音・息の抑制: 低域(150Hz以下)の急な膨らみと高域(6kHz以上)の
            // 息ノイズだけを、強さに応じて下げる。声の芯(中域)は触らない。
            // params[0]=強さ% (初期70で効きが分かる)
            const float amount = std::sqrt (juce::jlimit (0.0f, 1.0f, p (0) / 100.0f));
            const float lowCoeff = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 150.0f / (float) sr);
            const float midCoeff = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 6000.0f / (float) sr);
            const float fastAtk = std::exp (-1.0f / (0.001f * (float) sr));
            const float slowRel = std::exp (-1.0f / (0.080f * (float) sr));
            for (int i = 0; i < num; ++i)
            {
                float low[2], mid[2], high[2];
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float x = view.getSample (ch, i);
                    slot.popLp[ch] += lowCoeff * (x - slot.popLp[ch]);
                    slot.midLp[ch] += midCoeff * (x - slot.midLp[ch]);
                    low[ch] = slot.popLp[ch];
                    mid[ch] = slot.midLp[ch] - low[ch];
                    high[ch] = x - slot.midLp[ch];
                }
                const float lowLevel = juce::jmax (std::abs (low[0]), std::abs (low[1]));
                slot.env = lowLevel > slot.env ? fastAtk * slot.env + (1.0f - fastAtk) * lowLevel
                                               : slowRel * slot.env + (1.0f - slowRel) * lowLevel;
                // 低域が閾値を超えた分だけ圧縮する（ポップの膨らみ対策）
                const float lowThresh = 0.03f;
                float lowTarget = 1.0f;
                if (slot.env > lowThresh)
                    lowTarget = juce::jlimit (0.08f, 1.0f,
                        std::pow (lowThresh / slot.env, 1.0f));
                lowTarget = 1.0f - amount * (1.0f - lowTarget);
                const float gCoeff = lowTarget < slot.auxGain ? fastAtk : slowRel;
                slot.auxGain = gCoeff * slot.auxGain + (1.0f - gCoeff) * lowTarget;
                const float highLevel = juce::jmax (std::abs (high[0]), std::abs (high[1]));
                const float breathAtk = std::exp (-1.0f / (0.002f * (float) sr));
                const float breathRel = std::exp (-1.0f / (0.060f * (float) sr));
                slot.auxEnv = highLevel > slot.auxEnv
                    ? breathAtk * slot.auxEnv + (1.0f - breathAtk) * highLevel
                    : breathRel * slot.auxEnv + (1.0f - breathRel) * highLevel;
                const float breathAmount = juce::jlimit (0.0f, 1.0f,
                    (slot.auxEnv - 0.005f) * 40.0f);
                const float highTarget = 1.0f - amount * 0.75f * breathAmount;
                const float hCoeff = highTarget < slot.auxGain2 ? breathAtk : breathRel;
                slot.auxGain2 = hCoeff * slot.auxGain2 + (1.0f - hCoeff) * highTarget;
                for (int ch = 0; ch < 2; ++ch)
                    view.setSample (ch, i, low[ch] * slot.auxGain + mid[ch]
                                          + high[ch] * slot.auxGain2);
            }
            return;
        }
        if (slot.kind == SlotKind::monoPhase)
        {
            // モノ化・位相: 配線トラブル救済用。処理順は入替→位相反転→モノ化。
            // 位相反転は右chの符号反転のみで左右入替とは別物。
            // モノ化は(L+R)*0.7071を両chへ(片側だけなら-3dBで両耳センター、
            // 左右同一信号では+3dBになる点に注意)。
            // 注意: PANはFXチェーンの後段なので、PANで寄せた音はモノ化では戻らない。
            // params[0]=モノ化(0/1) [1]=左右入替(0/1) [2]=右ch位相反転(0/1)
            const bool mono = p (0) > 0.5f;
            const bool swap = p (1) > 0.5f;
            const bool invertR = p (2) > 0.5f;
            if (! mono && ! swap && ! invertR) return; // v0.33: 全OFFは素通し
            for (int i = 0; i < num; ++i)
            {
                float l = view.getSample (0, i);
                float r = view.getSample (1, i);
                if (swap) std::swap (l, r);
                if (invertR) r = -r;
                if (mono) { const float m = (l + r) * 0.7071f; l = m; r = m; }
                view.setSample (0, i, l);
                view.setSample (1, i, r);
            }
            return;
        }

        if (slot.kind == SlotKind::chorus)
        {
            // コーラス: 短い遅延線をLFOで揺らして原音と混ぜる。フィードバックなし。
            // params[0]=速さHz [1]=深さ% [2]=ミックス%
            const float rate = juce::jlimit (0.05f, 5.0f, p (0) > 0 ? p (0) : 0.8f);
            const float depth = juce::jlimit (0.0f, 1.0f, p (1) / 100.0f);
            const float mix = juce::jlimit (0.0f, 1.0f, (p (2) > 0 ? p (2) : 50.0f) / 100.0f);
            const int maxDelay = (int) (sr * 0.05); // 50ms
            for (int ch = 0; ch < 2; ++ch)
                if ((int) slot.delayBuf[ch].size() != maxDelay)
                    slot.delayBuf[ch].assign ((size_t) maxDelay, 0.0f);
            slot.delayPos = juce::jlimit (0, maxDelay - 1, slot.delayPos);
            const float baseMs = 12.0f;
            const float swingMs = 2.0f + depth * 8.0f; // 深さで揺れ幅
            for (int i = 0; i < num; ++i)
            {
                slot.lfoPhase += rate / (float) sr;
                if (slot.lfoPhase > 1.0f) slot.lfoPhase -= 1.0f;
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float dry = view.getSample (ch, i);
                    slot.delayBuf[ch][(size_t) slot.delayPos] = dry;
                    const float phase = slot.lfoPhase + (ch == 1 ? 0.25f : 0.0f); // 左右位相ずらし
                    const float lfo = std::sin (phase * 2.0f * juce::MathConstants<float>::pi);
                    const float delaySamp = (baseMs + lfo * swingMs) * 0.001f * (float) sr;
                    const float readF = (float) slot.delayPos - delaySamp;
                    const int r0 = ((int) std::floor (readF) % maxDelay + maxDelay) % maxDelay;
                    const int r1 = (r0 + 1) % maxDelay;
                    const float frac = readF - std::floor (readF);
                    const float wet = slot.delayBuf[ch][(size_t) r0] * (1.0f - frac)
                                    + slot.delayBuf[ch][(size_t) r1] * frac;
                    view.setSample (ch, i, dry * (1.0f - mix * 0.5f) + wet * mix * 0.7f);
                }
                slot.delayPos = (slot.delayPos + 1) % maxDelay;
            }
            return;
        }
        if (slot.kind == SlotKind::robot)
        {
            // ロボットボイス: リングモジュレーター(搬送波を掛ける)。
            // params[0]=周波数Hz [1]=ミックス%
            const float freq = juce::jlimit (10.0f, 1000.0f, p (0) > 0 ? p (0) : 80.0f);
            const float mix = juce::jlimit (0.0f, 1.0f, (p (1) > 0 ? p (1) : 100.0f) / 100.0f);
            for (int i = 0; i < num; ++i)
            {
                slot.lfoPhase += freq / (float) sr;
                if (slot.lfoPhase > 1.0f) slot.lfoPhase -= 1.0f;
                const float carrier = std::sin (slot.lfoPhase * 2.0f * juce::MathConstants<float>::pi);
                for (int ch = 0; ch < 2; ++ch)
                {
                    const float dry = view.getSample (ch, i);
                    const float wet = dry * carrier * 1.2f;
                    view.setSample (ch, i, dry * (1.0f - mix) + wet * mix);
                }
            }
            return;
        }
        if (slot.kind == SlotKind::tremolo)
        {
            // トレモロ: LFOで音量を揺らす。params[0]=速さHz [1]=深さ%
            const float rate = juce::jlimit (0.1f, 15.0f, p (0) > 0 ? p (0) : 5.0f);
            const float depth = juce::jlimit (0.0f, 1.0f, p (1) / 100.0f);
            if (depth <= 0.0f) { slot.lfoPhase += rate * (float) num / (float) sr;
                                  slot.lfoPhase -= std::floor (slot.lfoPhase); return; } // v0.33
            for (int i = 0; i < num; ++i)
            {
                slot.lfoPhase += rate / (float) sr;
                if (slot.lfoPhase > 1.0f) slot.lfoPhase -= 1.0f;
                const float lfo = 0.5f + 0.5f * std::sin (slot.lfoPhase * 2.0f * juce::MathConstants<float>::pi);
                const float g = 1.0f - depth * lfo;
                view.setSample (0, i, view.getSample (0, i) * g);
                view.setSample (1, i, view.getSample (1, i) * g);
            }
            return;
        }
        // gate / comp / limiter / expander (linked)
        const float attack = std::exp (-1.0f / (0.005f * (float) sr));
        const float release = std::exp (-1.0f / (0.150f * (float) sr));
        // v0.33: 閾値・比率・天井・平滑化係数はブロック内定数
        const float dynThDb = p (0);
        const float dynTh = juce::Decibels::decibelsToGain (dynThDb);
        const float dynRatio = slot.kind == SlotKind::expander
            ? juce::jlimit (1.0f, 6.0f, p (1) > 0 ? p (1) : 3.0f)
            : juce::jmax (1.0f, p (1));
        const float dynMaxCutDb = juce::jlimit (0.0f, 24.0f, p (2) > 0 ? p (2) : 12.0f);
        const float smoothFast = std::exp (-1.0f / (0.003f * (float) sr));
        const float smoothSlow = std::exp (-1.0f / (0.050f * (float) sr));
        for (int i = 0; i < num; ++i)
        {
            float x[2] = { view.getSample (0, i), view.getSample (1, i) };
            const float level = juce::jmax (std::abs (x[0]), std::abs (x[1]));
            slot.env = level > slot.env ? attack * slot.env + (1.0f - attack) * level
                                        : release * slot.env + (1.0f - release) * level;
            float g = 1.0f;
            if (slot.kind == SlotKind::gate)
            {
                const float thDb = dynThDb;
                const float envDb = juce::Decibels::gainToDecibels (slot.env, -80.0f);
                const float knee = 6.0f;
                const float t = juce::jlimit (0.0f, 1.0f, (envDb - (thDb - knee)) / (2.0f * knee));
                g = 0.05f + 0.95f * t * t * (3.0f - 2.0f * t);
            }
            else if (slot.kind == SlotKind::expander)
            {
                const float thDb = dynThDb;
                const float ratio = dynRatio;
                const float maxCutDb = dynMaxCutDb;
                const float envDb = juce::Decibels::gainToDecibels (slot.env, -80.0f);
                if (envDb < thDb)
                    g = juce::Decibels::decibelsToGain (
                        juce::jmax (-maxCutDb, (envDb - thDb) * (ratio - 1.0f)));
            }
            else if (slot.kind == SlotKind::comp)
            {
                const float th = dynTh;
                const float ratio = dynRatio;
                if (slot.env > th) g = std::pow (th / slot.env, 1.0f - 1.0f / ratio);
            }
            {
                const float coeff = g < slot.smoothedGain ? smoothFast : smoothSlow;
                slot.smoothedGain = coeff * slot.smoothedGain + (1.0f - coeff) * g;
                g = slot.smoothedGain;
            }
            for (int ch = 0; ch < 2; ++ch)
            {
                float y = x[ch] * g;
                if (slot.kind == SlotKind::limiter)
                {
                    const float ceil = dynTh;
                    y = ceil * std::tanh (y / juce::jmax (ceil, 1.0e-6f));
                }
                view.setSample (ch, i, y);
            }
        }
    }

    void getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill) override
    {
        const juce::ScopedNoDenormals noDenormals;
        auto* device = deviceManager.getCurrentAudioDevice();
        if (device == nullptr)
        {
            bufferToFill.clearActiveBufferRegion();
            return;
        }
        const auto activeIn  = device->getActiveInputChannels();
        const auto activeOut = device->getActiveOutputChannels();
        const int num = bufferToFill.numSamples;
        auto& buffer = *bufferToFill.buffer;
        for (auto* buf : { &inBuf, &mixBuf, &earBuf, &streamBuf, &vcBuf })
            if (buf->getNumSamples() < num) // 通常はprepareToPlayで確保済み
                buf->setSize (2, num, false, false, true);
        if (monitorSpecBuf.getNumSamples() < num)
            monitorSpecBuf.setSize (1, num, false, false, true);
        for (auto& buf : feedSumBufs)
            if (buf.getNumSamples() < num)
                buf.setSize (2, num, false, false, true);
        for (auto& buf : chanBufs)
            if (buf.getNumSamples() < num)
                buf.setSize (2, num, false, false, true);
        for (auto* bufs : { &preBufs, &tbBufs, &wetBufs, &tmpBufs })
            for (auto& buf : *bufs)
                if (buf.getNumSamples() < num)
                    buf.setSize (2, num, false, false, true);
        for (auto& perBus : busChanBufs)
            for (auto& buf : perBus)
                if (buf.getNumSamples() < num)
                    buf.setSize (2, num, false, false, true);
        // 入力を退避。buffer並びはActive昇順なので、選んだ番号のrankで引く。
        {
            auto rankOf = [] (const juce::BigInteger& active, int bit)
            {
                int r = 0;
                for (int i = 0; i < bit; ++i) if (active[i]) ++r;
                return r;
            };
            const bool usePair = mainInputUsesPair.load()
                && activeIn[initialInputChannelL.load()]
                && activeIn[initialInputChannelR.load()];
            const int srcL = usePair ? rankOf (activeIn, initialInputChannelL.load()) : 0;
            const int srcR = usePair ? rankOf (activeIn, initialInputChannelR.load()) : 1;
            const int activeInCount = activeIn.countNumberOfSetBits();
            const int srcs[2] = { srcL, srcR };
            for (int ch = 0; ch < 2; ++ch)
            {
                if (srcs[ch] < activeInCount && srcs[ch] < buffer.getNumChannels())
                    inBuf.copyFrom (ch, 0, buffer, srcs[ch],
                                    bufferToFill.startSample, num);
                else
                    inBuf.clear (ch, 0, num);
            }
        }
        mixBuf.clear (0, 0, num);
        mixBuf.clear (1, 0, num);
        earBuf.clear (0, 0, num);    // 耳バス(v0.34)
        earBuf.clear (1, 0, num);
        streamBuf.clear (0, 0, num); // 配信バス
        streamBuf.clear (1, 0, num);
        vcBuf.clear (0, 0, num);     // VCバス
        vcBuf.clear (1, 0, num);
        const int nCh = channelCount();
        // 別デバイス入力はフィードごとに1回だけ読む(共用時に二重消費しない)
        for (int f = 0; f < maxChannels; ++f)
        {
            bool used = false;
            for (int c = 0; c < nCh; ++c)
                if (feedForChannel[c].load() == f) used = true;
            if (used)
            {
                if (extBufs[(size_t) f].getNumSamples() < num)
                    extBufs[(size_t) f].setSize (2, num, false, false, true);
                feeds[(size_t) f].readInto (extBufs[(size_t) f], num, currentSampleRate);
            }
        }
        renderFilePlayer (num, currentSampleRate); // 音声ファイル再生(v0.39)
        bool anySolo = false;
        for (int c = 0; c < nCh; ++c)
            if (channels[(size_t) c].solo.load()) anySolo = true;
        // SOLO指定
        // BEEPのミュート対象(v0.28): 相手chをミックス段で消すための印。
        // 自分のchはBEEP処理で置き換え済みなのでここでは消さない
        // (消すとビープ自体が消えてしまう)。
        bool beepMixMute[maxChannels] = {};
        int tapForChannel[maxChannels] = {}; // v0.33: atomic読みを1回に
        bool beepSounding[maxChannels] = {}; // 自chでBEEPが鳴っているか（ダッキング検出除外用 v0.28.1）
        // SOLO指定（たみ）: その音だけ聞けるよう、SOLO以外はモニターミュート。
        // 複数SOLO時はソロ同士だけ聞こえる。配信へ/トークバックの値自体は
        // 書き換えないので解除で元の聞こえ方に戻る。ただし物理出力が1系統の
        // 現段階では、その出力自体もSOLOだけになる（出力分けまでの仕様）。
        for (int c = 0; c < nCh; ++c)
        {
            auto& ch = channels[(size_t) c];
            auto& work = chanBufs[(size_t) c];
            const bool isFile = ch.fileInput.load(); // v0.39
            const int src = isFile ? 3 : ch.inputSource.load(); // 曲はステレオのまま
            const int feedIdx = feedForChannel[c].load();
            const auto& srcBuf = isFile ? fileBuf
                                 : (feedIdx >= 0 && feedIdx < maxChannels)
                                     ? extBufs[(size_t) feedIdx] : inBuf;
            for (int i = 0; i < num; ++i)
            {
                const float l = srcBuf.getSample (0, i), r = srcBuf.getSample (1, i);
                float wl = l, wr = r;
                if (src == 0)      { wl = l; wr = l; }              // IN1
                else if (src == 1) { wl = r; wr = r; }              // IN2
                else if (src == 2) { wl = wr = (l + r) * 0.5f; }    // 両方ミックス
                // src==3 ステレオはそのまま
                work.setSample (0, i, wl);
                work.setSample (1, i, wr);
            }
            if (ch.swapGate.load()) // 並べ替え中(v0.64.5監査): 無音にする
            {
                // feed=-1の間にメイン入力が流れ込むのを止める。候補・
                // 空間系バッファも空にし、ゲート解除後に古い音が
                // バス別FXの残響へ入らないようにする。検出も0にして
                // ダッキングを誤反応させない。
                work.clear (0, 0, num); work.clear (1, 0, num);
                preBufs[(size_t) c].clear (0, 0, num);
                preBufs[(size_t) c].clear (1, 0, num);
                wetBufs[(size_t) c].clear (0, 0, num);
                wetBufs[(size_t) c].clear (1, 0, num);
                tbBufs[(size_t) c].clear (0, 0, num);
                tbBufs[(size_t) c].clear (1, 0, num);
                tapForChannel[c] = ch.direct.load() ? 0
                    : juce::jlimit (0, 2, ch.talkbackTap.load());
                ch.detectPeak.store (0.0f);
                continue;
            }
            const float inGain = juce::Decibels::decibelsToGain (ch.inGainDb.load());
            const float prevInGain = ch.lastInGain.load();
            if (prevInGain != inGain) // v0.33: 変化時だけランプ、定常時は定数ゲイン/素通し
            {
                work.applyGainRamp (0, 0, num, prevInGain, inGain);
                work.applyGainRamp (1, 0, num, prevInGain, inGain);
            }
            else if (inGain != 1.0f)
                work.applyGain (inGain);
            ch.lastInGain.store (inGain);
            // トークバック取り出し用(v0.32): FX前の素の音を退避し、
            // 空間系の変化分の蓄積をゼロに戻す。
            // v0.33: 取り出し=FX後(既定)では両方不要なので条件付きに。
            // DIRECT(v0.34): 耳への返しだけFX前の素の音にする。
            // 配信/VC側はFX後の音のまま変わらない。
            const int tapNow = ch.direct.load() ? 0
                : juce::jlimit (0, 2, ch.talkbackTap.load());
            tapForChannel[c] = tapNow;
            if (tapNow != 1)
            {
                auto& pre = preBufs[(size_t) c];
                pre.copyFrom (0, 0, work, 0, 0, num);
                pre.copyFrom (1, 0, work, 1, 0, num);
                if (tapNow == 2)
                {
                    wetBufs[(size_t) c].clear (0, 0, num);
                    wetBufs[(size_t) c].clear (1, 0, num);
                }
            }
            {
                // UI側が一瞬ロックしていてもFXが丸ごと飛ばないよう少し粘る。
                // それでも取れなければフェードで繋いでバチッを避ける。
                bool locked = false;
                for (int attempt = 0; attempt < 20 && ! locked; ++attempt) // v0.33: 空転で期限を消費しない
                    locked = chainLock.tryEnter();
                if (locked)
                {
                    float* ptrs[2] = { work.getWritePointer (0), work.getWritePointer (1) };
                    juce::AudioBuffer<float> view (ptrs, 2, num);
                    auto& midi = midiScratch; midi.clear(); // v0.33: 再利用
                    for (auto& slot : ch.chain)
                    {
                        if (slot->clearPending.exchange (false))
                            slot->clearTailBuffers();
                        if (slot->bypassed.load())
                        {
                            // BEEPだけは離した直後のフェードアウト中も処理する（自ch復帰クリック対策）
                            if (slot->kind == SlotKind::beep && slot->smoothedGain > 0.001f)
                            {
                                beepSounding[c] = true;
                                processBuiltin (*slot, view, c);
                            }
                            continue;
                        }
                        if (slot->kind == SlotKind::beep)
                        {
                            beepSounding[c] = true;
                            // params[2]: 0=自分のch 1=全ch 2+t=ch(t+1)だけ(v0.29で可変化)
                            const int target = juce::jlimit (0, 1 + maxChannels,
                                (int) std::round (slot->params[2].load()));
                            for (int t = 0; t < nCh; ++t)
                            {
                                const bool isTarget = target == 1
                                    || (target == 0 && t == c)
                                    || (target >= 2 && t == target - 2);
                                if (isTarget && t != c)
                                    beepMixMute[t] = true; // 複数デバイスをくっつけてMUTE
                            }
                        }
                        if (slot->kind == SlotKind::vst)
                        {
                            slot->plugin->processBlock (view, midi);
                            if (slot->plugin->getTotalNumOutputChannels() == 1)
                                view.copyFrom (1, 0, view, 0, 0, num);
                        }
                        else
                        {
                            // 空間系のみ取り出し(v0.32): リバーブ・ディレイ・
                            // コーラスの前後の差分（変化分）だけを蓄積する。
                            // 素の音にこの変化分を足すと、他のFXを通さず
                            // 空間系だけ通した音になる。VSTは種類が分からない
                            // ため対象外（標準FXの空間系のみ）。
                            const bool spatial = tapNow == 2
                                && (slot->kind == SlotKind::reverb
                                    || slot->kind == SlotKind::delay
                                    || slot->kind == SlotKind::chorus);
                            auto& tmp = tmpBufs[(size_t) c];
                            if (spatial)
                            {
                                tmp.copyFrom (0, 0, work, 0, 0, num);
                                tmp.copyFrom (1, 0, work, 1, 0, num);
                            }
                            processBuiltin (*slot, view, c);
                            if (spatial)
                                for (int wc = 0; wc < 2; ++wc)
                                {
                                    auto* wet = wetBufs[(size_t) c].getWritePointer (wc);
                                    const auto* after = work.getReadPointer (wc);
                                    const auto* before = tmp.getReadPointer (wc);
                                    for (int i = 0; i < num; ++i)
                                        wet[i] += after[i] - before[i];
                                }
                        }
                    }
                    chainLock.exit();
                    if (ch.fxFade.load() < 1.0f)
                    {
                        work.applyGainRamp (0, 0, num, ch.fxFade.load(), 1.0f);
                        work.applyGainRamp (1, 0, num, ch.fxFade.load(), 1.0f);
                        ch.fxFade.store (1.0f);
                    }
                }
                else if (ch.fxFade.load() > 0.0f)
                {
                    work.applyGainRamp (0, 0, num, ch.fxFade.load(), 0.0f);
                    work.applyGainRamp (1, 0, num, ch.fxFade.load(), 0.0f);
                    ch.fxFade.store (0.0f);
                }
                else
                {
                    work.clear (0, 0, num);
                    work.clear (1, 0, num);
                }
            }
            // 検出用ピークはFX後・フェーダー前（ダッキング用）。
            // 表示メーターは後段でフェーダー後として計算する(v0.31)。
            ch.detectPeak.store (juce::jmax (work.getMagnitude (0, 0, num),
                                             work.getMagnitude (1, 0, num)));
            if (c == spectrumChannel.load()) // スペアナは選択中チャンネル
            {
                spectrum.pushSamples (work.getReadPointer (0), num);
            }
        }
        // ダッキング(v0.27.1): 両chのFX処理が終わってから、主軸ch(FX後・M考慮)の
        // 声量で下げる側の下げ量を決める。主軸がch2でも同じブロックで効く。
        // 閾値以下では下げず、閾値+12dB以上で設定量いっぱいまで下げる。
        // SOLO中でも止めない（反応しない原因を減らすため）。
        // ただし主軸でBEEPが鳴っている間／相手BEEPで主軸がミックスミュート中は
        // 検出しない(v0.28.1)。BEEP音自体で下げる側が下がりっぱなしになるのを防ぎ、
        // 検出値は自然に下がって下げる側は戻る方向に動く。
        {
            const int src = juce::jlimit (0, nCh - 1, duckSource.load());
            const double srNow = currentSampleRate > 0 ? currentSampleRate : 48000.0;
            const bool beepSuppress = beepSounding[src] || beepMixMute[src];
            duckDetectSuppressed.store (beepSuppress);
            // 検出は全バスMの時だけ止める(v0.64.6)。耳だけMでも配信/VC
            // では声が出ていてダッキングが要るため、選択中レイヤーや
            // 耳だけを基準にしない。
            const float peak = (channels[(size_t) src].allBusMuted() || beepSuppress)
                                   ? 0.0f : channels[(size_t) src].detectPeak.load();
            const float release = (float) std::exp (-(double) num / (srNow * 0.15));
            duckEnv = juce::jmax (peak, duckEnv * release);
            const float db = juce::Decibels::gainToDecibels (duckEnv, -60.0f);
            duckDetectDb.store (db);
            if (duckEnabled.load() && duckTarget.load() != src)
            {
                const float amount = juce::jlimit (0.0f, 1.0f,
                    (db - duckThresholdDb.load()) / 12.0f);
                duckTargetGain = juce::Decibels::decibelsToGain (
                    -duckAmountDb.load() * amount);
            }
            else
                duckTargetGain = 1.0f;
        }
        // 音声同期(v0.32): 各chを主軸へ寄せる遅らせ量を決める。
        // 自動は推定遅延の差へゆっくり追従（最大2ms/秒＋1msの不感帯で
        // 振動を防ぐ）。手動は同期ボタンで決めた基準量を使う。
        // どちらもchごとの微調整（ms）を足し、0..250msに収める。
        float syncTargetMs[maxChannels] = {};
        bool syncSnap[maxChannels] = {};
        bool syncReset[maxChannels] = {}; // 遅延線リセット予約(v0.64.5監査)
        {
            const int mode = juce::jlimit (0, 2, syncMode.load());
            const int master = juce::jlimit (0, nCh - 1, syncMaster.load());
            const double srNow = currentSampleRate > 0 ? currentSampleRate : 48000.0;
            for (int c = 0; c < nCh; ++c)
            {
                auto& ch = channels[(size_t) c];
                if (mode == 2 && c != master)
                {
                    const float desired = juce::jlimit (0.0f, 200.0f,
                        channels[(size_t) master].estLatencyMs.load()
                            - ch.estLatencyMs.load());
                    const float base = ch.syncBaseMs.load();
                    if (std::abs (desired - base) > 1.0f) // 1msの不感帯（推定値の揺れで動き続けない）
                    {
                        const float maxStep = (float) (num / srNow * 2.0); // 2ms/秒
                        ch.syncBaseMs.store (base + juce::jlimit (-maxStep, maxStep,
                                                                  desired - base));
                    }
                }
                syncTargetMs[c] = mode == 0 ? 0.0f
                    : juce::jlimit (0.0f, 250.0f,
                                    (c == master ? 0.0f : ch.syncBaseMs.load())
                                        + ch.syncTrimMs.load());
                ch.syncAppliedMs.store (syncTargetMs[c]);
                syncSnap[c] = ch.syncSnapPending.exchange (false);
                syncReset[c] = ch.syncResetPending.exchange (false);
            }
        }
        for (int c = 0; c < nCh; ++c)
        {
            auto& ch = channels[(size_t) c];
            auto& work = chanBufs[(size_t) c];
            const float pan = ch.panValue.load() / 50.0f; // -1..1
            const float panL = std::sqrt (juce::jlimit (0.0f, 1.0f, 1.0f - pan));
            const float panR = std::sqrt (juce::jlimit (0.0f, 1.0f, 1.0f + pan));
            // レイヤー別M(v0.64.6): 耳/配/VCを個別に止める。
            // beepMixMute(相手BEEP)とswapGate(並べ替え中)は従来通り
            // 全バス無音。以前はMが全体で1つだったため、耳バスと
            // 配信バスが同じヘッドホンへ合算される構成では、耳だけ
            // FXも配信だけFXも両方聞こえ、Mで片方だけ止めて
            // 切り分けることができなかった。
            const bool allGate = beepMixMute[c] || ch.swapGate.load();
            const bool earMuted    = allGate || ch.busMutedAt (0);
            const bool streamMuted = allGate || ch.busMutedAt (1);
            const bool vcMuted     = allGate || ch.busMutedAt (2);
            const float stream = streamMuted ? 0.0f : ch.streamGain.load(); // デバイス音量=ミックス量
            // 耳への返しはトークバックだけが担当する(v0.31)。以前は
            // デバイス音量+トークバックを同じ出力へ加算していたため、
            // トークバック0でもデバイス音量で耳に返ってしまっていた。
            // SOLO中も耳フェーダー(トークバック量)に追従する(v0.55
            // たみ指定)。以前は最低1.0で聞く作りで、下げている
            // 音楽chをSOLOすると急に大音量になっていた。
            // 耳M中のチャンネルはSOLOでも無音（Mを勝手に解除しない）。
            // SOLOは耳側だけに効き、配信/VC送りは止めない(従来通り)。
            const bool monitorMutedBySolo = anySolo && ! ch.solo.load();
            const float mon = (earMuted || monitorMutedBySolo) ? 0.0f
                : ch.talkbackGain.load();
            float duckFactor = 1.0f;
            if (c == duckTarget.load())
            {
                // 速さで平滑化（下がる時は速く、戻る時はゆっくり）して段差を出さない
                const double srNow = currentSampleRate > 0 ? currentSampleRate : 48000.0;
                const float speed = juce::jlimit (1.0f, 10.0f, duckSpeed.load());
                const double timeMs = (duckTargetGain < duckGainState ? 200.0 : 800.0) / speed;
                const float coeff = (float) std::exp (-(double) num / (srNow * timeMs / 1000.0));
                duckGainState = coeff * duckGainState + (1.0f - coeff) * duckTargetGain;
                duckFactor = duckGainState;
                duckReductionDb.store (juce::jmax (0.0f,
                    -juce::Decibels::gainToDecibels (duckGainState, -60.0f)));
            }
            // 物理出力は1系統。耳への返し（トークバック取り出し位置の音）と
            // ミックス補充分を分けて足す(v0.32、v0.64.6で音源を修正)。
            //   既定: トークバック分だけ（デバイス音量はミックス量で耳には出ない）
            //   「ミックスを耳で聞く」ON: 合計がデバイス音量とトークバックの
            //     大きい方になるよう、不足分だけ「配信バスの音」
            //     (busSrc[1]=共通+配信だけFX後)で補う。以前は共通work
            //     だったため、耳だけディレイでも素の声が補充分で同時に出て
            //     耳専用FXを迂回していた。配信だけディレイなら補充分も
            //     ディレイ付きになり、配信へ出る音そのものが耳で確認できる。
            //   補充分は耳へ出る音なので耳Mで止め、配信バスの音なので
            //     配Mでも止まる(streamが0になる)。どちらかMなら補充なし。
            // BEEP鳴動中だけは、押した本人が確認できるよう共通FX後の音
            // (work)でミックス量以上を出す（取り出し位置によらず聞こえる）。
            // 補充分と違いworkを使うのは、配信だけFX(ディレイ等)で
            // 確認音が遅れたり繰り返したりしないため。鳴動中は補充分と
            // トークバック分を止めて二重にしない(従来の聞こえ方を維持)。
            // 確認音は耳へ出る音なので耳M/SOLO対象外では出さないが、
            // 配/VCだけM中でも本人確認のため耳には出す(そのバスへは
            // BEEP自体が送られない)。
            float tbGain = mon;
            float mixGain = 0.0f;
            if (! anySolo && mixMonitor.load() && ! ch.direct.load() && ! earMuted)
                mixGain = juce::jmax (0.0f, stream - tbGain); // DIRECT中は素の声だけ(v0.34)
            float beepGain = 0.0f;
            const bool beepConfirm = beepSounding[c] && ! earMuted
                                     && ! monitorMutedBySolo;
            if (beepConfirm)
            {
                beepGain = juce::jmax (mixGain, stream, 0.8f, tbGain);
                mixGain = 0.0f;
                tbGain = 0.0f;
            }
            const float earAddGain = beepConfirm ? beepGain : mixGain;
            // トークバック候補を作る: FX前=素の音 / 空間系のみ=素の音+変化分 /
            // FX後=workそのもの（候補は素の音を流し続け、切替時の履歴を保つ）
            const int tap = tapForChannel[c];
            auto& tb = tbBufs[(size_t) c];
            if (tap != 1) // v0.33: FX後取り出しではtb候補自体が不要
            {
                tb.copyFrom (0, 0, preBufs[(size_t) c], 0, 0, num);
                tb.copyFrom (1, 0, preBufs[(size_t) c], 1, 0, num);
                if (tap == 2)
                {
                    tb.addFrom (0, 0, wetBufs[(size_t) c], 0, 0, num);
                    tb.addFrom (1, 0, wetBufs[(size_t) c], 1, 0, num);
                }
            }
            if (syncReset[c]) // UIからの予約を音声側で実行(v0.64.5監査)
            {
                ch.syncDelayMix.reset();
                ch.syncDelayTb.reset();
            }
            if (tap != lastTapForChannel[c])
            {
                // 取り出し位置を変えた直後に古い履歴が鳴らないよう遅延線を空にする
                ch.syncDelayTb.reset();
                lastTapForChannel[c] = tap;
            }
            // 音声同期の遅延線(v0.32)。量0でも流し続け、後から増やした時に
            // 履歴が揃っているようにする。ミュート中も流す（解除時の残響防止）。
            const double srNow = currentSampleRate > 0 ? currentSampleRate : 48000.0;
            const double syncSamples = syncTargetMs[c] * 0.001 * srNow;
            ch.syncDelayMix.process (work, num, syncSamples, syncSnap[c], srNow);
            if (tap != 1) // FX後ではtbSrc=workなので二重に遅延線を通さない(v0.33)
                ch.syncDelayTb.process (tb, num, syncSamples, syncSnap[c], srNow);
            const auto& tbSrc = tap == 1 ? work : tb;
            // バス別FX(v0.64.5): 共通処理後(同期遅延後)のバス別コピーへ
            // 後段として掛ける。耳はトークバック候補へ、配信/VCは各送り
            // の元へ。空チェーンはコピーもせず従来経路のまま。
            // DIRECT/取り出し位置は候補の作り方で既に決まっているため、
            // 耳専用FXはその候補にだけ掛かる(「ミックスを耳で聞く」の
            // 補充分は配信バスの音=busSrc[1]、BEEP確認音は共通work。
            // どちらも耳専用FXは通らない v0.64.6)。
            const juce::AudioBuffer<float>* busSrc[3] = { &tbSrc, &work, &work };
            float busPeak[3] = { -1.0f, -1.0f, -1.0f }; // -1=専用FXなし
            if (! ch.swapGate.load())
            {
                bool locked = false;
                for (int attempt = 0; attempt < 20 && ! locked; ++attempt)
                    locked = chainLock.tryEnter();
                if (locked)
                {
                    for (int b = 0; b < 3; ++b)
                    {
                        auto& chain = ch.busChains[(size_t) b];
                        if (chain.empty()) continue;
                        auto& copy = busChanBufs[(size_t) c][(size_t) b];
                        copy.copyFrom (0, 0, *busSrc[b], 0, 0, num);
                        copy.copyFrom (1, 0, *busSrc[b], 1, 0, num);
                        float* ptrs[2] = { copy.getWritePointer (0),
                                           copy.getWritePointer (1) };
                        juce::AudioBuffer<float> view (ptrs, 2, num);
                        auto& midi = midiScratch; midi.clear();
                        for (auto& slot : chain)
                        {
                            if (slot->clearPending.exchange (false))
                                slot->clearTailBuffers();
                            if (slot->bypassed.load())
                            {
                                // BEEPのフェードアウト中だけ処理を続ける(共通と同じ)
                                if (slot->kind == SlotKind::beep
                                    && slot->smoothedGain > 0.001f)
                                    processBuiltin (*slot, view, c);
                                continue;
                            }
                            // バス専用BEEPはそのバスでだけ鳴らし、他ch・他バスは
                            // 消さない(beepMixMute/beepSoundingには入れない)。
                            if (slot->kind == SlotKind::vst)
                            {
                                slot->plugin->processBlock (view, midi);
                                if (slot->plugin->getTotalNumOutputChannels() == 1)
                                    view.copyFrom (1, 0, view, 0, 0, num);
                            }
                            else
                                processBuiltin (*slot, view, c);
                        }
                        busSrc[b] = &copy;
                        busPeak[b] = juce::jmax (copy.getMagnitude (0, 0, num),
                                                 copy.getMagnitude (1, 0, num));
                    }
                    chainLock.exit();
                }
                // ロックが取れないブロックは専用FXなしの素の音で繋ぐ
                // (共通側と違い、ここで無音にすると全バスが落ちるため)
            }
            const float tgtTbL = tbGain * duckFactor * panL;
            const float tgtTbR = tbGain * duckFactor * panR;
            const float tgtL = earAddGain * duckFactor * panL;
            const float tgtR = earAddGain * duckFactor * panR;
            // 配信/VCバスへの送り(v0.34)。SOLOは耳側だけに効き、
            // 配信/VCは止めない（出力分け後はその方が自然）。
            // Mはバス別(v0.64.6)、BEEPミュート対象と並べ替え中は全バス。
            const float streamSend = stream; // 配M時は上で0
            const float vcSend = vcMuted ? 0.0f : ch.vcGain.load();
            const float tgtStreamL = streamSend * duckFactor * panL;
            const float tgtStreamR = streamSend * duckFactor * panR;
            const float tgtVcL = vcSend * duckFactor * panL;
            const float tgtVcR = vcSend * duckFactor * panR;
            const float prevTbL = ch.lastTbL.load(), prevTbR = ch.lastTbR.load();
            const float prevL = ch.lastOutL.load(), prevR = ch.lastOutR.load();
            const float prevVcL = ch.lastVcL.load(), prevVcR = ch.lastVcR.load();
            const float prevStreamL = ch.lastStreamL.load(), prevStreamR = ch.lastStreamR.load();
            // 補充分は配信バスの音(busSrc[1])、BEEP確認音だけ共通work
            // (v0.64.6)。ゲイン平滑化(lastOut)は共通で、切替時に跳ねない。
            const auto& earAddSrc = beepConfirm ? work : *busSrc[1];
            for (int i = 0; i < num; ++i)
            {
                const float t = num > 1 ? (float) i / (float) (num - 1) : 1.0f;
                const float gTbL = prevTbL + (tgtTbL - prevTbL) * t;
                const float gTbR = prevTbR + (tgtTbR - prevTbR) * t;
                const float gl = prevL + (tgtL - prevL) * t;
                const float gr = prevR + (tgtR - prevR) * t;
                const float gVcL = prevVcL + (tgtVcL - prevVcL) * t;
                const float gVcR = prevVcR + (tgtVcR - prevVcR) * t;
                const float gStreamL = prevStreamL + (tgtStreamL - prevStreamL) * t;
                const float gStreamR = prevStreamR + (tgtStreamR - prevStreamR) * t;
                const float wl = earAddSrc.getSample (0, i);
                const float wr = earAddSrc.getSample (1, i);
                earBuf.setSample (0, i, earBuf.getSample (0, i)
                    + busSrc[0]->getSample (0, i) * gTbL + wl * gl);
                earBuf.setSample (1, i, earBuf.getSample (1, i)
                    + busSrc[0]->getSample (1, i) * gTbR + wr * gr);
                streamBuf.setSample (0, i, streamBuf.getSample (0, i)
                    + busSrc[1]->getSample (0, i) * gStreamL);
                streamBuf.setSample (1, i, streamBuf.getSample (1, i)
                    + busSrc[1]->getSample (1, i) * gStreamR);
                vcBuf.setSample (0, i, vcBuf.getSample (0, i)
                    + busSrc[2]->getSample (0, i) * gVcL);
                vcBuf.setSample (1, i, vcBuf.getSample (1, i)
                    + busSrc[2]->getSample (1, i) * gVcR);
            }
            ch.lastTbL.store (tgtTbL); ch.lastTbR.store (tgtTbR);
            ch.lastOutL.store (tgtL); ch.lastOutR.store (tgtR);
            ch.lastVcL.store (tgtVcL); ch.lastVcR.store (tgtVcR);
            ch.lastStreamL.store (tgtStreamL); ch.lastStreamR.store (tgtStreamR);
            // メーターは選択中レイヤーのフェーダー後(v0.35)。
            // 耳=トークバック量、配=デバイス音量、VC=VC送りで下がる。
            // そのレイヤーがM中なら0(v0.64.6。mon/stream/vcSendは
            // 各バスMで既に0。耳はSOLO対象外でも0になる)。
            const int layer = faderLayer.load();
            const float meterGain = layer == 0 ? mon
                                  : layer == 2 ? vcSend : stream;
            // 専用FXがあるバスはその出力ピークで、無いバスは従来通り
            // 共通FX後の検出ピークでメーターを振る(v0.64.5)
            const int layerBus = layer == 0 ? 0 : layer == 2 ? 2 : 1;
            const float meterSrc = busPeak[layerBus] >= 0.0f
                                       ? busPeak[layerBus]
                                       : ch.detectPeak.load();
            ch.meterPeak.store (meterSrc * meterGain * duckFactor);
        }
        // モニタースペアナ(v0.53): 選択中レイヤー(耳/配/VC)の
        // ミックス全体。SOLO中だけ耳バス(=SOLOチャンネルのみ)を出す。
        {
            const int layer = juce::jlimit (0, 2, faderLayer.load());
            const auto& src = anySolo ? earBuf
                              : layer == 0 ? earBuf
                              : layer == 2 ? vcBuf : streamBuf;
            auto* mono = monitorSpecBuf.getWritePointer (0);
            const auto* sl = src.getReadPointer (0);
            const auto* sr2 = src.getReadPointer (1);
            for (int i = 0; i < num; ++i)
                mono[i] = 0.5f * (sl[i] + sr2[i]);
            monitorSpectrum.pushSamples (mono, num);
        }
        if (loadMuteGate.load()) // 設定読込中は中間状態を出さない(v0.29.1)
        {
            for (auto* buf : { &earBuf, &streamBuf, &vcBuf })
            { buf->clear (0, 0, num); buf->clear (1, 0, num); }
        }
        // VCバス→APO送信(v0.61): バス音量適用前のvcBufを渡し、
        // 送信側でVCバス音量を掛ける。未割当でも送れるよう割当先への
        // 送りとは独立。OFF時はatomic1回の確認だけで素通りする。
        // 読込中は送らない: heartbeatが切れて実マイクに戻る方が、
        // 無音を送り続けるより安全(監査指摘)。
        if (! loadMuteGate.load())
        {
            apoVcSender.pushBus (vcBuf, num, currentSampleRate,
                                 outputBuses[2].gain.load());
            // 配信バス→OBS直結(v0.63): APO送信と同じ作法。バス音量
            // 適用前のstreamBufを渡し、送信側で配信バス音量を掛ける。
            obsStreamSender.pushBus (streamBuf, num, currentSampleRate,
                                     outputBuses[1].gain.load());
        }
        // 出力分け(v0.34): 各バスを割当先へ送る。メインと同じバスは
        // メイン出力へ合算、別デバイスはリングバッファ経由、未割当は捨てる。
        // バスマスター量はブロック内ランプ、合算の爆音防止にソフトクリップ。
        {
            juce::AudioBuffer<float>* busBufs[3] = { &earBuf, &streamBuf, &vcBuf };
            bool feedUsed[3] = { false, false, false };
            for (auto& sum : feedSumBufs) { sum.clear (0, 0, num); sum.clear (1, 0, num); }
            for (int b = 0; b < 3; ++b)
            {
                auto& bus = outputBuses[(size_t) b];
                // メインと同一で寄せ中のバスはメイン行きとして扱う(v0.34.1)
                const int mode = (bus.mode.load() == 2 && bus.onMain.load())
                                     ? 1 : bus.mode.load();
                if (mode == 0) { lastBusGain[b] = bus.gain.load(); continue; }
                auto& bb = *busBufs[b];
                const float g = bus.gain.load();
                if (lastBusGain[b] != g)
                {
                    bb.applyGainRamp (0, 0, num, lastBusGain[b], g);
                    bb.applyGainRamp (1, 0, num, lastBusGain[b], g);
                }
                else if (g != 1.0f)
                    bb.applyGain (g);
                lastBusGain[b] = g;
                if (mode == 1)
                {
                    mixBuf.addFrom (0, 0, bb, 0, 0, num);
                    mixBuf.addFrom (1, 0, bb, 1, 0, num);
                }
                else
                {
                    // 同じ別デバイスを複数バスで共用する時は合算してから
                    // 1回だけ書く(v0.36.1。バスごとに追記すると耳→配信→耳
                    // と時系列に連結され、書き込み量も倍になって壊れる)
                    const int feed = feedForBus[b].load();
                    if (feed >= 0 && feed < 3)
                    {
                        feedSumBufs[(size_t) feed].addFrom (0, 0, bb, 0, 0, num);
                        feedSumBufs[(size_t) feed].addFrom (1, 0, bb, 1, 0, num);
                        feedUsed[feed] = true;
                    }
                }
            }
            for (int f = 0; f < 3; ++f)
            {
                if (! feedUsed[f]) continue;
                auto& sum = feedSumBufs[(size_t) f];
                // ソフトクリップは合算後に1回だけ(v0.34.1/v0.36.1)。
                // メイン行きは最終段で1回だけ掛ける（既定構成で二重に
                // 掛かってピークが下がり、従来と音が変わるのを防ぐ）
                for (int wc = 0; wc < 2; ++wc)
                {
                    auto* d = sum.getWritePointer (wc);
                    for (int i = 0; i < num; ++i)
                    {
                        const float x = d[i], ax = std::abs (x);
                        if (ax > 0.95f)
                            d[i] = std::copysign (0.95f + 0.05f * std::tanh ((ax - 0.95f) / 0.05f), x);
                    }
                }
                outputBuses[(size_t) f].feed.push (sum, num, currentSampleRate);
            }
        }
        {
            auto rankOf = [] (const juce::BigInteger& active, int bit)
            {
                int r = 0;
                for (int i = 0; i < bit; ++i) if (active[i]) ++r;
                return r;
            };
            const bool usePair = mainOutputUsesPair.load()
                && activeOut[initialOutputChannelL.load()]
                && activeOut[initialOutputChannelR.load()];
            const int dstL = usePair ? rankOf (activeOut, initialOutputChannelL.load()) : 0;
            const int dstR = usePair ? rankOf (activeOut, initialOutputChannelR.load()) : 1;
            for (int out = 0; out < buffer.getNumChannels(); ++out)
                buffer.clear (out, bufferToFill.startSample, num);
            const int dsts[2] = { dstL, dstR };
            for (int ch = 0; ch < 2; ++ch)
            {
                const int out = dsts[ch];
                if (out >= buffer.getNumChannels()
                    || out >= activeOut.countNumberOfSetBits())
                    continue;
                if (ch == 1 && dstR == dstL)
                {
                    auto* d0 = buffer.getWritePointer (out, bufferToFill.startSample);
                    const auto* r0 = mixBuf.getReadPointer (1);
                    for (int i = 0; i < num; ++i)
                        d0[i] = (d0[i] + r0[i]) * 0.5f;
                }
                else
                    buffer.copyFrom (out, bufferToFill.startSample, mixBuf, ch, 0, num);
            }
            for (int out = 0; out < buffer.getNumChannels(); ++out)
            {
                auto* d = buffer.getWritePointer (out, bufferToFill.startSample);
                for (int i = 0; i < num; ++i)
                {
                    const float x = d[i], ax = std::abs (x);
                    if (ax > 0.95f)
                        d[i] = std::copysign (0.95f + 0.05f * std::tanh ((ax - 0.95f) / 0.05f), x);
                }
            }
        }
    }

    void releaseResources() override
    {
        const juce::ScopedLock lock (chainLock);
        for (auto& ch : channels)
            for (int target = 0; target < 4; ++target)
                for (auto& slot : chainOf (ch, target))
                    if (slot->plugin != nullptr)
                        slot->plugin->releaseResources();
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (14); // v0.38 余白を統一
        if (playlistDrawerShown) // ドロワー分は右外側。表は圧迫しない(v0.42)
            area.removeFromRight (playlistDrawerWidth + 10);
        // 設定/PAD/再スキャン/使い方/表示切替はメニューへ(v0.35)。
        // メニュー自体はウィンドウのメニューバー(v0.52)。
        for (juce::Component* b : std::initializer_list<juce::Component*> { &layoutButton, &padButton, &rescanButton,
                         &mainSettingsButton, &tutorialButton })
        { b->setVisible (false); b->setBounds ({}); }
        refreshMonitorTabs(); // v0.52 タブ点灯・対象ch表示を合わせる
        auto hideComps = [] (std::initializer_list<juce::Component*> comps)
        { for (auto* c : comps) c->setBounds ({}); };
        auto hideBasic = [&]
        {
            hideComps ({ &mixMonitorToggle, &autoStartToggle, &directAutoUnityToggle,
                &profileLabel, &profileBox, &profileNameEditor,
                &profileSaveButton, &profileLoadButton, &profileDeleteButton,
                &duckToggle, &duckSourceLabel, &duckSourceBox,
                &duckTargetLabel, &duckTargetBox, &duckThresholdLabel,
                &duckThresholdSlider, &duckAmountLabel, &duckAmountSlider,
                &duckSpeedLabel, &duckSpeedSlider, &duckStatusLabel,
                &syncLabel, &syncModeBox, &syncMasterLabel, &syncMasterBox,
                &syncStatusLabel });
        };
        auto hideFx = [&] // FX+窓へ移っている部品は触らない
        {
            for (auto* c : std::initializer_list<juce::Component*> {
                    &scanButton, &categoryBox, &pluginBox, &addButton,
                    &editorButton, &bypassButton, &upButton, &downButton,
                    &removeButton, &statusLabel, &quickAddButton,
                    &templateButton, &fxBusLabel, &fxBusBox, &fxDestLabel,
                    &fxDestToggles[0], &fxDestToggles[1], &fxDestToggles[2],
                &earFxStatusLabel, &earFxFixButton, &chainList })
                if (c->getParentComponent() == this) c->setBounds ({});
        };
        // v0.59: 一番上のデバイス・遅延詳細は格納(設定「遅延」タブ)。
        // メニューバー右端に全体遅延とズレだけ表示する。
        // 設定窓へ移っているinfoLabelには触らない。
        if (infoLabel.getParentComponent() == this)
            infoLabel.setBounds ({});
        {   // 状態行: お知らせ/エラー/SOLO状態だけ
            auto bar = area.removeFromTop (36);
            soloStatusLabel.setBounds (bar);
            area.removeFromTop (4);
        }
        // 下部ミニプレイヤー(v0.40): 一番下に固定(モニター移動の影響外)
        juce::Rectangle<int> playerBar;
        if (miniPlayerShown)
        {
            playerBar = area.removeFromBottom (74); // v0.50 ボタン類を約2/3に
            area.removeFromBottom (6);
        }
        // モニター画面(v0.52): チャンネル列の上/下へ移動できるドック。
        // 最小化=タブだけ、×=完全に消す(表示メニューで再表示)。
        const int monitorH = ! monitorVisible ? 0
                           : monitorMinimised ? 40 : (monitorMode == 1 ? 254 : 224); // FXタブは耳返し行の分+30(v0.64.9監査)
        juce::Rectangle<int> monitorArea;
        if (monitorH > 0)
        {
            if (monitorBelowChannels)
            {
                monitorArea = area.removeFromBottom (monitorH);
                area.removeFromBottom (6);
            }
            else
            {
                monitorArea = area.removeFromTop (monitorH);
                area.removeFromTop (6);
            }
        }
        monitorBounds = monitorArea;
        if (! monitorVisible)
        {
            hideComps ({ &monitorHandle, &monitorMinButton,
                         &monitorCloseButton, &monitorTitleLabel,
                         &monitorSpectrum });
            for (auto& b : monitorTabButtons) b.setBounds ({});
            hideBasic(); hideFx();
        }
        else
        {
            auto mon = monitorArea;
            auto tabBar = mon.removeFromTop (40);
            monitorHandle.setBounds (tabBar.removeFromLeft (150));
            for (auto& b : monitorTabButtons)
                b.setBounds (tabBar.removeFromLeft (112).reduced (2, 4));
            monitorCloseButton.setBounds (tabBar.removeFromRight (44).reduced (2, 4));
            monitorMinButton.setBounds (tabBar.removeFromRight (44).reduced (2, 4));
            monitorTitleLabel.setBounds (tabBar.reduced (8, 0));
            auto content = mon.reduced (10, 6);
            if (monitorMinimised)
            {
                monitorSpectrum.setBounds ({});
                hideBasic(); hideFx();
            }
            else if (monitorMode == 0) // スペアナ(選択中チャンネル)
            {
                monitorSpectrum.setBounds (content);
                hideBasic(); hideFx();
            }
            else if (monitorMode == 1) // FX(選択中チャンネルのチェーン)
            {
                monitorSpectrum.setBounds ({});
                hideBasic();
                if (chainList.getParentComponent() == this)
                {
                    auto row = content.removeFromTop (34);
                    scanButton.setBounds (row.removeFromLeft (120));
                    categoryBox.setBounds (row.removeFromLeft (130));
                    removeButton.setBounds (row.removeFromRight (70));
                    downButton.setBounds (row.removeFromRight (36));
                    upButton.setBounds (row.removeFromRight (36));
                    bypassButton.setBounds (row.removeFromRight (60));
                    editorButton.setBounds (row.removeFromRight (50));
                    addButton.setBounds (row.removeFromRight (60));
                    pluginBox.setBounds (row);
                    auto srow = content.removeFromTop (32);
                    quickAddButton.setBounds (srow.removeFromRight (116));
                    templateButton.setBounds (srow.removeFromRight (132));
                    fxBusLabel.setBounds (srow.removeFromLeft (56));
                    fxBusBox.setBounds (srow.removeFromLeft (108));
                    fxDestLabel.setBounds (srow.removeFromLeft (52));
                    fxDestToggles[0].setBounds (srow.removeFromLeft (56));
                    fxDestToggles[1].setBounds (srow.removeFromLeft (64));
                    fxDestToggles[2].setBounds (srow.removeFromLeft (56));
                    statusLabel.setBounds (srow);
                    auto erow = content.removeFromTop (30);
                    if (earFxFixButton.isVisible())
                        earFxFixButton.setBounds (erow.removeFromRight (140));
                    else
                        earFxFixButton.setBounds ({});
                    earFxStatusLabel.setBounds (erow);
                    chainList.setBounds (content);
                }
                // FX+窓へ移っている時はpaintで案内を出す
            }
            else // 基本設定: プロファイル/ダッキング/音声同期(v0.52格納先)
            {
                monitorSpectrum.setBounds ({});
                hideFx();
                {
                    auto bar = content.removeFromTop (40);
                    mixMonitorToggle.setBounds (bar.removeFromLeft (260));
                    autoStartToggle.setBounds (bar.removeFromLeft (160));
                    directAutoUnityToggle.setBounds (bar.removeFromLeft (380));
                }
                content.removeFromTop (4);
                {
                    auto bar = content.removeFromTop (40);
                    profileLabel.setBounds (bar.removeFromLeft (110));
                    profileBox.setBounds (bar.removeFromLeft (190));
                    profileNameEditor.setBounds (bar.removeFromLeft (170));
                    profileSaveButton.setBounds (bar.removeFromLeft (68));
                    profileLoadButton.setBounds (bar.removeFromLeft (68));
                    profileDeleteButton.setBounds (bar.removeFromLeft (68));
                }
                content.removeFromTop (4);
                {
                    auto bar = content.removeFromTop (40);
                    duckToggle.setBounds (bar.removeFromLeft (140));
                    duckSourceLabel.setBounds (bar.removeFromLeft (52));
                    duckSourceBox.setBounds (bar.removeFromLeft (76));
                    duckTargetLabel.setBounds (bar.removeFromLeft (92));
                    duckTargetBox.setBounds (bar.removeFromLeft (76));
                    duckThresholdLabel.setBounds (bar.removeFromLeft (52));
                    duckThresholdSlider.setBounds (bar.removeFromLeft (150));
                    duckAmountLabel.setBounds (bar.removeFromLeft (92));
                    duckAmountSlider.setBounds (bar.removeFromLeft (150));
                    duckSpeedLabel.setBounds (bar.removeFromLeft (52));
                    duckSpeedSlider.setBounds (bar.removeFromLeft (140));
                    duckStatusLabel.setBounds (bar);
                }
                content.removeFromTop (4);
                {
                    // 同期ボタン自体はフェーダーレール下部へ(v0.52)
                    auto bar = content.removeFromTop (40);
                    syncLabel.setBounds (bar.removeFromLeft (96));
                    syncModeBox.setBounds (bar.removeFromLeft (100));
                    syncMasterLabel.setBounds (bar.removeFromLeft (52));
                    syncMasterBox.setBounds (bar.removeFromLeft (76));
                    syncStatusLabel.setBounds (bar);
                }
            }
        }
        if (miniPlayerShown)
        {
            auto bar = playerBar;
            auto seekRow = bar.removeFromTop (32);
            miniPosLabel.setBounds (seekRow.removeFromRight (150));
            miniSeekBar.setBounds (seekRow.reduced (4, 0));
            auto ctrl = bar;
            // 操作ボタンは幅・高さとも約2/3(v0.50)。A/Bは大きく、
            // プレイリストはCDのみで小さく(v0.51 たみ指定)。
            miniOpenButton.setBounds (ctrl.removeFromRight (56).reduced (3));
            miniRepeatButton.setBounds (ctrl.removeFromRight (42).reduced (3));
            miniShuffleButton.setBounds (ctrl.removeFromRight (42).reduced (3));
            miniBButton.setBounds (ctrl.removeFromRight (56).reduced (3));
            miniAButton.setBounds (ctrl.removeFromRight (56).reduced (3));
            miniNextButton.setBounds (ctrl.removeFromRight (42).reduced (3));
            miniStopButton.setBounds (ctrl.removeFromRight (42).reduced (3));
            miniPlayButton.setBounds (ctrl.removeFromRight (48).reduced (3));
            miniPrevButton.setBounds (ctrl.removeFromRight (42).reduced (3));
            miniTitleLabel.setBounds (ctrl.reduced (8, 0));
        }
        // ストリップ(v0.29 OBS式): 横表示=縦ストリップ並列(縦フェーダー+
        // 縦メーター)、縦表示=横長バー積み(横フェーダー+横メーター)。
        // ＋ボタンは横表示で右端、縦表示で下端に付く。クイックボタンは右側。
        const int nCh = channelCount();
        const int plusSize = nCh < maxChannels ? 46 : 0; // 8ch時は＋の場所も空ける(v0.29.1)
        // v0.38: 2段組みをやめ、ストリップの大きさを保ってスクロールする。
        // 横表示=1段のまま横スクロール、縦表示=縦スクロール。
        auto topArea = area;
        // v0.37: フェーダーレイヤーの左レール(耳/配/VCを縦に並べる)
        const int railW = 84; // コンパクト化(v0.54)
        auto rail = topArea.removeFromLeft (railW);
        faderRailBounds = rail.reduced (2);
        {
            auto r = rail.reduced (6, 8);
            // 同期ボタンを最下部に確保し、狭い時は見出し/状態表示から
            // 縮める(v0.52監査: 最小窓高で同期が画面外になるのを防ぐ)
            syncAllButton.setBounds (r.removeFromBottom (48).reduced (2)); // 「同期」
            const bool roomy = r.getHeight() >= 300;
            faderLayerLabelBounds = r.removeFromTop (roomy ? 52 : 44);
            faderLayerLabel.setBounds (faderLayerLabelBounds);
            faderLayerLabel.setVisible (false); // 見出しはpaintで描く(v0.59.3、二重描画回避)
            r.removeFromTop (6);
            // VCと同期の間の隙間(v0.58.3): 以前「調整中」表示があった
            // 場所は文字を消して空けたままにする(ボタンの光りで分かる)。
            const int gapH = roomy ? 56 : 0;
            const int layerBtnH = juce::jlimit (24, 64,
                (r.getHeight() - gapH - 24) / 3);
            for (auto& b : faderLayerButtons)
            {
                b.setBounds (r.removeFromTop (layerBtnH).reduced (2));
                r.removeFromTop (8);
            }
            r.removeFromTop (gapH); // 隙間を確保するだけ(何も描かない)
        }
        const int stripW = 192;  // 縦ストリップ幅(v0.59.1 さらに細く。旧216)
        const int stripMinW = 64; // 最小化ストリップ幅(v0.64.2 名前縦書き+メーター+M)
        const int stripH = 140;  // 縦表示のストリップ高さ(下限)
        const int stripMinH = 56; // 最小化ストリップ高さ・縦表示(v0.64.2)
        auto stripWidthFor = [this, stripW, stripMinW] (int c)
        {
            const int d = channels[(size_t) c].stripDisplay;
            return d == 2 ? 0 : d == 1 ? stripMinW : stripW;
        };
        int totalStripW = 0;
        for (int c = 0; c < nCh; ++c) totalStripW += stripWidthFor (c);
        const int quickReserve = quickVisible ? (verticalLayout ? 240 : 220) : 0; // v0.54
        const int stripsW = verticalLayout
            ? juce::jmin (680, juce::jmax (420, topArea.getWidth() - quickReserve))
            : juce::jmin (topArea.getWidth() - quickReserve, totalStripW + plusSize + 8);
        juce::Rectangle<int> stripsArea;
        if (quickVisible && quickOnLeft) // ドック移動(v0.52)
        {
            mainQuickBounds = topArea.removeFromLeft (quickReserve).reduced (4);
            stripsArea = topArea.removeFromLeft (juce::jmax (300, stripsW));
        }
        else
        {
            stripsArea = topArea.removeFromLeft (juce::jmax (300, stripsW));
            mainQuickBounds = quickVisible ? topArea.reduced (4)
                                           : juce::Rectangle<int> {};
        }
        if (quickVisible)
        {
            auto qHead = mainQuickBounds.withHeight (30);
            quickCloseButton.setBounds (qHead.removeFromRight (40).reduced (2));
            quickHandle.setBounds (qHead);
            quickHandle.toFront (false);
            quickCloseButton.toFront (false);
        }
        else
        {
            quickHandle.setBounds ({});
            quickCloseButton.setBounds ({});
        }
        // 中身の大きさ: 入り切らない分はスクロールバーで送る。
        // バーの厚み分だけ中身を引いて、反対方向のバーが出ないようにする。
        int contentW, contentH;
        // 縦表示の通常ストリップ高さ(v0.64.2 最小化/非表示分を除いて配分)
        int normalCount = 0, minimisedCount = 0;
        for (int c = 0; c < nCh; ++c)
        {
            if (channels[(size_t) c].stripDisplay == 0) ++normalCount;
            else if (channels[(size_t) c].stripDisplay == 1) ++minimisedCount;
        }
        const int cellH = normalCount > 0
            ? juce::jmax (stripH, (stripsArea.getHeight() - plusSize
                                   - minimisedCount * stripMinH) / normalCount)
            : stripH;
        if (verticalLayout)
        {
            contentH = normalCount * cellH + minimisedCount * stripMinH + plusSize;
            contentW = stripsArea.getWidth()
                       - (contentH > stripsArea.getHeight() ? 14 : 0);
            stripsViewport.setBounds (stripsArea);
            stripsContent.setSize (contentW, contentH);
            if (plusSize > 0) // ＋は一番下(スクロール先)
            {
                addChannelButton.setBounds (
                    juce::Rectangle<int> (0, contentH - plusSize,
                                          contentW, plusSize).reduced (4));
            }
        }
        else
        {
            contentW = totalStripW + plusSize;
            contentH = stripsArea.getHeight()
                       - (contentW > stripsArea.getWidth() ? 14 : 0);
            stripsViewport.setBounds (stripsArea);
            stripsContent.setSize (contentW, contentH);
            if (plusSize > 0) // ＋は右端(スクロール先)
            {
                addChannelButton.setBounds (
                    juce::Rectangle<int> (contentW - plusSize, 0,
                                          plusSize, contentH)
                        .withSizeKeepingCentre (42, 120));
            }
        }
        auto stripsContentArea = juce::Rectangle<int> (0, 0, contentW, contentH);
        int stripCursor = 0; // 最小化/非表示で幅・高さが変わるため累積で置く(v0.64.2)
        for (int c = 0; c < maxChannels; ++c)
        {
            auto& ch = channels[(size_t) c];
            // 設定窓へ移す部品は表では隠す（窓を開くとそちらへ移る）
            for (auto* comp : std::initializer_list<juce::Component*> {
                    &ch.typeLabel, &ch.typeBox, &ch.deviceLabel, &ch.deviceBox,
                    &ch.deviceRefreshButton, &ch.inGainLabel, &ch.inGainSlider,
                    &ch.talkbackLabel, &ch.talkbackSlider, &ch.panLabel, &ch.panSlider,
                    &ch.vcLabel, &ch.vcSlider,
                    &ch.talkbackTapLabel, &ch.talkbackTapBox,
                    &ch.syncTrimLabel, &ch.syncTrimSlider,
                    &ch.syncNowButton, &ch.syncInfoLabel,
                    &ch.streamLabel })
                if (comp->getParentComponent() == this)
                    comp->setBounds ({});
            if (c >= nCh || ch.stripDisplay == 2)
            { ch.bounds = {}; ch.meterBounds = {}; continue; }
            juce::Rectangle<int> strip;
            if (verticalLayout)
            {
                const int h = ch.stripDisplay == 1 ? stripMinH : cellH;
                strip = juce::Rectangle<int> (0, stripCursor, contentW, h)
                            .reduced (4);
                stripCursor += h;
            }
            else
            {
                const int w = stripWidthFor (c);
                strip = juce::Rectangle<int> (stripCursor, 0, w, contentH)
                            .reduced (4);
                stripCursor += w;
            }
            juce::ignoreUnused (stripsContentArea);
            ch.bounds = strip;
            auto inner = strip.reduced (verticalLayout && strip.getHeight() < 100 ? 4 : 8);
            if (ch.stripDisplay == 1)
            {
                // 最小化(v0.64.2): 名前+メーター+Mだけ。フェーダー等は隠す
                // (refreshChannelVisibility側)ので配置もしない。
                if (! verticalLayout)
                {
                    // 上に＋(戻す)、下にM、右に細いメーター、左は名前の縦書き(paint側)
                    ch.minimizeButton.setBounds (
                        inner.removeFromTop (42).withSizeKeepingCentre (40, 40));
                    ch.muteButton.setBounds (
                        inner.removeFromBottom (42).withSizeKeepingCentre (40, 40));
                    ch.meterBounds = juce::Rectangle<int> (
                        inner.getRight() - 16, inner.getY() + 4,
                        14, juce::jmax (1, inner.getHeight() - 8));
                }
                else
                {
                    // 1行: 名前 / メーター / ＋(戻す) / M
                    ch.muteButton.setBounds (
                        inner.removeFromRight (48).reduced (2));
                    ch.minimizeButton.setBounds (
                        inner.removeFromRight (48).reduced (2));
                    ch.nameEditor.setBounds (
                        inner.removeFromLeft (juce::jmin (240, inner.getWidth() / 2)));
                    inner.removeFromLeft (8);
                    ch.meterBounds = inner.reduced (0, 6)
                                         .withTrimmedBottom (12); // 目盛り分
                }
            }
            else if (! verticalLayout)
            {
                // 横表示: 名前上 / 縦フェーダー+縦メーター並列 / ボタン右列
                // 2段組み等で高さが足りない時は上部3行も縮める(v0.36.1。
                // 固定だとボタン列の下限が効いてカードからはみ出す)
                auto header = inner.removeFromTop (44); // 名前26pt用(v0.55)
                ch.removeButton.setBounds (header.removeFromRight (34));
                ch.minimizeButton.setBounds (header.removeFromRight (34));
                ch.nameEditor.setBounds (header);
                auto inputRow = inner.removeFromTop (40);
                ch.deviceSummaryLabel.setBounds (inputRow); // 要約のみ(v0.41)
                auto labelRow = inner.removeFromTop (28); // 左=デバイス音量ラベル、右=dB表示（paint）
                ch.streamLabel.setJustificationType (juce::Justification::centredLeft);
                ch.streamLabel.setBounds (labelRow.removeFromLeft (130));
                // v0.59.1: ボタン列をメーター(シグナル)側へ寄せ、
                // フェーダー/メーター+目盛り/ボタンの列間隔を等しくする。
                // 内幅168 = フェーダー48 + 間隔6 + メーター28 + 目盛り32
                //           + 間隔6 + ボタン48。余りを作らないので、
                // ボタンだけ右端に離れて見える状態にならない。
                const int colGap = 6;
                const int buttonW = 48;
                const int meterW = 28;
                const int scaleW = 32;
                const int faderW = inner.getWidth() - colGap * 2
                                   - buttonW - meterW - scaleW;
                auto buttons = juce::Rectangle<int> (
                    inner.getRight() - buttonW, inner.getY(),
                    buttonW, inner.getHeight());
                // 5個を高さに収める(v0.34.1: 横表示2段組みでDIRECT/⚙が
                // カードからはみ出していた)
                const int btnH = juce::jlimit (12, 46, inner.getHeight() / 5 - 4);
                for (juce::Component* btn : std::initializer_list<juce::Component*> { &ch.muteButton, &ch.soloButton, &ch.fxButton,
                                   &ch.directButton, &ch.gearButton })
                {
                    btn->setBounds (buttons.removeFromTop (btnH).reduced (2));
                    buttons.removeFromTop (4);
                }
                ch.streamSlider.setSliderStyle (juce::Slider::LinearVertical);
                ch.streamSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 46, 26);
                ch.streamSlider.setBounds (inner.withWidth (faderW));
                ch.meterBounds = juce::Rectangle<int> (
                    inner.getX() + faderW + colGap, inner.getY(),
                    meterW, inner.getHeight());
            }
            else
            {
                // 縦表示: 名前左上 / 横フェーダー / 横メーター（dBは右）
                // 高さが足りない時は3段を比例配分し、メーターを消さない(v0.29.1。
                // 固定配分だと縦表示7〜8chでメーター高さが0になっていた)
                const int ih = inner.getHeight();
                // 下限が配分を破ると次ストリップに重なる(v0.36.1)。上限だけ
                // 残し、合計が必ず ih に収まるようにする（狭い時は文字が
                // 潰れるが重ならない。窓を広げれば戻る）
                const int headerH = juce::jmin (38, juce::jmax (1, ih * 34 / 100)); // 名前26pt用(v0.55)
                const int faderH  = juce::jmin (34, juce::jmax (1, ih * 36 / 100));
                const int meterH  = juce::jmax (1, ih - headerH - faderH);
                auto header = inner.removeFromTop (headerH);
                ch.removeButton.setBounds (header.removeFromRight (34));
                ch.minimizeButton.setBounds (header.removeFromRight (34));
                ch.gearButton.setBounds (header.removeFromRight (42));
                ch.directButton.setBounds (header.removeFromRight (42));
                ch.fxButton.setBounds (header.removeFromRight (52));
                ch.soloButton.setBounds (header.removeFromRight (42));
                ch.muteButton.setBounds (header.removeFromRight (42));
                // DIRECT追加でボタンが増えたため、狭い時は名前/入力欄を縮める(v0.34)
                ch.nameEditor.setBounds (header.removeFromLeft (
                    juce::jlimit (60, 170, header.getWidth() - 288)));
                ch.deviceSummaryLabel.setBounds (header); // 要約のみ(v0.41)
                auto faderRow = inner.removeFromTop (faderH);
                ch.streamLabel.setJustificationType (juce::Justification::centredLeft);
                ch.streamLabel.setBounds (faderRow.removeFromLeft (130));
                ch.streamSlider.setSliderStyle (juce::Slider::LinearHorizontal);
                ch.streamSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 28);
                ch.streamSlider.setBounds (faderRow);
                auto meterRow = inner.removeFromTop (meterH);
                meterRow.removeFromLeft (130);
                // 右にdB表示、下に目盛り文字の場所を残す(v0.38.1。以前は
                // 目盛りがカードの下へはみ出して次のストリップに隠れていた)
                ch.meterBounds = meterRow.withTrimmedRight (80)
                                         .withTrimmedBottom (juce::jmin (12, meterH / 3));
            }
            // 他の部品に覆われてドラッグできない状態を防ぐ(v0.30.2)
            ch.streamSlider.toFront (false);
        }
        // 旧・単体部品は表では隠す。FX部品の配置はモニター/FX+窓側(v0.52)
        for (auto* c : std::initializer_list<juce::Component*> {
                &spectrum, &gainSlider })
            if (c->getParentComponent() == this)
                c->setBounds ({});
        // スクロール位置を中身の範囲へ丸める(v0.38.1)。削除・窓拡大・
        // 設定読込で中身が縮むと、位置が外を指して空白になるため。
        stripsViewport.setViewPosition (stripsViewport.getViewPosition());
        // プレイリスト右ドロワー(v0.42): 広げた窓の右側いっぱいに出す
        if (playlistPanel != nullptr && playlistDrawerShown)
        {
            playlistPanel->setBounds (getWidth() - 14 - playlistDrawerWidth,
                                      14, playlistDrawerWidth,
                                      getHeight() - 28);
            playlistPanel->toFront (false);
        }
    }

    void paint (juce::Graphics& g) override
    {
        // 背景: 濃紺グラデーション
        juce::ColourGradient bgGrad (ui::bg, 0.0f, 0.0f,
                                     ui::bgDeep, 0.0f, (float) getHeight(), false);
        g.setGradientFill (bgGrad);
        g.fillAll();
        const auto clip = g.getClipBounds(); // v0.33: 交差しない部分は描かない
        // 左レール/クイック側は補助カードとして一段控えめに(v0.38)
        if (! faderRailBounds.isEmpty() && clip.intersects (faderRailBounds))
            ui::drawCard (g, faderRailBounds.toFloat(),
                          ui::panelSoft.brighter (0.15f), ui::panelSoft,
                          ui::borderSoft);
        if (! faderLayerLabelBounds.isEmpty()
            && clip.intersects (faderLayerLabelBounds))
        {
            // 見出しは親描画でも出す(v0.59.3: ラベルが消えた報告への対策。
            // 部品の重なり/色貼り直しに影響されず必ず見える)
            g.setColour (ui::text);
            g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            g.drawFittedText (juce::String::fromUTF8 ("フェーダー\n調整"),
                              faderLayerLabelBounds,
                              juce::Justification::centred, 2);
        }
        if (! mainQuickBounds.isEmpty() && clip.intersects (mainQuickBounds))
            ui::drawCard (g, mainQuickBounds.toFloat(),
                          ui::panelSoft.brighter (0.15f), ui::panelSoft,
                          ui::borderSoft);
        if (monitorVisible && ! monitorBounds.isEmpty()
            && clip.intersects (monitorBounds)) // モニターのカード枠(v0.52)
        {
            ui::drawCard (g, monitorBounds.toFloat(),
                          ui::panelHi, ui::panel, ui::accent.withAlpha (0.45f), 1.2f);
            if (! monitorMinimised && monitorMode == 1
                && chainList.getParentComponent() != this)
            {
                g.setColour (ui::muted);
                g.setFont (ui::fontBody());
                g.drawText (juce::String::fromUTF8 (
                        "FX一覧はFX+窓で表示中です（窓を閉じるとここに戻ります）"),
                    monitorBounds.withTrimmedTop (40), juce::Justification::centred);
            }
        }
        if (clip.intersects (mainQuickBounds))
            paintQuickButtons (g, mainQuickBounds, false);
        if (miniPlayerShown && ! miniSeekBar.getBounds().isEmpty())
        {
            auto bar = juce::Rectangle<int> (14, miniSeekBar.getY() - 4,
                getWidth() - 28
                    - (playlistDrawerShown ? playlistDrawerWidth + 10 : 0),
                96);
            if (clip.intersects (bar))
                ui::drawCard (g, bar.toFloat(), ui::panelHi, ui::panel,
                              ui::accent.withAlpha (0.55f), 1.2f);
        }
    }

    // ストリップ描画(v0.38): スクロール中身側で描く。座標は中身基準。
    void paintStrips (juce::Graphics& g)
    {
        const auto clip = g.getClipBounds();
        const int nCh = channelCount();
        bool anySolo = false;
        for (int c = 0; c < nCh; ++c)
            if (channels[(size_t) c].solo.load()) anySolo = true;
        for (int c = 0; c < nCh; ++c)
        {
            auto& ch = channels[(size_t) c];
            auto card = ch.bounds.toFloat();
            if (card.isEmpty() || ! clip.intersects (ch.bounds)) continue;
            // カード状ストリップ(v0.38)。選択中レイヤーがM中なら沈める
            // (v0.64.6)。他レイヤーだけM中は沈めない(今見ている量は
            // 出ているため)。どのレイヤーがM中かは表示メニューの
            // ［M中:耳/配］と、レイヤー切替時のMボタンで分かる。
            const bool soloMuted = anySolo && ! ch.solo.load();
            const bool layerMuted = ch.busMutedAt (faderLayer.load());
            const bool dimmed = layerMuted || soloMuted;
            ui::drawCard (g, card,
                          dimmed ? ui::panel.darker (0.25f) : ui::panelHi,
                          dimmed ? ui::panelSoft.darker (0.2f) : ui::panel,
                          ui::borderSoft);
            // 上端アクセントは今のフェーダーレイヤー色(耳/配/VC)。
            // フェーダーがどの量か、色でも分かるようにする。
            g.saveState();
            g.reduceClipRegion (card.toNearestInt());
            g.setColour (ui::layerColour (faderLayer.load())
                             .withAlpha (dimmed ? 0.35f : 0.95f));
            g.fillRect (card.withHeight (3.5f));
            g.restoreState();
            // 枠: SOLO=アンバー / 選択中レイヤーM中=赤の薄枠 / SOLOで消えている=暗い赤 /
            // 選択中（FX+・スペアナ対象）=テーマのアクセント / 通常=境界色
            g.setColour (ch.solo.load() ? ui::amber
                         : layerMuted ? ui::red.withAlpha (0.75f)
                         : soloMuted ? ui::red.withMultipliedBrightness (0.55f)
                         : c == fxChannel ? ui::accent
                                          : ui::borderSoft);
            g.drawRoundedRectangle (card.reduced (0.5f), ui::cardRadius,
                                    (ch.solo.load() || c == fxChannel) ? 2.2f
                                    : layerMuted ? 1.6f : 1.0f);
            // 対象chは状態色より外側にアクセント枠を重ねる(v0.54)。
            // M/SOLO中でも「今どれを触っているか」が分かる。
            if (c == fxChannel)
            {
                g.setColour (ui::accent);
                g.drawRoundedRectangle (card.reduced (1.5f), ui::cardRadius, 2.6f);
            }
            drawObsMeter (g, ch);
            if (ch.stripDisplay == 1 && ! verticalLayout)
            {
                // 最小化の名前は縦書き(v0.64.2)。Mボタン(下)と
                // メーター(右)を避けた左列に、下から上へ読める向きで。
                const auto nameArea = juce::Rectangle<float> (
                    card.getX() + 2.0f, card.getY() + 8.0f,
                    24.0f, juce::jmax (1.0f, card.getHeight() - 58.0f));
                g.saveState();
                g.addTransform (juce::AffineTransform::rotation (
                    -juce::MathConstants<float>::halfPi,
                    nameArea.getCentreX(), nameArea.getCentreY()));
                g.setColour (dimmed ? ui::muted : ui::text);
                g.setFont (ui::fontSmallBold());
                g.drawFittedText (
                    ch.nameEditor.getText().isNotEmpty()
                        ? ch.nameEditor.getText()
                        : "ch" + juce::String (c + 1),
                    juce::Rectangle<int> (
                        (int) (nameArea.getCentreX() - nameArea.getHeight() * 0.5f),
                        (int) (nameArea.getCentreY() - 12.0f),
                        (int) nameArea.getHeight(), 24),
                    juce::Justification::centred, 1, 0.7f);
                g.restoreState();
                continue; // dB表示は細幅では出さない
            }
            if (ch.stripDisplay == 1)
                continue; // 縦表示の最小化行もdB表示は出さない
            // フェーダー値dB表示（OBS式に右上/メーター上）
            const float layerVal = layerGain (ch, faderLayer.load()); // v0.35
            const float faderDb = juce::Decibels::gainToDecibels (layerVal, -60.0f);
            g.setColour (ui::text);
            g.setFont (ui::fontBodyBold()); // v0.38 dB表示は本文太字段
            const auto dbText = (layerVal <= 0.001f
                                     ? juce::String ("-inf")
                                     : juce::String (faderDb, 1)) + " dB";
            if (verticalLayout)
                g.drawText (dbText,
                            juce::Rectangle<int> (ch.meterBounds.getRight() + 4,
                                                  ch.meterBounds.getY(), 76,
                                                  ch.meterBounds.getHeight()),
                            juce::Justification::centredLeft);
            else
                g.drawText (dbText,
                            juce::Rectangle<int> (ch.bounds.getX() + 8,
                                                  ch.meterBounds.getY() - 24,
                                                  ch.bounds.getWidth() - 16, 20),
                            juce::Justification::centredRight);
        }
    }

    // OBS式メーター: 緑(-60..-18)/黄(-18..-6)/赤(-6..0)のゾーン表示。
    // 横表示では縦、縦表示では横。目盛り付き。
    void drawObsMeter (juce::Graphics& g, ChannelStrip& ch)
    {
        auto r = ch.meterBounds.toFloat();
        if (r.isEmpty()) return;
        const float db = juce::jlimit (-60.0f, 0.0f,
            juce::Decibels::gainToDecibels (ch.meterPeak.load(), -60.0f));
        const struct { float lo, hi; juce::Colour c; } zones[] = {
            { -60.0f, -18.0f, ui::green }, { -18.0f, -6.0f, ui::yellow },
            { -6.0f, 0.0f, ui::red } };
        // 凹んだ溝(v0.38): 内側影っぽいグラデーション
        juce::ColourGradient meterGrad (ui::bgDeep, r.getX(), r.getY(),
                                        ui::inset.brighter (0.3f),
                                        r.getX(), r.getBottom(), false);
        g.setGradientFill (meterGrad);
        g.fillRoundedRectangle (r, 5.0f);
        for (auto& z : zones)
        {
            const float a = (z.lo + 60.0f) / 60.0f, b = (z.hi + 60.0f) / 60.0f;
            const float lit = juce::jlimit (0.0f, 1.0f,
                ((db + 60.0f) / 60.0f - a) / juce::jmax (0.001f, b - a));
            auto zoneRect = verticalLayout
                ? juce::Rectangle<float> (r.getX() + r.getWidth() * a, r.getY() + 2.0f,
                                          r.getWidth() * (b - a), r.getHeight() - 4.0f)
                : juce::Rectangle<float> (r.getX() + 2.0f,
                                          r.getBottom() - r.getHeight() * b,
                                          r.getWidth() - 4.0f, r.getHeight() * (b - a));
            g.setColour (z.c.withAlpha (0.16f)); // 消灯ゾーンは控えめ
            g.fillRect (zoneRect);
            if (lit > 0.0f)
            {
                auto litRect = verticalLayout
                    ? zoneRect.withWidth (zoneRect.getWidth() * lit)
                    : zoneRect.withTop (zoneRect.getBottom()
                                        - zoneRect.getHeight() * lit);
                juce::ColourGradient litGrad (z.c.brighter (0.25f),
                                              litRect.getX(), litRect.getY(),
                                              z.c.darker (0.15f),
                                              verticalLayout ? litRect.getX()
                                                             : litRect.getRight(),
                                              verticalLayout ? litRect.getBottom()
                                                             : litRect.getY(), false);
                g.setGradientFill (litGrad);
                g.fillRect (litRect);
            }
        }
        // ピーク位置の白線(どこまで振れたか一目で分かる)
        if (db > -59.0f)
        {
            const float f = (db + 60.0f) / 60.0f;
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            if (verticalLayout)
                g.fillRect (juce::Rectangle<float> (r.getX() + r.getWidth() * f - 1.0f,
                                                    r.getY() + 1.0f, 2.0f,
                                                    r.getHeight() - 2.0f));
            else
                g.fillRect (juce::Rectangle<float> (r.getX() + 1.0f,
                                                    r.getBottom() - r.getHeight() * f - 1.0f,
                                                    r.getWidth() - 2.0f, 2.0f));
        }
        g.setColour (ui::border.withAlpha (0.8f));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        // 目盛り
        g.setColour (ui::muted);
        g.setFont (ui::fontCaption()); // v0.38
        for (float mark : { -60.0f, -48.0f, -36.0f, -24.0f, -18.0f, -12.0f, -6.0f, 0.0f })
        {
            const float f = (mark + 60.0f) / 60.0f;
            if (verticalLayout)
                g.drawText (juce::String ((int) mark),
                            juce::Rectangle<float> (r.getX() + r.getWidth() * f - 14.0f,
                                                    r.getBottom() + 1.0f, 28.0f, 11.0f),
                            juce::Justification::centred);
            else if (ch.bounds.getWidth() > 170) // v0.59.1 細幅でも目盛りを出す
                g.drawText (juce::String ((int) mark),
                            juce::Rectangle<float> (r.getRight() + 3.0f,
                                                    r.getBottom() - r.getHeight() * f - 6.0f,
                                                    30.0f, 12.0f),
                            juce::Justification::centredLeft);
        }
    }

    int getNumRows() override { return (int) fxChain().size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (row < 0 || row >= (int) fxChain().size())
            return;
        auto& slot = fxChain()[(size_t) row];
        {   // 選択行だけ浮かせる(v0.38)
            juce::ColourGradient rowGrad (selected ? ui::panelHi : ui::panelSoft,
                                          0.0f, 0.0f,
                                          selected ? ui::panel : ui::panelSoft.darker (0.15f),
                                          0.0f, (float) height, false);
            g.setGradientFill (rowGrad);
            g.fillAll();
        }
        g.setColour (selected ? ui::accent : ui::borderSoft);
        g.fillRect (0, 0, 4, height);
        g.setFont (ui::fontBody()); // v0.38
        const double sr = currentSampleRate > 0 ? currentSampleRate : 48000.0;
        const double ms = slot->latencySamples() * 1000.0 / sr;
        g.setColour (ui::muted); // ドラッグの掴み所は点で描く(v0.57)
        for (int col = 0; col < 2; ++col)
            for (int row2 = 0; row2 < 3; ++row2)
                g.fillEllipse (11.0f + col * 7.0f,
                               height * 0.5f - 9.0f + row2 * 7.0f, 3.5f, 3.5f);
        g.setColour (juce::Colours::white);
        g.drawText (juce::String (row + 1) + ". " + slot->displayName()
                        + " [" + destinationMaskName (
                              slotDestinationMask (slot->id)) + "]"
                        + (slot->momentary.load() ? juce::String::fromUTF8 (" [押してる間]") : juce::String())
                        + "   " + juce::String (ms, 2) + "ms",
                    34, 0, width - 190, height, juce::Justification::centredLeft);
        auto btn = [&g, height] (int x, const juce::String& t, juce::Colour bg)
        {
            auto r = juce::Rectangle<int> (x, 6, 40, height - 12);
            juce::ColourGradient btnGrad (bg.brighter (0.18f), (float) x, 6.0f,
                                          bg.darker (0.15f), (float) x,
                                          (float) height - 6.0f, false);
            g.setGradientFill (btnGrad);
            g.fillRoundedRectangle (r.toFloat(), ui::controlRadius);
            g.setColour (juce::Colours::white.withAlpha (0.16f));
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f),
                                    ui::controlRadius, 1.0f);
            g.setColour (juce::Colours::white);
            g.drawText (t, r, juce::Justification::centred);
        };
        btn (width - 148, "M", slot->bypassed.load() ? ui::red : ui::button);
        // 設定/削除は絵文字でなく図形アイコン(v0.57)
        btn (width - 100, juce::String(), ui::button);
        btn (width - 52, juce::String(), ui::button);
        {
            const float gy = height * 0.5f, gr = juce::jmin (11.0f, height * 0.30f);
            const float gx = width - 80.0f;
            g.setColour (juce::Colours::white);
            for (int i = 0; i < 8; ++i)
            {
                const float a = (float) i * juce::MathConstants<float>::pi / 4.0f;
                g.drawLine (gx + gr * 0.72f * std::cos (a), gy + gr * 0.72f * std::sin (a),
                            gx + gr * 1.12f * std::cos (a), gy + gr * 1.12f * std::sin (a), 2.6f);
            }
            g.drawEllipse (gx - gr * 0.78f, gy - gr * 0.78f, gr * 1.56f, gr * 1.56f, 2.6f);
            g.fillEllipse (gx - gr * 0.30f, gy - gr * 0.30f, gr * 0.60f, gr * 0.60f);
            const float tx = width - 32.0f;
            g.drawLine (tx - gr * 1.05f, gy - gr * 0.72f, tx + gr * 1.05f, gy - gr * 0.72f, 2.6f);
            g.drawLine (tx - gr * 0.42f, gy - gr * 1.08f, tx + gr * 0.42f, gy - gr * 1.08f, 2.6f);
            juce::Path body;
            body.startNewSubPath (tx - gr * 0.82f, gy - gr * 0.48f);
            body.lineTo (tx - gr * 0.62f, gy + gr * 1.05f);
            body.lineTo (tx + gr * 0.62f, gy + gr * 1.05f);
            body.lineTo (tx + gr * 0.82f, gy - gr * 0.48f);
            g.strokePath (body, juce::PathStrokeType (2.6f,
                juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (row < 0 || row >= (int) fxChain().size())
            return;
        const int w = chainList.getWidth();
        chainList.selectRow (row);
        if (e.x >= w - 148 && e.x < w - 108)
        {
            auto& slot = fxChain()[(size_t) row];
            if (! slot->momentary.load()) // アンラッチは押している間だけ有効（mouseDown/Up側）
            {
                setLinkedBypassed (slot->id, ! slot->bypassed.load());
                chainList.repaint();
            }
        }
        else if (e.x >= w - 100 && e.x < w - 60)
            openEditor();
        else if (e.x >= w - 52)
            removeSelected();
    }

    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { openEditor(); }
    void selectedRowsChanged (int) override { refreshFxDestToggles(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        // ストリップ枠内のどこを押してもそのchを対象にする(v0.54)。
        // 部品自体の動作(ボタン/フェーダー等)はそのまま効く。
        if (e.eventComponent == &stripsContent
            || stripsContent.isParentOf (e.eventComponent))
        {
            const auto pos = stripsContent.getLocalPoint (e.eventComponent,
                                                          e.getPosition());
            for (int c = 0; c < channelCount(); ++c)
                if (channels[(size_t) c].bounds.contains (pos))
                {
                    // 右クリックで最小化/非表示メニュー(v0.64.2)。
                    // 名前欄だけは文字編集メニューを残す。
                    if (e.mods.isPopupMenu()
                        && e.eventComponent != &channels[(size_t) c].nameEditor)
                        showStripContextMenu (c, e.getScreenPosition());
                    else
                        selectChannel (c);
                    break;
                }
        }
        if (e.eventComponent == this && mainQuickBounds.contains (e.getPosition()))
        {
            quickMouseDown (e.getPosition(), mainQuickBounds, false,
                            e.mods.isPopupMenu(), e.getScreenPosition());
            return;
        }
        if (e.eventComponent == &chainList || chainList.isParentOf (e.eventComponent))
        {
            const auto pos = chainList.getLocalPoint (e.eventComponent, e.getPosition());
            dragRow = (pos.x < chainList.getWidth() - 160)
                ? chainList.getRowContainingPosition (pos.x, pos.y) : -1;
            // アンラッチ: Mボタンを押している間だけ有効化する
            const int w = chainList.getWidth();
            const int row = chainList.getRowContainingPosition (pos.x, pos.y);
            if (row >= 0 && row < (int) fxChain().size()
                && pos.x >= w - 148 && pos.x < w - 108
                && fxChain()[(size_t) row]->momentary.load())
            {
                momentarySlotId = fxChain()[(size_t) row]->id;
                setLinkedBypassed (momentarySlotId, false);
                chainList.repaint();
            }
        }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragRow < 0 || fxChain().empty()) return;
        const auto pos = chainList.getLocalPoint (e.eventComponent, e.getPosition());
        const int rowAtPos = chainList.getRowContainingPosition (pos.x, pos.y);
        if (rowAtPos < 0) return; // 一覧の下へ引いた時に先頭へ飛ばさない
        const int target = juce::jlimit (0, (int) fxChain().size() - 1, rowAtPos);
        if (target >= 0 && target != dragRow)
        {
            const juce::ScopedLock lock (chainLock);
            auto item = std::move (fxChain()[(size_t) dragRow]);
            fxChain().erase (fxChain().begin() + dragRow);
            fxChain().insert (fxChain().begin() + target, std::move (item));
            dragRow = target;
            chainList.updateContent();
            chainList.selectRow (target);
        }
    }
    void focusOfChildComponentChanged (FocusChangeType cause) override
    { focusLost (cause); }
    void focusLost (FocusChangeType) override
    {
        // Alt+Tab等で離した時にアンラッチが残らないようにする(v0.38)
        if (pressedQuickIndex >= 0) quickMouseUp();
        if (auto* slot = slotById (momentarySlotId);
            slot != nullptr && slot->momentary.load())
        { setLinkedBypassed (momentarySlotId, true); chainList.repaint(); }
        momentarySlotId = -1;
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        dragRow = -1;
        if (auto* slot = slotById (momentarySlotId);
            slot != nullptr && slot->momentary.load())
        {
            setLinkedBypassed (momentarySlotId, true);
            chainList.repaint();
        }
        momentarySlotId = -1;
        if (pressedQuickIndex >= 0)
            quickMouseUp(); // アンラッチのクイックボタンを離したらOFFへ戻す
    }

private:
    juce::File cacheFile() const
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
            .getChildFile ("LatencyProbe").getChildFile ("plugins.xml");
    }

    // ===== 設定の自動保存・復元／プロファイル(v0.27) =====
    // 保存先: ユーザーAppData/LatencyProbe/settings.xml（自動保存）
    //         同/profiles/<名前>.xml（名前付きプロファイル）
    // FX構成・標準FXパラメータ・VST(説明+状態)・クイックボタン・PAD・
    // ダッキング・メイン/各ch入力デバイスまで保存する。
    juce::File settingsDir() const
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
            .getChildFile ("LatencyProbe");
    }
    juce::File autosaveFile() const { return settingsDir().getChildFile ("settings.xml"); }
    // 自動起動(v0.28): WindowsのHKCU Runキーにこのexeを登録/解除する。
    // exeを移動したら登録先が古くなるので、ONし直しで更新される。
    static juce::String autoStartRegPath()
    { return "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run\\LatencyProbe"; }
    bool isAutoStartRegistered() const
    {
       #if JUCE_WINDOWS
        return juce::WindowsRegistry::valueExists (autoStartRegPath());
       #else
        return false;
       #endif
    }
    bool applyAutoStart (bool on)
    {
       #if JUCE_WINDOWS
        if (on)
        {
            const auto exe = juce::File::getSpecialLocation (
                juce::File::currentExecutableFile).getFullPathName();
            // 書けたつもりで古いパスのまま、を防ぐため書いた後に読み戻して確かめる
            return juce::WindowsRegistry::setValue (autoStartRegPath(),
                                                    "\"" + exe + "\"")
                   && ! autoStartPathMismatch();
        }
        return juce::WindowsRegistry::deleteValue (autoStartRegPath())
               || ! juce::WindowsRegistry::valueExists (autoStartRegPath());
       #else
        juce::ignoreUnused (on);
        return false; // Windows以外では未対応（正直に失敗を返す）
       #endif
    }
    // 登録済みだが登録先が今のexeと違う（exeを移動した等）か(v0.28.1)
    bool autoStartPathMismatch() const
    {
       #if JUCE_WINDOWS
        if (! isAutoStartRegistered()) return false;
        auto registered = juce::WindowsRegistry::getValue (autoStartRegPath()).trim();
        if (registered.length() >= 2 && registered.startsWithChar ('"')
            && registered.endsWithChar ('"'))
            registered = registered.substring (1, registered.length() - 1);
        const auto exe = juce::File::getSpecialLocation (
            juce::File::currentExecutableFile).getFullPathName();
        return ! registered.equalsIgnoreCase (exe);
       #else
        return false;
       #endif
    }
    // トグル表示を実際の登録状態に合わせ、パス不一致なら分かる表示にする
    void refreshAutoStartUi()
    {
        autoStartToggle.setToggleState (isAutoStartRegistered(), juce::dontSendNotification);
        const bool mismatch = autoStartPathMismatch();
        autoStartToggle.setButtonText (mismatch
            ? juce::String::fromUTF8 ("自動起動⚠")
            : juce::String::fromUTF8 ("自動起動"));
        autoStartToggle.setTooltip (mismatch
            ? juce::String::fromUTF8 ("登録先が古いexeです。クリックで今のexeに更新します")
            : juce::String::fromUTF8 ("Windows起動時にこのexeを自動で立ち上げます"));
    }
    juce::File profilesDir() const { return settingsDir().getChildFile ("profiles"); }
    juce::File profileFile (const juce::String& name) const
    {
        auto legal = name.replaceCharacters ("/\\:*?\"<>|", "_________").trim();
        if (legal.isEmpty()) legal = juce::String::fromUTF8 ("プロファイル");
        return profilesDir().getChildFile (legal + ".xml");
    }

    // forProfile=true: プロファイル保存用（自動起動は含めない・復元失敗VSTの保持分も含めない）
    // includeVstState=false: 自動保存の安い変更検知用（VST状態blobを取得しない v0.28.1）
    std::unique_ptr<juce::XmlElement> createStateXml (bool forProfile = false,
                                                      bool includeVstState = true)
    {
        // 保存直前に連携コピーを揃える(v0.64.8監査)。同期待ちのまま
        // 保存・終了すると、再起動後も食い違いが残るため。
        syncLinkedFx (includeVstState);
        auto root = std::make_unique<juce::XmlElement> ("LatencyProbeState");
        root->setAttribute ("version", 1);
        root->setAttribute ("profile", currentProfileName);
        root->setAttribute ("verticalLayout", verticalLayout);
        root->setAttribute ("mixMonitor", mixMonitor.load()); // 耳への出し方(v0.31)
        root->setAttribute ("directAutoUnity", directAutoUnity.load()); // DIRECT押下時の耳音量(v0.60)
        root->setAttribute ("apoVcSend", false); // VCバス→APO送信(v0.61): 安全のため保存復元しない(起動/切替でOFF)
        root->setAttribute ("obsStreamSend", false); // 配信バス→OBS直結(v0.63)も同様
        root->setAttribute ("faderLayer", faderLayer.load()); // v0.35 耳/配/VC
        for (int i = 0; i < 3; ++i) // レイヤー名(v0.58.1 自分で決められる)
            root->setAttribute ("layerName" + juce::String (i),
                                faderLayerNames[(size_t) i]);
        // モニター/ドック配置(v0.52)
        root->setAttribute ("monitorMode", monitorMode);
        root->setAttribute ("monitorVisible", monitorVisible);
        root->setAttribute ("monitorMinimised", monitorMinimised);
        root->setAttribute ("monitorBelowChannels", monitorBelowChannels);
        root->setAttribute ("quickVisible", quickVisible);
        root->setAttribute ("quickOnLeft", quickOnLeft);
        root->setAttribute ("deviceInfoVisible", deviceInfoVisible);
        root->setAttribute ("uiTheme", uiTheme); // 色テーマ(v0.57)
        root->setAttribute ("muteHotkey", muteHotkey);     // ホットキー(v0.36)
        root->setAttribute ("soloHotkey", soloHotkey);
        root->setAttribute ("directHotkey", directHotkey);
        root->setAttribute ("globalHotkeys", globalHotkeys); // v0.37 既定OFF
        root->setAttribute ("feedTargetFactor", (double) feedTargetFactor.load());
        root->setAttribute ("initialInputChannelL", initialInputChannelL.load());
        root->setAttribute ("initialInputChannelR", initialInputChannelR.load());
        root->setAttribute ("initialOutputChannelL", initialOutputChannelL.load());
        root->setAttribute ("initialOutputChannelR", initialOutputChannelR.load());
        root->setAttribute ("syncMode", syncMode.load()); // 音声同期(v0.32)
        root->setAttribute ("syncMaster", syncMaster.load());
        root->setAttribute ("numChannels", channelCount()); // v0.29 可変チャンネル
        root->setAttribute ("padColumns", padColumns);
        root->setAttribute ("padRows", padRows);
        root->setAttribute ("padAlwaysOnTop", padAlwaysOnTop);
        if (! forProfile) // 自動起動はプロファイル対象外。自動保存側でのみ扱う(v0.28.1)
            root->setAttribute ("autoStart", isAutoStartRegistered()); // 表示でなく実際の登録状態
        if (! forProfile)
            root->setAttribute ("tutorialSeen", tutorialSeen); // 初回案内(v0.34)
        if (! forProfile)
            root->setAttribute ("playlistDeleteConfirmSkip",
                                playlistDeleteConfirmSkip); // v0.50
        for (int b = 0; b < 3; ++b) // 出力分け(v0.34)
        {
            auto* bel = root->createNewChildElement ("outputBus");
            bel->setAttribute ("index", b);
            bel->setAttribute ("mode", outputBuses[(size_t) b].mode.load());
            bel->setAttribute ("type", outputBuses[(size_t) b].desiredType);
            bel->setAttribute ("name", outputBuses[(size_t) b].desiredName);
            bel->setAttribute ("gain", (double) outputBuses[(size_t) b].gain.load());
        }
        {   // 音声ファイル再生(v0.39): 曲一覧と再生設定。再生位置は保存しない
            auto* pel = root->createNewChildElement ("filePlayer");
            pel->setAttribute ("index", playlistIndex);
            pel->setAttribute ("repeat", playerRepeat.load());
            pel->setAttribute ("shuffle", playerShuffle.load());
            pel->setAttribute ("speed", (double) playerSpeed.load());
            pel->setAttribute ("pitch", playerPitch.load()); // v0.40
            pel->setAttribute ("gain", (double) playerGain.load());
            pel->setAttribute ("loopA", playerLoopA.load());
            pel->setAttribute ("loopB", playerLoopB.load());
            for (auto& f : playlist)
                pel->createNewChildElement ("track")
                   ->setAttribute ("path", f.getFullPathName());
        }
        auto* duck = root->createNewChildElement ("ducking");
        duck->setAttribute ("enabled", duckEnabled.load());
        duck->setAttribute ("amountDb", (double) duckAmountDb.load());
        duck->setAttribute ("speed", (double) duckSpeed.load());
        duck->setAttribute ("source", duckSource.load());
        duck->setAttribute ("target", duckTarget.load());
        duck->setAttribute ("thresholdDb", (double) duckThresholdDb.load());
        auto* mainDev = root->createNewChildElement ("mainDevice");
        const auto setup = deviceManager.getAudioDeviceSetup();
        const bool usePreservedMain = preservedMainDeviceType.isNotEmpty();
        mainDev->setAttribute ("type", usePreservedMain ? preservedMainDeviceType
                                     : deviceManager.getCurrentAudioDeviceType());
        mainDev->setAttribute ("input", usePreservedMain ? preservedMainInputName
                                      : setup.inputDeviceName);
        mainDev->setAttribute ("output", usePreservedMain ? preservedMainOutputName
                                       : setup.outputDeviceName);
        mainDev->setAttribute ("sampleRate", usePreservedMain
                                     ? preservedMainSampleRate : setup.sampleRate);
        mainDev->setAttribute ("bufferSize", usePreservedMain
                                     ? preservedMainBufferSize : setup.bufferSize);
        mainDev->setAttribute ("inputChannels",
            (usePreservedMain ? preservedMainInputChannels
                              : setup.inputChannels).toString (2));
        mainDev->setAttribute ("outputChannels",
            (usePreservedMain ? preservedMainOutputChannels
                              : setup.outputChannels).toString (2));
        mainDev->setAttribute ("useDefaultInputChannels", usePreservedMain
            ? preservedMainUseDefaultInput : setup.useDefaultInputChannels);
        mainDev->setAttribute ("useDefaultOutputChannels", usePreservedMain
            ? preservedMainUseDefaultOutput : setup.useDefaultOutputChannels);
        for (int c = 0; c < channelCount(); ++c)
        {
            auto& ch = channels[(size_t) c];
            auto* cel = root->createNewChildElement ("channel");
            cel->setAttribute ("index", c);
            cel->setAttribute ("name", ch.nameEditor.getText());
            cel->setAttribute ("inputSource", ch.inputSource.load());
            cel->setAttribute ("inGainDb", (double) ch.inGainDb.load());
            cel->setAttribute ("streamGain", (double) ch.streamGain.load());
            cel->setAttribute ("talkbackGain", (double) ch.talkbackGain.load());
            cel->setAttribute ("pan", (double) ch.panValue.load());
            // レイヤー別M(v0.64.6)。旧"muted"はどれか1バスでもMなら
            // trueで残す(旧版で読んだ時に、止めていたバスが急に
            // 鳴り出さないため。部分Mは旧版では全体Mとして読まれる)。
            cel->setAttribute ("muted", ch.anyBusMuted());
            for (int b = 0; b < 3; ++b)
                cel->setAttribute ("busMuted" + juce::String (b),
                                   ch.busMutedAt (b));
            cel->setAttribute ("solo", ch.solo.load());
            cel->setAttribute ("deviceType", ch.desiredType);
            cel->setAttribute ("deviceName", ch.desiredName);
            cel->setAttribute ("talkbackTap", ch.talkbackTap.load()); // v0.32
            cel->setAttribute ("vcGain", (double) ch.vcGain.load()); // v0.34
            cel->setAttribute ("direct", ch.direct.load());
            cel->setAttribute ("stripDisplay", ch.stripDisplay); // v0.64.2 最小化/非表示
            cel->setAttribute ("syncBaseMs", std::round ((double) ch.syncBaseMs.load() * 2.0) / 2.0); // 0.5ms丸め（自動中の保存頻発防止）
            cel->setAttribute ("syncTrimMs", (double) ch.syncTrimMs.load());
            // 共通は従来通り"fx"、バス専用は"busFx"+bus属性(v0.64.5)。
            // 旧版で読んでも共通だけが残り、専用分が共通へ混ざらない。
            for (int target = 0; target < 4; ++target)
            for (auto& slot : chainOf (ch, target))
            {
                auto* fel = cel->createNewChildElement (target == 0 ? "fx" : "busFx");
                if (target > 0) fel->setAttribute ("bus", target);
                if (slot->linkId > 0) // 行き先パターン連携(v0.64.8)
                    fel->setAttribute ("linkId", slot->linkId);
                fel->setAttribute ("kind", (int) slot->kind);
                fel->setAttribute ("name", slot->displayName());
                // BEEPとモーメンタリFXはONのまま保存しない(v0.28.1/v0.29.1)。
                // 次回起動時に鳴りっぱなし・押していないのにON、を防ぐ
                // （復元側でも必ずバイパス開始）。
                fel->setAttribute ("bypassed",
                                   (slot->kind == SlotKind::beep || slot->momentary.load())
                                       ? true : slot->bypassed.load());
                fel->setAttribute ("momentary", slot->momentary.load());
                if (slot->kind == SlotKind::vst && slot->plugin != nullptr)
                {
                    if (includeVstState)
                    {
                        if (auto descXml = slot->plugin->getPluginDescription().createXml())
                            fel->addChildElement (descXml.release());
                        juce::MemoryBlock state;
                        slot->plugin->getStateInformation (state);
                        fel->setAttribute ("state", state.toBase64Encoding());
                    }
                    else // 変更検知用: 状態blobは取らず、どのVSTかだけ分かる印を置く
                    {
                        const auto desc = slot->plugin->getPluginDescription();
                        fel->setAttribute ("vstId", desc.fileOrIdentifier + ":"
                                                        + juce::String (desc.uniqueId));
                    }
                }
                else
                {
                    juce::StringArray vals;
                    for (auto& prm : slot->params)
                        vals.add (juce::String (prm.load(), 6));
                    fel->setAttribute ("params", vals.joinIntoString (","));
                    if (slot->kind == SlotKind::eq) // EQプリセット(v0.64.2)
                    {
                        fel->setAttribute ("eqPresetIndex", slot->eqPresetIndex);
                        for (auto& preset : slot->eqPresets)
                        {
                            auto* pel = fel->createNewChildElement ("eqPreset");
                            pel->setAttribute ("name", preset.name);
                            juce::StringArray pvals;
                            for (float v : preset.values)
                                pvals.add (juce::String (v, 6));
                            pel->setAttribute ("params", pvals.joinIntoString (","));
                        }
                    }
                }
            }
        }
        if (! forProfile)
        {
            // 復元できなかったVSTの保存データを元の位置へ戻して書き込む(v0.28.1)。
            // 自動保存で確定消去されず、プラグインが戻れば次回起動で復元を再試行できる。
            for (auto& kept : preservedFailedFx)
            {
                int seen = -1;
                for (auto* cel : root->getChildIterator())
                {
                    if (! cel->hasTagName ("channel")) continue;
                    if (++seen != kept.channel) continue;
                    // 位置は自分のチェーン内での位置(v0.64.5)。同じ
                    // タグ・同じバスの要素を数えて挿入先を決める。
                    int at = cel->getNumChildElements();
                    int sameSeen = 0;
                    for (int i = 0; i < cel->getNumChildElements(); ++i)
                    {
                        auto* child = cel->getChildElement (i);
                        const bool same = kept.bus == 0
                            ? child->hasTagName ("fx")
                            : child->hasTagName ("busFx")
                                  && child->getIntAttribute ("bus", 0) == kept.bus;
                        if (! same) continue;
                        if (sameSeen == kept.position) { at = i; break; }
                        ++sameSeen;
                        at = i + 1; // 末尾追加の候補
                    }
                    cel->insertChildElement (new juce::XmlElement (*kept.xml), at);
                    break;
                }
            }
        }
        for (auto& def : quickButtons)
        {
            auto* qel = root->createNewChildElement ("quick");
            qel->setAttribute ("name", def.name);
            qel->setAttribute ("colour", (int) def.colourArgb);
            qel->setAttribute ("empty", def.empty);
            qel->setAttribute ("hotkey", def.hotkey); // v0.36
            // 対象は「ch:バス:位置」で保存（IDは起動ごとに変わるため。
            // バス 0=共通 1=耳だけ 2=配信だけ 3=VCだけ。旧形式「ch:位置」
            // は読込側で共通として扱う v0.64.5）
            juce::StringArray refs;
            for (int id : def.targetIds)
            {
                if (id < 0) // 保持中VSTへの仮ID(v0.29.1)。自動保存では位置参照を残す
                {
                    if (! forProfile)
                    {
                        int pc, pb, pp;
                        decodePreservedId (id, pc, pb, pp);
                        refs.add (juce::String (pc) + ":" + juce::String (pb)
                                  + ":" + juce::String (pp));
                    }
                    continue;
                }
                for (int c = 0; c < channelCount(); ++c)
                    for (int target = 0; target < 4; ++target)
                    for (int i = 0; i < (int) chainOf (channels[(size_t) c], target).size(); ++i)
                        if (chainOf (channels[(size_t) c], target)[(size_t) i]->id == id)
                        {
                            // 保持中の失敗VSTが手前に挿さる分だけ位置をずらす（対象ずれ防止）
                            int pos = i;
                            if (! forProfile)
                                for (auto& kept : preservedFailedFx)
                                    if (kept.channel == c && kept.bus == target
                                        && kept.position <= pos)
                                        ++pos; // 挿さるたびに元の位置が1つ後ろへずれる
                            refs.add (juce::String (c) + ":" + juce::String (target)
                                      + ":" + juce::String (pos));
                        }
            }
            qel->setAttribute ("targets", refs.joinIntoString (","));
            if (def.eqPresetSlotId > 0) // EQプリセット切替ボタン(v0.64.2)
            {
                qel->setAttribute ("eqPresetName", def.eqPresetName);
                for (int c = 0; c < channelCount(); ++c)
                    for (int target = 0; target < 4; ++target)
                    for (int i = 0; i < (int) chainOf (channels[(size_t) c], target).size(); ++i)
                        if (chainOf (channels[(size_t) c], target)[(size_t) i]->id == def.eqPresetSlotId)
                        {
                            int pos = i;
                            if (! forProfile)
                                for (auto& kept : preservedFailedFx)
                                    if (kept.channel == c && kept.bus == target
                                        && kept.position <= pos)
                                        ++pos;
                            qel->setAttribute ("eqPresetRef",
                                               juce::String (c) + ":" + juce::String (target)
                                                   + ":" + juce::String (pos));
                        }
            }
        }
        return root;
    }

    // 戻り値: 復元できなかったFXの数（VSTが見つからない等）
    // fromProfile=true: プロファイル切替（自動起動には触らない v0.28.1）
    int applyStateXml (const juce::XmlElement& root, bool fromProfile = false)
    {
        if (loadingState) return -1; // 読込中の再入防止(v0.29.1)
        if (! root.hasTagName ("LatencyProbeState")) return -1; // 別形式XMLで全消去しない
        loadingState = true;
        pendingInitialInputType.clear(); pendingInitialInputName.clear();
        pendingInitialOutputType.clear(); pendingInitialOutputName.clear();
        initialDeviceStatusOverride.clear();
        loadMuteGate.store (true); // 適用完了まで中間状態を音に出さない(v0.29.1)
        int failures = 0;
        preservedFailedFx.clear(); // 前の構成の保持分を持ち越さない
        quickEditWindow.reset(); // 対象が入れ替わるため編集窓は閉じる
        // 押下中のアンラッチは旧定義へ解除してから持ち越さない
        // (v0.38.1: スマホ分も。残すと新定義の別ボタンへ解除がかかる)
        if (pressedQuickIndex >= 0
            && pressedQuickIndex < (int) quickButtons.size())
            setQuickTargets (quickButtons[(size_t) pressedQuickIndex], false, true);
        for (int idx : remotePressedIndices)
            if (idx >= 0 && idx < (int) quickButtons.size())
                setQuickTargets (quickButtons[(size_t) idx], false, true);
        remotePressedIndices.clear();
        remotePressedAtMs.clear();
        pressedQuickIndex = -1; dragQuickIndex = -1; dragHoverQuickIndex = -1; momentarySlotId = -1;
        mergeBaseIndex = -1; mergeSelectedIndices.clear();
        // ホットキーの一時状態も持ち越さない(v0.36.1。押下中・割り当て
        // 待ちのまま切替すると新しい定義へ解除/割り当てがかかる)
        for (int idx : pressedHotkeyIndices)
            if (idx >= 0 && idx < (int) quickButtons.size())
                setQuickTargets (quickButtons[(size_t) idx], false, true);
        pressedHotkeyIndices.clear();
        hotkeyDownDescs.clear();
        hotkeyCaptureTarget = -1;
        // 元の位置→復元後スロットID（失敗は-1）。[ch][0=共通 1=耳 2=配信 3=VC]
        std::vector<int> loadedIdByPos[maxChannels][4];
        // チャンネル数(v0.29): 属性が無い旧設定はchannel要素の数から決める
        {
            int count = root.getIntAttribute ("numChannels", 0);
            if (count <= 0)
            {
                count = 0;
                for (auto* cel : root.getChildIterator())
                    if (cel->hasTagName ("channel"))
                        count = juce::jmax (count, cel->getIntAttribute ("index", 0) + 1);
                if (count <= 0) count = 2;
            }
            numChannels.store (juce::jlimit (1, maxChannels, count));
            for (auto& win : settingsWindows) win.reset();
            if (fxChannel >= channelCount()) fxChannel = 0;
            spectrumChannel.store (juce::jlimit (0, channelCount() - 1,
                                                 spectrumChannel.load()));
        }
        currentProfileName = root.getStringAttribute ("profile");
        verticalLayout = root.getBoolAttribute ("verticalLayout", false);
        layoutButton.setToggleState (verticalLayout, juce::dontSendNotification);
        layoutButton.setButtonText (verticalLayout
            ? juce::String::fromUTF8 ("縦表示（クリックで横）")
            : juce::String::fromUTF8 ("横表示（クリックで縦）"));
        mixMonitor.store (root.getBoolAttribute ("mixMonitor", false));
        mixMonitorToggle.setToggleState (mixMonitor.load(), juce::dontSendNotification);
        // DIRECT押下時の耳音量(v0.60)。旧設定は初期状態=耳フェーダーのまま。
        // 復元でDIRECTがONでも、ここでは耳音量を書き換えない
        // (起動・プロファイル切替の瞬間に急に鳴らさないため)。
        directAutoUnity.store (root.getBoolAttribute ("directAutoUnity", false));
        directAutoUnityToggle.setToggleState (directAutoUnity.load(),
                                              juce::dontSendNotification);
        // VCバス→APO送信(v0.61): 起動・プロファイル切替では必ずOFF。
        // ONのまま終了/切替しても、無操作で相手の聞く音がVCバス
        // (VC送り0なら無音)に切り替わらないようにする(監査指摘)。
        // 使う時は設定「出力分け」で毎回手動ONする。
        apoVcToggle.setToggleState (false, juce::dontSendNotification);
        apoVcSender.setDesired (false);
        // 配信バス→OBS直結(v0.63)も同様に必ずOFFから始める。
        obsStreamToggle.setToggleState (false, juce::dontSendNotification);
        obsStreamSender.setDesired (false);
        faderLayer.store (juce::jlimit (0, 2, root.getIntAttribute ("faderLayer", 1))); // v0.35 旧設定は配信
        for (int i = 0; i < 3; ++i) // レイヤー名(v0.58.1 旧設定は既定の耳/配/VC)
        {
            auto name = root.getStringAttribute ("layerName" + juce::String (i)).trim();
            if (name.isEmpty()) name = defaultLayerName (i);
            if (name.length() > 8) name = name.substring (0, 8);
            faderLayerNames[(size_t) i] = name;
        }
        // モニター/ドック配置(v0.52)。旧設定は基本設定・表示あり・上・右が既定
        monitorMode = juce::jlimit (0, 2, root.getIntAttribute ("monitorMode", 2));
        monitorVisible = root.getBoolAttribute ("monitorVisible", true);
        monitorMinimised = root.getBoolAttribute ("monitorMinimised", false);
        monitorBelowChannels = root.getBoolAttribute ("monitorBelowChannels", false);
        quickVisible = root.getBoolAttribute ("quickVisible", true);
        quickOnLeft = root.getBoolAttribute ("quickOnLeft", false);
        deviceInfoVisible = root.getBoolAttribute ("deviceInfoVisible", true);
        setUiTheme (root.getIntAttribute ("uiTheme", 0)); // 色テーマ(v0.57 旧設定は現状)
        if (monitorMode == 1 && monitorVisible && ! monitorMinimised
            && ! (fxWindow != nullptr && fxWindow->isVisible()))
            attachFxControlsToMonitor();
        muteHotkey   = root.getStringAttribute ("muteHotkey", "M");     // v0.36 旧設定は既定キー
        soloHotkey   = root.getStringAttribute ("soloHotkey", "S");
        directHotkey = root.getStringAttribute ("directHotkey", "D");
        globalHotkeys = root.getBoolAttribute ("globalHotkeys", false); // v0.37
        {   // 音声ファイル再生(v0.39)。旧設定に無ければ空のまま。
            // 復元時は自動再生しない（開いた瞬間に鳴らさない）。
            playerPlaying.store (false);
            playerEnded.store (false);
            playlist.clear();
            playlistIndex = -1;
            // 前の構成の曲・設定を持ち越さない(v0.39.1)。旧プロファイル
            // (filePlayer無し)へ切り替えても前の曲が再生できてしまっていた。
            // NaNはjlimitを通り抜けるので有限チェックもする。
            playerClearLoaded();
            playerRepeat.store (0);
            playerShuffle.store (false);
            playerSpeed.store (1.0f);
            playerPitch.store (0);
            playerGain.store (0.7f);
            playerLoopA.store (-1.0);
            playerLoopB.store (-1.0);
            if (auto* pel = root.getChildByName ("filePlayer"))
            {
                playerRepeat.store (juce::jlimit (0, 2, pel->getIntAttribute ("repeat", 0)));
                playerShuffle.store (pel->getBoolAttribute ("shuffle", false));
                const double spd = pel->getDoubleAttribute ("speed", 1.0);
                playerSpeed.store (std::isfinite (spd)
                    ? juce::jlimit (0.25f, 2.0f, (float) spd) : 1.0f);
                playerPitch.store (juce::jlimit (-12, 12,
                    pel->getIntAttribute ("pitch", 0)));
                const double gn = pel->getDoubleAttribute ("gain", 0.7);
                playerGain.store (std::isfinite (gn)
                    ? juce::jlimit (0.0f, 1.5f, (float) gn) : 0.7f);
                const double la = pel->getDoubleAttribute ("loopA", -1.0);
                const double lb = pel->getDoubleAttribute ("loopB", -1.0);
                playerLoopA.store (std::isfinite (la) ? la : -1.0);
                playerLoopB.store (std::isfinite (lb) ? lb : -1.0);
                for (auto* tel : pel->getChildIterator())
                    if (tel->hasTagName ("track"))
                        playlist.push_back (juce::File (tel->getStringAttribute ("path")));
                const int idx = pel->getIntAttribute ("index", -1);
                if (idx >= 0 && idx < (int) playlist.size())
                    playerLoadIndex (idx, false);
            }
        }
        if (! fromProfile)
            tutorialSeen = root.getBoolAttribute ("tutorialSeen", false);
        if (! fromProfile)
            playlistDeleteConfirmSkip = root.getBoolAttribute (
                "playlistDeleteConfirmSkip", false); // v0.50 旧設定は確認あり
        // 出力分け(v0.34)。旧設定は耳=メイン、配信/VC=未割当が既定。
        // 実際のデバイス適用は読込の最後にまとめて行う。
        for (int b = 0; b < 3; ++b)
        {
            auto& bus = outputBuses[(size_t) b];
            bus.mode.store (b == 0 ? 1 : 0);
            bus.desiredType.clear(); bus.desiredName.clear();
            bus.gain.store (1.0f);
            bus.gainSlider.setValue (1.0, juce::dontSendNotification);
        }
        for (auto* bel : root.getChildIterator())
        {
            if (! bel->hasTagName ("outputBus")) continue;
            const int b = bel->getIntAttribute ("index", -1);
            if (b < 0 || b >= 3) continue;
            auto& bus = outputBuses[(size_t) b];
            bus.mode.store (juce::jlimit (0, 2, bel->getIntAttribute ("mode", b == 0 ? 1 : 0)));
            bus.desiredType = bel->getStringAttribute ("type");
            bus.desiredName = bel->getStringAttribute ("name");
            if (bus.mode.load() != 2) { bus.desiredType.clear(); bus.desiredName.clear(); }
            bus.gain.store (juce::jlimit (0.0f, 1.5f,
                (float) bel->getDoubleAttribute ("gain", 1.0)));
            bus.gainSlider.setValue (bus.gain.load(), juce::dontSendNotification);
        }
        feedTargetFactor.store (juce::jlimit (0.5f, 2.0f,
            (float) root.getDoubleAttribute ("feedTargetFactor", 1.0)));
        feedTargetSlider.setValue (feedTargetFactor.load(), juce::dontSendNotification);
        for (auto& feed : feeds)
            feed.targetFactor.store (feedTargetFactor.load());
        syncMode.store (juce::jlimit (0, 2, root.getIntAttribute ("syncMode", 0)));
        syncMaster.store (juce::jlimit (0, channelCount() - 1,
                                        root.getIntAttribute ("syncMaster", 0)));
        rebuildSyncBoxes();
        padColumns = juce::jlimit (1, 8, root.getIntAttribute ("padColumns", 3));
        padRows = juce::jlimit (1, 8, root.getIntAttribute ("padRows", 2));
        setPadAlwaysOnTop (root.getBoolAttribute ("padAlwaysOnTop", false));
        if (! fromProfile && root.hasAttribute ("autoStart"))
        {
            // 自動保存からの復元でのみ登録を合わせる。プロファイル切替では
            // レジストリを無言で書き換えない（旧プロファイルのautoStart属性も無視 v0.28.1）。
            const bool wantAutoStart = root.getBoolAttribute ("autoStart", false);
            if (wantAutoStart != isAutoStartRegistered()
                && ! applyAutoStart (wantAutoStart))
                soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ 自動起動の登録を復元できませんでした"),
                                         juce::dontSendNotification);
            refreshAutoStartUi(); // 表示は実際の登録状態に合わせる
        }
        if (auto* duck = root.getChildByName ("ducking"))
        {
            duckEnabled.store (duck->getBoolAttribute ("enabled", false));
            duckToggle.setToggleState (duckEnabled.load(), juce::dontSendNotification);
            duckAmountDb.store ((float) duck->getDoubleAttribute ("amountDb", 12.0));
            duckAmountSlider.setValue (duckAmountDb.load(), juce::dontSendNotification);
            duckSpeed.store ((float) duck->getDoubleAttribute ("speed", 5.0));
            duckSpeedSlider.setValue (duckSpeed.load(), juce::dontSendNotification);
            const int nCh = channelCount();
            int src = juce::jlimit (0, nCh - 1, duck->getIntAttribute ("source", 0));
            int tgt = juce::jlimit (0, nCh - 1, duck->getIntAttribute ("target", 1));
            if (nCh > 1 && src == tgt) tgt = (src + 1) % nCh; // 同じch同士にしない
            duckSource.store (src);
            duckTarget.store (tgt);
            rebuildDuckBoxes();
            duckThresholdDb.store (juce::jlimit (-60.0f, -10.0f,
                (float) duck->getDoubleAttribute ("thresholdDb", -36.0)));
            duckThresholdSlider.setValue (duckThresholdDb.load(), juce::dontSendNotification);
        }
        initialInputChannelL.store (juce::jlimit (0, 63,
            root.getIntAttribute ("initialInputChannelL", 0)));
        initialInputChannelR.store (juce::jlimit (0, 63,
            root.getIntAttribute ("initialInputChannelR", 1)));
        initialOutputChannelL.store (juce::jlimit (0, 63,
            root.getIntAttribute ("initialOutputChannelL", 0)));
        initialOutputChannelR.store (juce::jlimit (0, 63,
            root.getIntAttribute ("initialOutputChannelR", 1)));
        // メインデバイスを先に戻す（各chの「メインと同じ」判定を正しくするため）
        if (auto* mainDev = root.getChildByName ("mainDevice"))
        {
            const auto type = mainDev->getStringAttribute ("type");
            if (type.isNotEmpty() && type != deviceManager.getCurrentAudioDeviceType())
                deviceManager.setCurrentAudioDeviceType (type, true);
            auto setup = deviceManager.getAudioDeviceSetup();
            const auto inName = mainDev->getStringAttribute ("input");
            const auto outName = mainDev->getStringAttribute ("output");
            setup.inputDeviceName = inName;   // 空=入力なしも意図として戻す
            setup.outputDeviceName = outName;
            const double sr = mainDev->getDoubleAttribute ("sampleRate", 0.0);
            const int buf = mainDev->getIntAttribute ("bufferSize", 0);
            if (mainDev->hasAttribute ("inputChannels"))
            {
                setup.inputChannels.parseString (
                    mainDev->getStringAttribute ("inputChannels"), 2);
                setup.useDefaultInputChannels = false;
            }
            if (mainDev->hasAttribute ("outputChannels"))
            {
                setup.outputChannels.parseString (
                    mainDev->getStringAttribute ("outputChannels"), 2);
                setup.useDefaultOutputChannels = false;
            }
            if (! mainDev->hasAttribute ("inputChannels")
                && ! mainDev->hasAttribute ("outputChannels"))
            {   // 旧プロファイル: pairから組み直す(v0.64.4監査)
                setup.inputChannels = activePairMask (
                    initialInputChannelL.load(), initialInputChannelR.load());
                setup.outputChannels = activePairMask (
                    initialOutputChannelL.load(), initialOutputChannelR.load());
                setup.useDefaultInputChannels = false;
                setup.useDefaultOutputChannels = false;
            }
            setup.useDefaultInputChannels = mainDev->getBoolAttribute (
                "useDefaultInputChannels", setup.useDefaultInputChannels);
            setup.useDefaultOutputChannels = mainDev->getBoolAttribute (
                "useDefaultOutputChannels", setup.useDefaultOutputChannels);
            if (sr > 0.0) setup.sampleRate = sr;
            if (buf > 0)  setup.bufferSize = buf;
            const auto restoreError = deviceManager.setAudioDeviceSetup (setup, true);
            if (restoreError.isNotEmpty() && type.isNotEmpty())
            {
                // 開けなかった組み合わせを自動保存で消さない(v0.64.3監査)
                preservedMainDeviceType = type;
                preservedMainInputName = inName;
                preservedMainOutputName = outName;
                preservedMainSampleRate = sr;
                preservedMainBufferSize = buf;
                preservedMainInputChannels = setup.inputChannels;
                preservedMainOutputChannels = setup.outputChannels;
                preservedMainUseDefaultInput = setup.useDefaultInputChannels;
                preservedMainUseDefaultOutput = setup.useDefaultOutputChannels;
            }
            else
            {
                preservedMainDeviceType.clear();
                preservedMainInputName.clear();
                preservedMainOutputName.clear();
            }
        }
        // 既存チェーンとクイックボタンを入れ替える
        {
            const juce::ScopedLock lock (chainLock);
            for (auto& ch : channels)
            {
                ch.chain.clear();
                for (auto& bc : ch.busChains) bc.clear();
            }
        }
        quickButtons.clear();
        bool seenChannel[maxChannels] = {};
        std::map<std::pair<int, int>, int> linkRemap; // 旧linkId→新(v0.64.8)
        for (auto* cel : root.getChildIterator())
        {
            if (! cel->hasTagName ("channel")) continue;
            const int c = cel->getIntAttribute ("index", -1);
            if (c < 0 || c >= channelCount()) continue;
            seenChannel[c] = true;
            auto& ch = channels[(size_t) c];
            ch.nameEditor.setText (cel->getStringAttribute ("name", ch.nameEditor.getText()), false);
            const int src = juce::jlimit (0, 3, cel->getIntAttribute ("inputSource", c == 0 ? 0 : 1));
            ch.inputSource.store (src);
            ch.inputBox.setSelectedId (src + 1, juce::dontSendNotification);
            auto setSlider = [] (juce::Slider& sl, std::atomic<float>& target, double v)
            {
                sl.setValue (v, juce::dontSendNotification);
                target.store ((float) sl.getValue());
            };
            setSlider (ch.inGainSlider, ch.inGainDb, cel->getDoubleAttribute ("inGainDb", 0.0));
            setSlider (ch.streamSlider, ch.streamGain, cel->getDoubleAttribute ("streamGain", 1.0));
            setSlider (ch.talkbackSlider, ch.talkbackGain, cel->getDoubleAttribute ("talkbackGain", 0.0));
            setSlider (ch.panSlider, ch.panValue, cel->getDoubleAttribute ("pan", 0.0));
            {   // レイヤー別M(v0.64.6)。新属性があればそれを、無ければ
                // 旧"muted"を全バスへ移行する(旧設定・旧プロファイル
                // がそのまま読める)。新属性が一部欠けた場合は旧値を
                // そのバスの既定にする。
                const bool legacyMuted = cel->getBoolAttribute ("muted", false);
                for (int b = 0; b < 3; ++b)
                    ch.busMuted[(size_t) b].store (
                        cel->getBoolAttribute ("busMuted" + juce::String (b),
                                               legacyMuted));
            }
            // Mボタン表示は読込末尾のrefreshFaderLayerで合わせ直す。
            ch.solo.store (cel->getBoolAttribute ("solo", false));
            ch.soloButton.setToggleState (ch.solo.load(), juce::dontSendNotification);
            ch.soloButton.setColour (juce::TextButton::buttonOnColourId, ui::amber);
            ch.desiredType = cel->getStringAttribute ("deviceType");
            ch.desiredName = cel->getStringAttribute ("deviceName");
            // トークバック取り出し・同期(v0.32)。旧設定はFX後・同期なしが既定。
            // 遅延線は前設定の音が残らないようリセットし、量はクロスフェードで再適用。
            ch.talkbackTap.store (juce::jlimit (0, 2,
                cel->getIntAttribute ("talkbackTap", 1)));
            ch.talkbackTapBox.setSelectedId (ch.talkbackTap.load() + 1,
                                             juce::dontSendNotification);
            setSlider (ch.vcSlider, ch.vcGain,
                       juce::jlimit (0.0, 1.5, cel->getDoubleAttribute ("vcGain", 1.0)));
            ch.direct.store (cel->getBoolAttribute ("direct", false));
            ch.directButton.setToggleState (ch.direct.load(), juce::dontSendNotification);
            // 最小化/非表示(v0.64.2)。旧設定は通常表示。音には触らない。
            ch.stripDisplay = juce::jlimit (0, 2,
                cel->getIntAttribute ("stripDisplay", 0));
            ch.lastVcL.store (0.0f); ch.lastVcR.store (0.0f);
            ch.lastStreamL.store (0.0f); ch.lastStreamR.store (0.0f);
            ch.syncBaseMs.store (juce::jlimit (0.0f, 200.0f,
                (float) cel->getDoubleAttribute ("syncBaseMs", 0.0)));
            setSlider (ch.syncTrimSlider, ch.syncTrimMs,
                       juce::jlimit (-50.0, 50.0,
                                     cel->getDoubleAttribute ("syncTrimMs", 0.0)));
            ch.syncResetPending.store (true); // 遅延線は音声側で空にする(v0.64.5監査)
            ch.lastTbL.store (0.0f); ch.lastTbR.store (0.0f);
            ch.syncSnapPending.store (true);
            std::vector<std::unique_ptr<PluginSlot>> newChains[4];
            for (auto* fel : cel->getChildIterator())
            {
                // 共通="fx"、バス専用="busFx"+bus属性(v0.64.5)。旧設定は
                // "fx"だけなのでそのまま共通へ入る。
                const bool isBusFx = fel->hasTagName ("busFx");
                if (! isBusFx && ! fel->hasTagName ("fx")) continue;
                const int bus = isBusFx
                    ? juce::jlimit (1, 3, fel->getIntAttribute ("bus", 1)) : 0;
                const auto kind = (SlotKind) fel->getIntAttribute ("kind", 0);
                std::unique_ptr<PluginSlot> slot;
                if (kind == SlotKind::vst)
                {
                    juce::PluginDescription desc;
                    bool haveDesc = false;
                    for (auto* child : fel->getChildIterator())
                        if (desc.loadFromXml (*child)) haveDesc = true;
                    juce::MemoryBlock state;
                    const auto stateText = fel->getStringAttribute ("state");
                    if (stateText.isNotEmpty())
                        state.fromBase64Encoding (stateText);
                    juce::String error;
                    if (haveDesc)
                        slot = makeVstSlot (desc, state.getSize() > 0 ? &state : nullptr, error);
                    if (slot == nullptr)
                    {   // 見つからないVSTは飛ばして数える。保存データ自体は保持し、
                        // 自動保存で消えないようにする(v0.28.1)
                        ++failures;
                        auto keptXml = std::make_unique<juce::XmlElement> (*fel);
                        {
                            const int oldLink = fel->getIntAttribute ("linkId", 0);
                            if (oldLink > 0 && bus > 0)
                            {
                                const auto key = std::make_pair (c, oldLink);
                                if (linkRemap.count (key) == 0)
                                    linkRemap[key] = nextLinkId++;
                                keptXml->setAttribute ("linkId", linkRemap[key]);
                            }
                        }
                        preservedFailedFx.push_back (
                            { c, bus, (int) loadedIdByPos[c][bus].size(),
                              std::move (keptXml) });
                        loadedIdByPos[c][bus].push_back (-1);
                        continue;
                    }
                }
                else
                {
                    slot = makeBuiltinSlot (kind, fel->getStringAttribute ("name"));
                    juce::StringArray vals;
                    vals.addTokens (fel->getStringAttribute ("params"), ",", "");
                    for (int i = 0; i < juce::jmin (40, vals.size()); ++i)
                        slot->params[(size_t) i].store (vals[i].getFloatValue());
                }
                slot->id = nextSlotId++;
                {
                    const int oldLink = fel->getIntAttribute ("linkId", 0);
                    if (oldLink > 0 && bus > 0)
                    {
                        const auto key = std::make_pair (c, oldLink);
                        if (linkRemap.count (key) == 0)
                            linkRemap[key] = nextLinkId++;
                        slot->linkId = linkRemap[key];
                    }
                }
                loadedIdByPos[c][bus].push_back (slot->id);
                if (slot->kind == SlotKind::eq) // EQプリセット復元(v0.64.2)
                {
                    std::vector<int> keptOrigIndex; // 捨てた分だけ適用中indexを寄せる
                    int origIndex = -1;
                    for (auto* pel : fel->getChildIterator())
                    {
                        if (! pel->hasTagName ("eqPreset")) continue;
                        ++origIndex;
                        if ((int) slot->eqPresets.size() >= 32) break;
                        auto pname = pel->getStringAttribute ("name").trim();
                        if (pname.isEmpty()) continue;
                        if (pname.length() > 32) pname = pname.substring (0, 32);
                        bool dup = false;
                        for (auto& existing : slot->eqPresets)
                            if (existing.name == pname) dup = true;
                        if (dup) continue;
                        juce::StringArray pvals;
                        pvals.addTokens (pel->getStringAttribute ("params"), ",", "");
                        PluginSlot::EqPreset preset;
                        preset.name = pname;
                        // 欠けた値は今のEQ値で補い、範囲外/非有限は丸める
                        for (int i = 0; i < 33; ++i)
                        {
                            double v = i < pvals.size()
                                           ? pvals[i].getDoubleValue()
                                           : (double) slot->params[(size_t) i].load();
                            if (! std::isfinite (v))
                                v = (double) slot->params[(size_t) i].load();
                            if (i < 30)
                                v = (i % 3 == 0) ? juce::jlimit (20.0, 20000.0, v)
                                  : (i % 3 == 1) ? juce::jlimit (-15.0, 15.0, v)
                                                 : juce::jlimit (0.3, 10.0, v);
                            else if (i < 32)
                                v = v < 0.5 ? 0.0 : 1.0;
                            else
                                v = juce::jlimit (0.0, 2.0, std::round (v));
                            preset.values[(size_t) i] = (float) v;
                        }
                        slot->eqPresets.push_back (std::move (preset));
                        keptOrigIndex.push_back (origIndex);
                    }
                    const int pidx = fel->getIntAttribute ("eqPresetIndex", -1);
                    slot->eqPresetIndex = -1;
                    for (int i = 0; i < (int) keptOrigIndex.size(); ++i)
                        if (keptOrigIndex[(size_t) i] == pidx)
                            slot->eqPresetIndex = i;
                }
                slot->momentary.store (fel->getBoolAttribute ("momentary", false));
                if (slot->kind == SlotKind::beep || slot->momentary.load())
                {   // BEEPとモーメンタリFXは保存値によらず必ずバイパス開始
                    // (v0.28.1/v0.29.1)。旧版でON保存された設定でも起動直後に鳴らない。
                    slot->smoothedGain = 0.0f;
                    slot->setBypassed (true);
                }
                else
                    slot->setBypassed (fel->getBoolAttribute ("bypassed", false));
                newChains[bus].push_back (std::move (slot));
            }
            const juce::ScopedLock lock (chainLock);
            ch.chain = std::move (newChains[0]);
            for (int b = 0; b < 3; ++b)
                ch.busChains[(size_t) b] = std::move (newChains[b + 1]);
        }
        sanitizeLinkedFx(); // 連携の整合と同期基準(v0.64.8)
        for (auto* qel : root.getChildIterator())
        {
            if (! qel->hasTagName ("quick")) continue;
            QuickButtonDef def;
            def.name = qel->getStringAttribute ("name");
            def.colourArgb = (juce::uint32) qel->getIntAttribute ("colour", 0);
            def.empty = qel->getBoolAttribute ("empty", false);
            def.hotkey = qel->getStringAttribute ("hotkey"); // v0.36
            juce::StringArray refs;
            refs.addTokens (qel->getStringAttribute ("targets"), ",", "");
            for (auto& ref : refs)
            {
                // 新形式「ch:バス:位置」/ 旧形式「ch:位置」=共通(v0.64.5)
                juce::StringArray parts;
                parts.addTokens (ref, ":", "");
                if (parts.size() < 2) continue;
                const int c = parts[0].getIntValue();
                const int bus = parts.size() >= 3
                    ? juce::jlimit (0, 3, parts[1].getIntValue()) : 0;
                const int pos = parts[parts.size() >= 3 ? 2 : 1].getIntValue();
                if (c >= 0 && c < channelCount() && pos >= 0
                    && pos < (int) loadedIdByPos[c][bus].size())
                {
                    const int realId = loadedIdByPos[c][bus][(size_t) pos];
                    // 復元失敗VSTは仮ID(負値)で対象を保持し、自動保存で
                    // 参照が消えないようにする(v0.29.1)
                    def.targetIds.push_back (realId >= 0 ? realId
                                                         : preservedId (c, bus, pos));
                }
            }
            {   // EQプリセット切替ボタン(v0.64.2): 位置参照→実IDへ
                const auto eqRef = qel->getStringAttribute ("eqPresetRef");
                auto eqName = qel->getStringAttribute ("eqPresetName").trim();
                if (eqName.length() > 32) eqName = eqName.substring (0, 32);
                if (eqRef.isNotEmpty() && eqName.isNotEmpty())
                {
                    // 新形式「ch:バス:位置」/ 旧形式「ch:位置」=共通(v0.64.5)
                    juce::StringArray parts;
                    parts.addTokens (eqRef, ":", "");
                    const int c = parts.size() >= 2 ? parts[0].getIntValue() : -1;
                    const int bus = parts.size() >= 3
                        ? juce::jlimit (0, 3, parts[1].getIntValue()) : 0;
                    const int pos = parts.size() >= 3 ? parts[2].getIntValue()
                                  : parts.size() == 2 ? parts[1].getIntValue() : -1;
                    if (c >= 0 && c < channelCount() && pos >= 0
                        && pos < (int) loadedIdByPos[c][bus].size()
                        && loadedIdByPos[c][bus][(size_t) pos] >= 0)
                    {
                        // EQ以外のスロットを指す参照は受け入れない(v0.64.2監査)
                        const int realId = loadedIdByPos[c][bus][(size_t) pos];
                        if (auto* sl = slotById (realId);
                            sl != nullptr && sl->kind == SlotKind::eq)
                        {
                            def.eqPresetSlotId = realId;
                            def.eqPresetName = eqName;
                        }
                    }
                }
            }
            quickButtons.push_back (std::move (def));
        }
        // 要素が無いchは前設定を持ち越さず初期状態へ(v0.29.1)
        for (int c = 0; c < channelCount(); ++c)
            if (! seenChannel[c])
            {
                resetChannelDefaults (c);
                channels[(size_t) c].setAllBusMuted (true); // IN1二重を避ける(全バスM v0.64.6)
            }
        // 使わないストリップは初期状態に戻して隠す
        for (int c = channelCount(); c < maxChannels; ++c)
        {
            closeExternalInput (c);
            resetChannelDefaults (c);
        }
        // 復元で対象chが非表示なら、見えているchへ対象を寄せる(v0.64.2)。
        // 全部非表示なら対象はそのまま(表示メニューから戻せる)。
        if (fxChannel >= 0 && fxChannel < channelCount()
            && channels[(size_t) fxChannel].stripDisplay == 2)
            for (int i = 0; i < channelCount(); ++i)
                if (channels[(size_t) i].stripDisplay != 2)
                { fxChannel = i; spectrumChannel.store (i); break; }
        {   // スペアナ対象だけ非表示chに残る組み合わせも寄せる(v0.64.2監査)
            const int sp = spectrumChannel.load();
            if (sp >= 0 && sp < channelCount()
                && channels[(size_t) sp].stripDisplay == 2
                && fxChannel >= 0 && fxChannel < channelCount()
                && channels[(size_t) fxChannel].stripDisplay != 2)
                spectrumChannel.store (fxChannel);
        }
        rebuildDuckBoxes();
        refreshChannelVisibility();
        populateInputDevices (false);
        for (int c = 0; c < channelCount(); ++c) applyInputSelection (c);
        populateOutputDevices(); // 出力分けの割当を適用(v0.34)
        applyAllOutputBuses(); // 共用バスの取り残し防止(v0.36.1)
        if (preservedMainDeviceType.isNotEmpty())
            initialDeviceStatusOverride = juce::String::fromUTF8 (
                "⚠ 保存したメイン デバイスを開けませんでした。接続すると次回起動で戻ります: ")
                + preservedMainOutputName + " [" + preservedMainDeviceType + "]";
        populateInitialDeviceBoxes(); // 復元した入出力へ追随(v0.64.3)
        updateSoloStatus();
        chainList.updateContent();
        refreshQuick();
        refreshFaderLayer(); // v0.35 復元値を選択レイヤーで並べる
        resized();
        repaint();
        if (fxWindow != nullptr && fxWindow->isVisible())
            fxWindow->setName (juce::String::fromUTF8 ("FX+ ")
                               + channels[(size_t) fxChannel].nameEditor.getText()
                               + versionSuffix());
        chainList.deselectAllRows(); // 旧チェーンの選択行を持ち越さない(v0.29.1)
        if (syncPadUi) syncPadUi(); // PAD窓の表示を設定に合わせる(v0.29.1)
        lastAutosavedText.clear(); // 次の自動保存でこの状態を書き込む
        lastCheapSignature.clear();
        loadMuteGate.store (false);
        loadingState = false;
        return failures;
    }

    // 一時ファイルへ書いてから置換する(v0.28.1)。書込途中の終了で
    // 設定ファイル自体が壊れた中身になるのを避ける。
    static bool writeXmlToFile (const juce::File& file, const juce::XmlElement& xml)
    {
        file.getParentDirectory().createDirectory();
        const auto temp = file.getSiblingFile (file.getFileName() + ".tmp");
        if (! xml.writeTo (temp))
        {
            temp.deleteFile();
            return false;
        }
        if (! temp.moveFileTo (file))
        {
            temp.deleteFile();
            return false;
        }
        return true;
    }
    bool writeStateToFile (const juce::File& file) // プロファイル保存用
    {
        auto xml = createStateXml (true);
        return writeXmlToFile (file, *xml);
    }
    // 全保存（VST状態blob取得込み）。戻り値: 書けた/書く必要がなかった=true
    bool saveAutosaveNow()
    {
        if (loadingState) return false;
        auto xml = createStateXml();
        const auto text = xml->toString();
        if (text == lastAutosavedText)
        {
            lastCheapSignature = createStateXml (false, false)->toString();
            ticksSinceFullSave = 0;
            return true;
        }
        if (! writeXmlToFile (autosaveFile(), *xml))
            return false; // 署名を更新しないので次回チェックで再試行する
        lastAutosavedText = text;
        lastCheapSignature = createStateXml (false, false)->toString();
        ticksSinceFullSave = 0;
        return true;
    }
    void loadAutosave()
    {
        auto file = autosaveFile();
        if (! file.existsAsFile()) return;
        if (auto xml = juce::XmlDocument::parse (file))
        {
            const int failures = applyStateXml (*xml);
            if (failures < 0) return; // 設定形式でないファイルは適用しない(v0.29.1)
            if (currentProfileName.isNotEmpty())
            {
                profileNameEditor.setText (currentProfileName, false);
                for (int i = 0; i < profileBox.getNumItems(); ++i)
                    if (profileBox.getItemText (i) == currentProfileName)
                        profileBox.setSelectedItemIndex (i, juce::dontSendNotification);
            }
            statusLabel.setText (juce::String::fromUTF8 ("前回の設定を復元しました")
                                     + (failures > 0
                                            ? juce::String::fromUTF8 ("（復元できないVSTが")
                                                  + juce::String (failures)
                                                  + juce::String::fromUTF8 ("個ありました）")
                                            : juce::String()),
                                 juce::dontSendNotification);
            if (failures > 0)
                soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ 復元できないVSTが")
                                             + juce::String (failures)
                                             + juce::String::fromUTF8 ("個ありました（保存データは自動保存に保持中。プラグインが戻れば次回復元）"),
                                         juce::dontSendNotification);
        }
    }
    void refreshProfileList()
    {
        const auto keep = currentProfileName;
        profileBox.clear (juce::dontSendNotification);
        auto files = profilesDir().findChildFiles (juce::File::findFiles, false, "*.xml");
        juce::StringArray names;
        for (auto& f : files) names.add (f.getFileNameWithoutExtension());
        names.sort (true);
        for (int i = 0; i < names.size(); ++i)
        {
            profileBox.addItem (names[i], i + 1);
            if (names[i] == keep)
                profileBox.setSelectedItemIndex (i, juce::dontSendNotification);
        }
    }
    // 保存・切替・削除で優先順位を揃える: 名前入力欄に文字があればそれを優先(v0.28.1)
    juce::String profileNameFromUi() const
    {
        auto name = profileNameEditor.getText().trim();
        if (name.isEmpty()) name = profileBox.getText().trim();
        return name;
    }
    void saveProfile()
    {
        if (loadingState) return;
        auto name = profileNameFromUi();
        if (name.isEmpty())
        {
            soloStatusLabel.setText (juce::String::fromUTF8 ("プロファイル名を入力してから保存してください"),
                                     juce::dontSendNotification);
            return;
        }
        name = profileFile (name).getFileNameWithoutExtension(); // 使えない文字は置換後の名前で統一
        const auto previousProfileName = currentProfileName;
        currentProfileName = name; // ファイル内にもこの名前で書く
        if (writeStateToFile (profileFile (name)))
        {
            refreshProfileList();
            profileNameEditor.setText (name, false);
            statusLabel.setText (juce::String::fromUTF8 ("プロファイル保存: ") + name,
                                 juce::dontSendNotification);
            if (! preservedFailedFx.empty())
                soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ 復元できないVSTが")
                                             + juce::String ((int) preservedFailedFx.size())
                                             + juce::String::fromUTF8 ("個あり、このプロファイルには含まれていません（自動保存側には保持中）"),
                                         juce::dontSendNotification);
            saveAutosaveNow();
        }
        else
        {
            currentProfileName = previousProfileName;
            soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ プロファイル保存に失敗しました: ") + name,
                                     juce::dontSendNotification);
        }
    }
    void loadSelectedProfile()
    {
        if (loadingState) return;
        auto name = profileNameFromUi();
        if (name.isEmpty())
        {
            soloStatusLabel.setText (juce::String::fromUTF8 ("切り替えるプロファイルを選ぶか、名前を入力してください"),
                                     juce::dontSendNotification);
            return;
        }
        auto file = profileFile (name);
        name = file.getFileNameWithoutExtension();
        if (! file.existsAsFile())
        {
            soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ プロファイルが見つかりません: ") + name
                                         + juce::String::fromUTF8 ("（名前入力欄の文字が優先されます）"),
                                     juce::dontSendNotification);
            return;
        }
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr)
        {
            soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ プロファイルを読み込めませんでした（壊れている可能性）: ") + name,
                                     juce::dontSendNotification);
            return;
        }
        {
            const int failures = applyStateXml (*xml, true); // 自動起動には触らない
            if (failures < 0)
            {
                soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ このファイルは設定形式ではありません: ") + name,
                                         juce::dontSendNotification);
                return;
            }
            currentProfileName = name;
            profileNameEditor.setText (name, false);
            refreshProfileList();
            statusLabel.setText (juce::String::fromUTF8 ("プロファイル切替: ") + name
                                     + (failures > 0
                                            ? juce::String::fromUTF8 ("（復元できないVSTが")
                                                  + juce::String (failures)
                                                  + juce::String::fromUTF8 ("個）")
                                            : juce::String()),
                                 juce::dontSendNotification);
            if (failures > 0)
                soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ 復元できないVSTが")
                                             + juce::String (failures)
                                             + juce::String::fromUTF8 ("個ありました（保存データは自動保存に保持中）"),
                                         juce::dontSendNotification);
            saveAutosaveNow();
        }
    }
    void deleteSelectedProfile()
    {
        if (loadingState) return;
        auto name = profileNameFromUi();
        if (name.isEmpty())
        {
            soloStatusLabel.setText (juce::String::fromUTF8 ("削除するプロファイルを選ぶか、名前を入力してください"),
                                     juce::dontSendNotification);
            return;
        }
        auto file = profileFile (name);
        name = file.getFileNameWithoutExtension();
        if (! file.existsAsFile())
        {
            soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ プロファイルが見つかりません: ") + name
                                         + juce::String::fromUTF8 ("（名前入力欄の文字が優先されます）"),
                                     juce::dontSendNotification);
            return;
        }
        if (! file.deleteFile())
        {
            soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ プロファイル削除に失敗しました: ") + name,
                                     juce::dontSendNotification);
            return;
        }
        if (currentProfileName == name) currentProfileName.clear();
        profileNameEditor.clear();
        refreshProfileList();
        statusLabel.setText (juce::String::fromUTF8 ("プロファイル削除: ") + name,
                             juce::dontSendNotification);
        saveAutosaveNow();
    }


    void populatePluginBox()
    {
        pluginBox.clear();
        descriptions = knownPlugins.getTypes();
        std::sort (descriptions.begin(), descriptions.end(),
                   [] (const juce::PluginDescription& a, const juce::PluginDescription& b)
                   { return a.name.compareIgnoreCase (b.name) < 0; });
        const int cat = categoryBox.getSelectedId();
        auto matches = [cat] (const juce::PluginDescription& d)
        {
            const auto c = d.category.toLowerCase();
            const auto n = d.name.toLowerCase();
            auto has = [&] (std::initializer_list<const char*> words)
            {
                for (auto* w : words) if (c.contains (w) || n.contains (w)) return true;
                return false;
            };
            switch (cat)
            {
                case 2: return has ({ "eq", "equali", "filter", "gain", "volume", "channel strip" });
                case 3: return has ({ "dynamics", "compress", "limiter", "gate", "expander", "de-ess", "leveler" });
                case 4: return has ({ "reverb", "delay", "echo", "chorus", "phaser", "flanger", "modulation", "spatial" });
                case 5: return ! has ({ "eq", "equali", "filter", "gain", "volume", "channel strip",
                                         "dynamics", "compress", "limiter", "gate", "expander", "de-ess", "leveler",
                                         "reverb", "delay", "echo", "chorus", "phaser", "flanger", "modulation", "spatial" });
                default: return true;
            }
        };
        if (cat == 1 || cat == 6)
            for (int i = 0; i < 19; ++i)
                pluginBox.addItem (juce::String::fromUTF8 (builtinFxNames[i]), 10001 + i);
        if (cat != 6)
            for (int i = 0; i < descriptions.size(); ++i)
                if (! descriptions[i].isInstrument && matches (descriptions[i]))
                    pluginBox.addItem (descriptions[i].name + " (" + descriptions[i].manufacturerName + ")", i + 1);
    }

    // スキャン/キャッシュにあるVSTエフェクト数（標準FX・カテゴリ絞り込みを含めない v0.28.1）
    int countVstEffects() const
    {
        int n = 0;
        for (auto& d : knownPlugins.getTypes())
            if (! d.isInstrument) ++n;
        return n;
    }
    void loadPluginCache()
    {
        auto file = cacheFile();
        if (file.existsAsFile())
        {
            if (auto xml = juce::XmlDocument::parse (file))
            {
                knownPlugins.recreateFromXml (*xml);
                populatePluginBox();
                statusLabel.setText (juce::String::fromUTF8 ("保存済み一覧を読み込み: VSTエフェクト ")
                                         + juce::String (countVstEffects())
                                         + juce::String::fromUTF8 (" 個（再スキャンはボタンから）"),
                                     juce::dontSendNotification);
                return;
            }
        }
        statusLabel.setText (juce::String::fromUTF8 ("まず「VST3をスキャン」を押してください"),
                             juce::dontSendNotification);
    }

    // プラグイン再スキャン(v0.36 非同期化): 別スレッドで走らせUIを固めない。
    // 進捗はタイマーが表示し、スキャンボタン/メニューが中止ボタンになる。
    // 中止・失敗時は今の一覧とキャッシュをそのまま残す（消さない）。
    void scanPlugins()
    {
        if (scanRunning.load()) // スキャン中にもう一度押したら中止
        {
            scanCancel.store (true);
            soloStatusLabel.setText (juce::String::fromUTF8 ("再スキャン中止中…（今のプラグインの確認が終わり次第止まります）"),
                                     juce::dontSendNotification);
            return;
        }
        if (scanThread.joinable()) scanThread.join(); // 前回の後始末
        scanCancel.store (false);
        scanProgressCount.store (0);
        { const juce::ScopedLock lock (scanNameLock); scanCurrentName.clear(); }
        scanRunning.store (true);
        scanButton.setButtonText (juce::String::fromUTF8 ("スキャン中止"));
        rescanButton.setButtonText (juce::String::fromUTF8 ("再スキャンを中止"));
        statusLabel.setText (juce::String::fromUTF8 ("スキャン中…（中止は同じボタン）"),
                             juce::dontSendNotification);
        soloStatusLabel.setText (juce::String::fromUTF8 ("プラグイン再スキャン中…"),
                                 juce::dontSendNotification);
        scanThread = std::thread ([this]
        {
            auto found = std::make_unique<juce::KnownPluginList>();
            int count = 0;
            for (auto* format : formatManager.getFormats())
            {
                if (scanCancel.load()) break;
                juce::PluginDirectoryScanner scanner (*found, *format,
                                                      format->getDefaultLocationsToSearch(),
                                                      true, juce::File());
                juce::String name;
                while (! scanCancel.load() && scanner.scanNextFile (true, name))
                {
                    ++count;
                    scanProgressCount.store (count);
                    const juce::ScopedLock lock (scanNameLock);
                    scanCurrentName = name;
                }
            }
            const bool cancelled = scanCancel.load();
            auto alive = scanAlive;
            juce::MessageManager::callAsync ([this, alive, found = std::move (found), cancelled]() mutable
            {
                if (! alive->load()) return; // 破棄後の通知は無視
                scanRunning.store (false);
                scanButton.setButtonText (juce::String::fromUTF8 ("VST3をスキャン"));
                rescanButton.setButtonText (juce::String::fromUTF8 ("プラグイン再スキャン"));
                // 完了直後に中止を押した場合も中止として扱う(v0.36.1)
                if (cancelled || scanCancel.load())
                {
                    statusLabel.setText (juce::String::fromUTF8 ("スキャン中止: 一覧は前のままです"),
                                         juce::dontSendNotification);
                    soloStatusLabel.setText (juce::String::fromUTF8 ("再スキャンを中止しました（一覧・キャッシュは前のまま）"),
                                             juce::dontSendNotification);
                    return;
                }
                // 0件（フォルダが読めない等）で今の一覧とキャッシュを
                // 消さない(v0.36.1。「中止・失敗時は前のまま」の約束)
                if (found->getNumTypes() == 0 && knownPlugins.getNumTypes() > 0)
                {
                    statusLabel.setText (juce::String::fromUTF8 ("⚠ スキャン結果が0件のため、一覧とキャッシュは前のままにしました"),
                                         juce::dontSendNotification);
                    soloStatusLabel.setText (juce::String::fromUTF8 ("⚠ 再スキャン結果が0件でした（一覧・キャッシュは前のまま）"),
                                             juce::dontSendNotification);
                    return;
                }
                // KnownPluginListは代入不可のためXML経由で移す
                if (auto foundXml = found->createXml())
                    knownPlugins.recreateFromXml (*foundXml);
                else
                    knownPlugins.clear();
                populatePluginBox();
                const int vstCount = countVstEffects();
                bool cacheSaved = false;
                if (auto xml = knownPlugins.createXml())
                    cacheSaved = writeXmlToFile (cacheFile(), *xml);
                statusLabel.setText (juce::String::fromUTF8 ("スキャン完了")
                                         + (cacheSaved ? juce::String::fromUTF8 ("・保存済み") : juce::String())
                                         + juce::String::fromUTF8 (": VSTエフェクト ")
                                         + juce::String (vstCount) + juce::String::fromUTF8 (" 個")
                                         + (cacheSaved ? juce::String()
                                                       : juce::String::fromUTF8 ("（⚠キャッシュ保存に失敗）")),
                                     juce::dontSendNotification);
                soloStatusLabel.setText ((cacheSaved ? juce::String::fromUTF8 ("再スキャン完了・保存済み: VSTエフェクト ")
                                                     : juce::String::fromUTF8 ("⚠ 再スキャン完了: VSTエフェクト "))
                                             + juce::String (vstCount) + juce::String::fromUTF8 (" 個")
                                             + (cacheSaved ? juce::String::fromUTF8 ("（次回起動時はキャッシュから読み込み）")
                                                           : juce::String::fromUTF8 ("（キャッシュ保存に失敗したため次回起動時は再スキャンが必要です）")),
                                         juce::dontSendNotification);
            });
        });
    }
    // 進捗表示(v0.36): タイマーから呼ぶ
    void updateScanProgress()
    {
        if (! scanRunning.load()) return;
        juce::String name;
        { const juce::ScopedLock lock (scanNameLock); name = scanCurrentName; }
        const auto text = juce::String::fromUTF8 ("プラグイン再スキャン中… ")
                            + juce::String (scanProgressCount.load())
                            + juce::String::fromUTF8 (" 件確認")
                            + (name.isNotEmpty() ? " / " + name : juce::String())
                            + juce::String::fromUTF8 ("（中止は再スキャンボタン）");
        // ホットキー割り当て案内を進捗で消さない(v0.36.1)
        if (hotkeyCaptureTarget < 0)
            soloStatusLabel.setText (text, juce::dontSendNotification);
        statusLabel.setText (text, juce::dontSendNotification);
    }

    // ===== 声用テンプレート(v0.36) =====
    // 推奨順: ゲイン→ノイズ抑制→ゲート→EQ→コンプ→ディエッサー→リミッター。
    // 初期値はmakeBuiltinSlotの既定（ゲート-50dB/コンプ-18dB 3:1/上限-1dB等）。
    // ゲインは0dB開始なので、挿しただけで爆音にはならない。
    void applyVoiceTemplate()
    {
        // 復元失敗で保持中のVSTだけある場合も確認を出す(v0.36.1。
        // 「置き換える」で消える対象に含めるため)
        const bool hasPreserved = std::any_of (preservedFailedFx.begin(), preservedFailedFx.end(),
            [this] (const PreservedFailedFx& k)
            { return k.channel == fxChannel && k.bus == fxBusTarget; });
        if (! fxChain().empty() || hasPreserved)
        {
            auto* alert = new juce::AlertWindow (
                juce::String::fromUTF8 ("声用テンプレート"),
                juce::String::fromUTF8 ("この行き先（") + fxTargetName (fxBusTarget)
                    + juce::String::fromUTF8 ("）には既にFXがあります。どうしますか？\n"
                                              "「置き換える」は今のFXを全部消してテンプレートだけにします。"),
                juce::AlertWindow::QuestionIcon);
            alert->addButton (juce::String::fromUTF8 ("置き換える"), 1);
            alert->addButton (juce::String::fromUTF8 ("後ろに追加"), 2);
            alert->addButton (juce::String::fromUTF8 ("キャンセル"), 0);
            alert->enterModalState (true,
                juce::ModalCallbackFunction::create ([this, alert] (int result)
                {
                    delete alert;
                    if (result == 1) insertVoiceTemplate (true);
                    else if (result == 2) insertVoiceTemplate (false);
                }), false);
            return;
        }
        insertVoiceTemplate (false);
    }
    void insertVoiceTemplate (bool replaceExisting)
    {
        static const int order[7] = { 0, 5, 1, 2, 3, 6, 4 }; // builtinFxNamesの添字
        std::vector<std::unique_ptr<PluginSlot>> slots;
        for (int idx : order)
        {
            auto slot = makeBuiltinSlot (builtinFxKinds[idx],
                                         juce::String::fromUTF8 (builtinFxNames[idx]));
            slot->id = nextSlotId++;
            slots.push_back (std::move (slot));
        }
        {
            const juce::ScopedLock lock (chainLock);
            if (replaceExisting)
            {
                // 連携FXの片側だけ消える場合、残ったコピーを単独化し
                // EQプリセット参照を残った側へ移す(v0.64.8監査)
                for (auto& old : fxChain())
                    if (old->linkId > 0)
                        for (int id : linkedSlotIds (old->id))
                            if (id != old->id)
                                if (auto* other = slotById (id))
                                {
                                    other->linkId = 0;
                                    for (auto& def : quickButtons)
                                        if (def.eqPresetSlotId == old->id)
                                            def.eqPresetSlotId = id;
                                }
                // 消えるFXを指すクイックボタン対象を外す（ボタン自体は残す）
                for (auto& old : fxChain())
                    for (auto& def : quickButtons)
                        def.targetIds.erase (std::remove (def.targetIds.begin(),
                                                          def.targetIds.end(), old->id),
                                             def.targetIds.end());
                fxChain().clear();
                // 保持中の復元失敗VSTも消す(v0.36.1。残すと自動保存で
                // 元の位置へ戻り、再起動で「消したはずのFX」が復活する。
                // それを指すクイック対象（負の仮ID）も外す）
                preservedFailedFx.erase (
                    std::remove_if (preservedFailedFx.begin(), preservedFailedFx.end(),
                        [this] (const PreservedFailedFx& k)
                        { return k.channel == fxChannel && k.bus == fxBusTarget; }),
                    preservedFailedFx.end());
                for (auto& def : quickButtons)
                    def.targetIds.erase (
                        std::remove_if (def.targetIds.begin(), def.targetIds.end(),
                            [this] (int id)
                            {
                                if (id >= 0) return false;
                                int pc, pb, pp;
                                decodePreservedId (id, pc, pb, pp);
                                return pc == fxChannel && pb == fxBusTarget;
                            }),
                        def.targetIds.end());
            }
            for (auto& slot : slots)
                fxChain().push_back (std::move (slot));
        }
        chainList.updateContent();
        chainList.selectRow ((int) fxChain().size() - 7);
        refreshQuick();
        statusLabel.setText ("[" + channels[(size_t) fxChannel].nameEditor.getText()
                                 + " / " + fxTargetName (fxBusTarget) + "] "
                                 + juce::String::fromUTF8 (replaceExisting
                                     ? "声用テンプレートに置き換えました（ゲイン→ノイズ抑制→ゲート→EQ→コンプ→ディエッサー→リミッター）"
                                     : "声用テンプレートを追加（ゲイン→ノイズ抑制→ゲート→EQ→コンプ→ディエッサー→リミッター）"),
                             juce::dontSendNotification);
    }

    // ===== ホットキー(v0.36) =====
    // クイックボタン/PADは右クリックで割り当て。M/SOLO/DIRECTは選択中
    // チャンネルへの操作で、既定 M/S/D、設定メニューで変更できる。
    // このアプリの窓が手前にある時だけ効く（全体ホットキーではない）。
    // 文字入力中（名前・プロファイル名等）は効かせない。
    void beginHotkeyCapture (int target) // 0=M 1=SOLO 2=DIRECT 3=クイック(quickIndex指定)
    {
        hotkeyCaptureTarget = target;
        hotkeyCaptureStartMs = juce::Time::getMillisecondCounter();
        soloStatusLabel.setText (juce::String::fromUTF8 ("割り当てたいキーを押してください（Escでキャンセル）"),
                                 juce::dontSendNotification);
        grabKeyboardFocus();
    }
    bool keyPressed (const juce::KeyPress& key, juce::Component*) override
    {
        if (hotkeyCaptureTarget >= 0)
        {
            const int target = hotkeyCaptureTarget;
            hotkeyCaptureTarget = -1;
            if (key == juce::KeyPress::escapeKey)
            {
                soloStatusLabel.setText (juce::String::fromUTF8 ("キー割り当てをキャンセルしました"),
                                         juce::dontSendNotification);
                return true;
            }
            const auto desc = key.getTextDescription();
            // 割り当てたキーを押しっぱなしにしても、リピートで即発火
            // しないよう押下中として記録する(v0.36.1)
            hotkeyDownDescs.push_back (desc);
            // カテゴリをまたいだ重複も後勝ちで外す(v0.36.1。残すと判定順で
            // 片方が永久に効かなくなる)
            for (int i = 0; i < (int) quickButtons.size(); ++i)
                if (! (target == 3 && i == hotkeyCaptureQuickIndex)
                    && quickButtons[(size_t) i].hotkey == desc)
                    quickButtons[(size_t) i].hotkey.clear();
            if (target != 0 && muteHotkey == desc)   muteHotkey.clear();
            if (target != 1 && soloHotkey == desc)   soloHotkey.clear();
            if (target != 2 && directHotkey == desc) directHotkey.clear();
            if (target == 3)
            {
                if (hotkeyCaptureQuickIndex >= 0
                    && hotkeyCaptureQuickIndex < (int) quickButtons.size()
                    && ! quickButtons[(size_t) hotkeyCaptureQuickIndex].empty)
                {
                    auto& def = quickButtons[(size_t) hotkeyCaptureQuickIndex];
                    def.hotkey = desc;
                    soloStatusLabel.setText (juce::String::fromUTF8 ("クイックボタン「") + def.name
                                                 + juce::String::fromUTF8 ("」に ") + desc
                                                 + juce::String::fromUTF8 (" を割り当てました"),
                                             juce::dontSendNotification);
                }
            }
            else
            {
                auto& slot = target == 0 ? muteHotkey : target == 1 ? soloHotkey : directHotkey;
                slot = desc;
                soloStatusLabel.setText ((target == 0 ? juce::String::fromUTF8 ("M")
                                          : target == 1 ? juce::String::fromUTF8 ("SOLO")
                                                        : juce::String::fromUTF8 ("DIRECT"))
                                             + juce::String::fromUTF8 (" のキーを ") + desc
                                             + juce::String::fromUTF8 (" にしました（選択中チャンネルに効きます）"),
                                         juce::dontSendNotification);
            }
            refreshQuick();
            return true;
        }
        // 文字入力中はホットキーを効かせない
        if (auto* focused = juce::Component::getCurrentlyFocusedComponent())
        {
            if (dynamic_cast<juce::TextEditor*> (focused) != nullptr)
                return false;
            // プレイリスト一覧のDeleteは曲削除(v0.50)。Deleteを
            // ホットキーに割り当てていても一覧操作中はこちらを優先。
            if (focused->getComponentID() == "playlistList"
                && key == juce::KeyPress::deleteKey)
                return false;
        }
        // キーオートリピートでトグルが連打されないよう、押下中の
        // キーの再送は無視する(v0.36.1。離したことはタイマーと
        // keyStateChanged が拾って一覧から外す)
        {
            // 割り当て済みキーだけを対象にする（矢印キー等のリピートを
            // スライダーや一覧から奪わないため）
            const auto desc = key.getTextDescription();
            const bool assigned =
                juce::KeyPress::createFromDescription (muteHotkey) == key
                || juce::KeyPress::createFromDescription (soloHotkey) == key
                || juce::KeyPress::createFromDescription (directHotkey) == key
                || std::any_of (quickButtons.begin(), quickButtons.end(),
                        [&key] (const QuickButtonDef& d)
                        { return ! d.empty && d.hotkey.isNotEmpty()
                              && juce::KeyPress::createFromDescription (d.hotkey) == key; });
            if (assigned)
            {
                if (std::find (hotkeyDownDescs.begin(), hotkeyDownDescs.end(), desc)
                        != hotkeyDownDescs.end())
                    return true;
                hotkeyDownDescs.push_back (desc);
            }
        }
        // クイックボタン/PAD
        for (int i = 0; i < (int) quickButtons.size(); ++i)
        {
            const auto& def = quickButtons[(size_t) i];
            if (def.empty || def.hotkey.isEmpty()) continue;
            if (juce::KeyPress::createFromDescription (def.hotkey) == key)
            {
                pressQuickIndex (i);
                return true;
            }
        }
        // M/SOLO/DIRECT（選択中チャンネル）
        const int c = juce::jlimit (0, channelCount() - 1, fxChannel);
        auto& ch = channels[(size_t) c];
        if (juce::KeyPress::createFromDescription (muteHotkey) == key)
        {   // Mキーは選択中レイヤーだけ(v0.64.6)。ボタン経由でonClickが保存する
            ch.muteButton.setToggleState (! ch.busMutedAt (faderLayer.load()),
                                          juce::sendNotification);
            return true;
        }
        if (juce::KeyPress::createFromDescription (soloHotkey) == key)
        { ch.soloButton.setToggleState (! ch.solo.load(), juce::sendNotification); return true; }
        if (juce::KeyPress::createFromDescription (directHotkey) == key)
        { ch.directButton.setToggleState (! ch.direct.load(), juce::sendNotification); return true; }
        return false;
    }
    bool keyStateChanged (bool, juce::Component*) override
    {
        return serviceHotkeys();
    }
    // 離したキーの後始末(v0.36.1): アンラッチ解除（複数同時押し対応）、
    // 押下中一覧の掃除、割り当て待ちの期限切れ。タイマーからも呼ぶので、
    // Alt+Tabで他アプリへ移って離した場合も戻る（鳴りっぱなし防止）。
    bool serviceHotkeys()
    {
        bool changed = false;
        for (int i = (int) pressedHotkeyIndices.size() - 1; i >= 0; --i)
        {
            const int idx = pressedHotkeyIndices[(size_t) i];
            const bool valid = idx >= 0 && idx < (int) quickButtons.size();
            if (! valid
                || quickButtons[(size_t) idx].hotkey.isEmpty()
                || ! juce::KeyPress::createFromDescription (
                        quickButtons[(size_t) idx].hotkey).isCurrentlyDown())
            {
                // キーの保持は外すが、スマホ/マウスが押している間は
                // OFFにしない(v0.38.1)
                pressedHotkeyIndices.erase (pressedHotkeyIndices.begin() + i);
                if (valid) releaseQuickMomentary (idx, 1);
                changed = true;
            }
        }
        hotkeyDownDescs.erase (
            std::remove_if (hotkeyDownDescs.begin(), hotkeyDownDescs.end(),
                [] (const juce::String& d)
                { return ! juce::KeyPress::createFromDescription (d).isCurrentlyDown(); }),
            hotkeyDownDescs.end());
        if (hotkeyCaptureTarget >= 0
            && juce::Time::getMillisecondCounter() - hotkeyCaptureStartMs > 15000)
        {
            hotkeyCaptureTarget = -1; // 待ちっぱなしで対象がずれるのを防ぐ
            soloStatusLabel.setText (juce::String::fromUTF8 ("キー割り当て待ちを終了しました（もう一度右クリックから割り当ててください）"),
                                     juce::dontSendNotification);
        }
        if (changed) refreshQuick();
        return changed;
    }
    // クイックボタンの押下処理（マウス/キー共通）。アンラッチは押している間ON。
    void pressQuickIndex (int index)
    {
        if (index < 0 || index >= (int) quickButtons.size()) return;
        const auto& def = quickButtons[(size_t) index];
        if (def.empty) return;
        int total = 0, onCount = 0;
        quickCounts (def, total, onCount);
        if (total == 0) return;
        if (def.eqPresetSlotId > 0) // EQプリセット切替(v0.64.2)
        {
            if (auto* slot = slotById (def.eqPresetSlotId))
                applyEqPresetByName (*slot, def.eqPresetName);
            refreshQuick();
            return;
        }
        if (quickIsMomentary (def))
        {
            setQuickTargets (def, true, true);
            toggleQuickLatchTargets (def); // 混在合成でもラッチ分を操作できる(v0.64.7)
            if (std::find (pressedHotkeyIndices.begin(), pressedHotkeyIndices.end(), index)
                    == pressedHotkeyIndices.end())
                pressedHotkeyIndices.push_back (index);
        }
        else
            setQuickTargets (def, ! (onCount == total));
        refreshQuick();
    }

    // ===== 全体ホットキー(v0.37): 既定OFF。ONの時だけ、アプリが
    // 手前でなくても割り当てキーをタイマーで監視する。FPS等でD/Mを
    // よく押す場合は誤作動するので、修飾キー付き割り当て推奨。 =====
    void setGlobalHotkeys (bool on)
    {
        globalHotkeys = on;
        globalDownDescs.clear();
        if (on)
            juce::AlertWindow::showMessageBoxAsync (
                juce::AlertWindow::WarningIcon,
                juce::String::fromUTF8 ("全体ホットキー ON"),
                juce::String::fromUTF8 (
                    "ゲーム中など、このアプリが手前にない時も割り当てキーが効きます。\n\n"
                    "⚠ FPS等でDやMをよく押す場合、そのまま誤作動します。"
                    "CtrlやAltとの組み合わせなど、ゲームで使わないキーへの"
                    "割り当てをおすすめします。\n\n"
                    "切る時はメニュー「設定」→「全体ホットキー」をもう一度選んでください。"));
        soloStatusLabel.setText (juce::String::fromUTF8 (on
            ? "全体ホットキーON（ゲーム中でも効きます。誤作動に注意）"
            : "全体ホットキーOFF（アプリが手前の時だけ効きます）"),
            juce::dontSendNotification);
    }
    void dispatchHotkeyDesc (const juce::String& desc)
    {
        for (int i = 0; i < (int) quickButtons.size(); ++i)
            if (! quickButtons[(size_t) i].empty
                && quickButtons[(size_t) i].hotkey == desc)
            { pressQuickIndex (i); return; }
        const int c = juce::jlimit (0, channelCount() - 1, fxChannel);
        auto& ch = channels[(size_t) c];
        if (desc == muteHotkey && desc.isNotEmpty())
            // 全体ホットキーのMも選択中レイヤーだけ(v0.64.6)
            ch.muteButton.setToggleState (! ch.busMutedAt (faderLayer.load()),
                                          juce::sendNotification);
        else if (desc == soloHotkey && desc.isNotEmpty())
            ch.soloButton.setToggleState (! ch.solo.load(), juce::sendNotification);
        else if (desc == directHotkey && desc.isNotEmpty())
            ch.directButton.setToggleState (! ch.direct.load(), juce::sendNotification);
    }
    void pollGlobalHotkeys()
    {
        if (! globalHotkeys || hotkeyCaptureTarget >= 0) return;
        std::vector<juce::String> assigned;
        for (auto* d : { &muteHotkey, &soloHotkey, &directHotkey })
            if (d->isNotEmpty()) assigned.push_back (*d);
        for (auto& def : quickButtons)
            if (! def.empty && def.hotkey.isNotEmpty())
                assigned.push_back (def.hotkey);
        std::vector<juce::String> downNow;
        for (auto& d : assigned)
            if (juce::KeyPress::createFromDescription (d).isCurrentlyDown()
                && std::find (downNow.begin(), downNow.end(), d) == downNow.end())
                downNow.push_back (d);
        // アプリが手前の時は通常のキー処理が拾う。二重発火を防ぐため
        // ここでは押下状態の同期だけして発火しない。
        if (juce::Process::isForegroundProcess())
        { globalDownDescs = downNow; return; }
        for (auto& d : downNow)
            if (std::find (globalDownDescs.begin(), globalDownDescs.end(), d)
                    == globalDownDescs.end())
                dispatchHotkeyDesc (d); // 押した瞬間だけ(長押し連射なし)
        globalDownDescs = downNow;
    }

    // ===== 音声ファイル再生(v0.39) =====
    // チャンネルのaudio type「音声ファイル（プレイリスト）」で曲を流す。
    // 曲の追加はPC側のプレイリスト窓のみ。再生操作はスマホPADからも可。
    // 曲はメモリへ全読み込みし、音声スレッドではファイルI/Oをしない。
    // 速度変更はピッチも連動する（聞きハヤえもん式の分離は未実装）。
    double playerDurationSec() const
    {
        return playerFileRate > 0.0
            ? (double) playerBuffer.getNumSamples() / playerFileRate : 0.0;
    }
    double playerPositionSec() const
    {
        return playerFileRate > 0.0 ? playerPos.load() / playerFileRate : 0.0;
    }
    static juce::String playerTimeText (double sec)
    {
        sec = juce::jmax (0.0, sec);
        const int m = (int) (sec / 60.0);
        const int ss = (int) sec % 60;
        return juce::String (m) + ":" + juce::String (ss).paddedLeft ('0', 2);
    }
    // 読み込み済みの曲を捨てる(v0.39.1)。削除・全滅・設定切替で
    // 「一覧に無い曲」が再生ボタンで鳴るのを防ぐ。UIスレッド専用。
    void playerClearLoaded()
    {
        playerPlaying.store (false);
        playerEnded.store (false);
        playerPos.store (0.0);
        {
            const juce::ScopedLock lock (playerLock);
            playerBuffer.setSize (0, 0);
        }
        playerLoadedName.clear();
        olaResetPending.store (true); // OLAの粒を持ち越さない(v0.40.1)
    }
    bool playerLoadIndex (int index, bool autoplay)
    {
        if (index < 0 || index >= (int) playlist.size()) return false;
        const auto file = playlist[(size_t) index];
        std::unique_ptr<juce::AudioFormatReader> reader (
            playerFormats.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples <= 0
            || reader->sampleRate <= 0.0 || reader->numChannels <= 0)
        {
            playerStatus = juce::String::fromUTF8 ("⚠ 読めませんでした: ")
                         + file.getFileName();
            return false;
        }
        const double durSec = (double) reader->lengthInSamples / reader->sampleRate;
        if (durSec > 15.0 * 60.0) // 全読み込みのため上限を設ける
        {
            playerStatus = juce::String::fromUTF8 (
                "⚠ 15分を超える曲は読み込めません（メモリ全読み込みのため）: ")
                + file.getFileName();
            return false;
        }
        if (reader->lengthInSamples > 150000000) // 高SR×15分の巨大確保防止(v0.39.1)
        {
            playerStatus = juce::String::fromUTF8 (
                "⚠ サンプル数が多すぎて読み込めません: ")
                + file.getFileName();
            return false;
        }
        juce::AudioBuffer<float> buf (2, (int) reader->lengthInSamples);
        buf.clear(); // 途中で読めなかった分が未初期化ノイズにならないように(v0.39.1)
        reader->read (&buf, 0, (int) reader->lengthInSamples, 0, true,
                      reader->numChannels > 1);
        if (reader->numChannels == 1)
            buf.copyFrom (1, 0, buf, 0, 0, buf.getNumSamples());
        {
            const juce::ScopedLock lock (playerLock);
            playerBuffer = std::move (buf);
            playerFileRate = reader->sampleRate;
        }
        playlistIndex = index;
        playerLoadedName = file.getFileName();
        playerPos.store (0.0);
        playerEnded.store (false);
        playerPlaying.store (autoplay);
        playerStatus = juce::String();
        // 再生中の曲送り/差し替えでも旧曲のOLA粒・位置を持ち越さない
        // (v0.40.1。持ち越すと旧曲の尾が鳴り、新曲が途中/即終了した)
        olaResetPending.store (true);
        updateRemoteSnapshot();
        return true;
    }
    void playerPlay()
    {
        if (playerBuffer.getNumSamples() <= 0)
        {
            if (! playlist.empty())
                playerLoadIndex (playlistIndex >= 0 ? playlistIndex : 0, true);
            return;
        }
        if (playerPos.load() >= (double) playerBuffer.getNumSamples() - 1.0)
        { playerPos.store (0.0); olaResetPending.store (true); } // 頭から(v0.40.1)
        playerEnded.store (false);
        playerPlaying.store (true);
        updateRemoteSnapshot();
    }
    void playerPause() { playerPlaying.store (false); updateRemoteSnapshot(); }
    void playerStop()
    {
        playerPlaying.store (false);
        playerPos.store (0.0);
        olaResetPending.store (true); // 停止→再生で旧粒を鳴らさない(v0.40.1)
        playerEnded.store (false);
        updateRemoteSnapshot();
    }
    void playerNext (bool manual)
    {
        if (playlist.empty()) return;
        int next = -1;
        if (playerShuffle.load() && playlist.size() > 1)
        {
            auto& rng = juce::Random::getSystemRandom();
            do { next = rng.nextInt ((int) playlist.size()); }
            while (next == playlistIndex);
        }
        else
            next = playlistIndex + 1;
        if (next >= (int) playlist.size())
        {
            if (! manual && playerRepeat.load() != 2)
            {   // 全曲リピートでなければ最後で止まる
                playerStop();
                return;
            }
            next = 0;
        }
        // 読めない曲は飛ばす（全滅したら止める）
        for (int tries = 0; tries < (int) playlist.size(); ++tries)
        {
            if (playerLoadIndex (next, true)) return;
            next = (next + 1) % (int) playlist.size();
        }
        playerClearLoaded(); // 全滅時は前の曲も残さない(v0.39.1)
    }
    void playerPrev()
    {
        if (playlist.empty()) return;
        if (playerPositionSec() > 3.0) // 3秒以上進んでいたら頭出し
        {
            playerPos.store (0.0);
            olaResetPending.store (true); // 頭出しでも粒を捨てる(v0.40.1)
            return;
        }
        int prev = playlistIndex - 1;
        if (prev < 0) prev = (int) playlist.size() - 1;
        playerLoadIndex (prev, playerPlaying.load());
    }
    void playerHandleEnded() // タイマー(UI)から。1曲/A-Bは音声側で完結済み
    {
        playerNext (false);
        updateRemoteSnapshot();
    }
    // A/Bは押すたび設定/解除を切り替える(v0.40。たみ指定)
    void playerToggleA()
    {
        playerLoopA.store (playerLoopA.load() >= 0.0 ? -1.0
                                                     : playerPositionSec());
        updateRemoteSnapshot();
    }
    void playerToggleB()
    {
        playerLoopB.store (playerLoopB.load() >= 0.0 ? -1.0
                                                     : playerPositionSec());
        updateRemoteSnapshot();
    }
    void playerSeekSec (double sec)
    {
        if (! std::isfinite (sec)) return; // NaN位置で音声側が壊れないように(v0.39.1)
        const double dur = playerDurationSec();
        playerPos.store (juce::jlimit (0.0, dur, sec) * playerFileRate);
        playerEnded.store (false);
        olaResetPending.store (true); // OLAの粒を捨てて新しい位置から(v0.40)
    }
    // 音声スレッド専用。fileBufへ1ブロック分を描く（複数chで共用）。
    // v0.40: 速度変更でピッチが下がらないよう、速度≠1または半音≠0の
    // 時はWSOLA(波形を合わせて粒を重ねる)で再生する。粒は約43ms
    // (2048サンプル@48k、サンプルレート比例)を75%重ねる(v0.43で
    // 速度/音程に応じた粒の微調整・ステレオ相関・窓和正規化・
    // 過渡音保護・ピッチ上げ時のアンチエイリアスを追加)。
    // 極端な速度/半音ではうねり・二重感が残る。遅延は粒程度増える。
    // 速度1・半音0は従来通り
    // 直接再生(遅延なし・無劣化)。
    void renderFilePlayer (int num, double sr)
    {
        if (fileBuf.getNumSamples() < num)
            fileBuf.setSize (2, num, false, false, true);
        fileBuf.clear (0, 0, num);
        fileBuf.clear (1, 0, num);
        if (! playerPlaying.load() || sr <= 0.0) { olaActive = false; return; }
        const juce::ScopedTryLock lock (playerLock);
        if (! lock.isLocked()) return; // 曲差し替え中は無音で繋ぐ
        const int len = playerBuffer.getNumSamples();
        if (len <= 0) { playerPlaying.store (false); return; }
        const float spdRaw = playerSpeed.load();
        const double speed = std::isfinite (spdRaw)
            ? (double) juce::jlimit (0.25f, 2.0f, spdRaw) : 1.0;
        const int semis = juce::jlimit (-12, 12, playerPitch.load());
        const double pitchRatio = std::pow (2.0, semis / 12.0);
        const float gn = playerGain.load();
        const float gain = std::isfinite (gn) ? juce::jlimit (0.0f, 1.5f, gn) : 0.0f;
        const double aSamp = playerLoopA.load() >= 0.0
                                 ? playerLoopA.load() * playerFileRate : -1.0;
        const double bSamp = playerLoopB.load() >= 0.0
                                 ? playerLoopB.load() * playerFileRate : -1.0;
        const bool abValid = aSamp >= 0.0 && bSamp > aSamp;
        auto* outL = fileBuf.getWritePointer (0);
        auto* outR = fileBuf.getWritePointer (1);
        const auto* inL = playerBuffer.getReadPointer (0);
        const auto* inR = playerBuffer.getReadPointer (1);
        // 3次補間(v0.41): 線形補間の折れがパリパリ感の一因だった
        auto readAt = [&] (const float* in, double pos) -> float
        {
            // 範囲外は端で止める(v0.43.1)。i0だけ丸めるとfracが範囲外に
            // なり、曲頭/末尾やAAのずらし読みで外挿が暴れるため
            pos = juce::jlimit (0.0, (double) (len - 1), pos);
            const int i0 = juce::jlimit (0, len - 1, (int) std::floor (pos));
            const float frac = (float) (pos - (double) i0);
            const float xm = in[juce::jmax (0, i0 - 1)];
            const float x0 = in[i0];
            const float x1 = in[juce::jmin (len - 1, i0 + 1)];
            const float x2 = in[juce::jmin (len - 1, i0 + 2)];
            const float a = -0.5f * xm + 1.5f * x0 - 1.5f * x1 + 0.5f * x2;
            const float b = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
            const float c = -0.5f * xm + 0.5f * x1;
            return ((a * frac + b) * frac + c) * frac + x0;
        };
        // 位置の巻き戻し/終了判定。false=曲終了
        auto wrapPos = [&] (double& pos) -> bool
        {
            if (abValid && pos >= bSamp)
                pos = aSamp + std::fmod (pos - aSamp, bSamp - aSamp);
            if (pos >= (double) len)
            {
                if (playerRepeat.load() == 1 && ! abValid)
                    pos = std::fmod (pos, (double) len);
                else
                    return false;
            }
            return true;
        };

        if (std::abs (speed - 1.0) < 0.001 && semis == 0)
        {   // 直接再生(従来通り)
            olaActive = false;
            rbActive = false; // v0.49 直接再生へ戻ったらRBは組み直す
            const double step = playerFileRate / sr;
            double pos = playerPos.load();
            if (! std::isfinite (pos) || pos < 0.0) pos = 0.0;
            for (int i = 0; i < num; ++i)
            {
                if (! wrapPos (pos))
                {
                    pos = (double) len;
                    playerPlaying.store (false);
                    playerEnded.store (true);
                    break;
                }
                outL[i] = readAt (inL, pos) * gain;
                outR[i] = readAt (inR, pos) * gain;
                pos += step;
            }
            playerPos.store (pos);
            return;
        }

        // Rubber Band再生(v0.49): WSOLAは加速(1.0超)と音程#♭で
        // バリバリが残り、粒/窓/探索/AAの調整をやり尽くしたため
        // 方式変更した。リアルタイムモードで速度/音程は再生中に
        // 変更可能。入力はファイルレート→出力srへ3次補間で
        // リサンプルして投入し、timeRatio=1/speed、
        // pitchScale=2^(semis/12)。A/B・1曲リピートは投入側で
        // 巻き戻す。旧WSOLAコードは下に残すが到達しない
        // (戻す場合の保険。次版で削除予定)。
        {
            const bool rbReset = olaResetPending.exchange (false);
            if (! rbActive || rbReset || rbStretcher == nullptr
                || std::abs (rbSr - sr) > 0.5)
            {
                using RBS = RubberBand::RubberBandStretcher;
                rbStretcher = std::make_unique<RBS> (
                    (size_t) std::lround (sr), 2,
                    RBS::OptionProcessRealTime | RBS::OptionEngineFiner
                        | RBS::OptionPitchHighQuality
                        | RBS::OptionFormantPreserved,
                    1.0 / speed, pitchRatio);
                rbStretcher->setMaxProcessSize (4096);
                rbSr = sr;
                rbInPos = playerPos.load();
                if (! std::isfinite (rbInPos) || rbInPos < 0.0)
                    rbInPos = 0.0;
                rbFinalFed = false;
                rbTimeRatio = 1.0 / speed;
                rbPitchScale = pitchRatio;
                rbActive = true;
                olaActive = false;
            }
            const double wantRatio = 1.0 / speed;
            if (std::abs (wantRatio - rbTimeRatio) > 1.0e-6)
            { rbStretcher->setTimeRatio (wantRatio); rbTimeRatio = wantRatio; }
            if (std::abs (pitchRatio - rbPitchScale) > 1.0e-6)
            { rbStretcher->setPitchScale (pitchRatio); rbPitchScale = pitchRatio; }
            const double inStep = playerFileRate / sr;
            int guard = 0;
            while (! rbFinalFed && rbStretcher->available() < num
                   && guard++ < 128)
            {
                int chunk = 0;
                bool ended = false;
                for (; chunk < 1024; ++chunk)
                {
                    double pos = rbInPos;
                    if (! wrapPos (pos)) { ended = true; break; }
                    rbInBuf[0][(size_t) chunk] = readAt (inL, pos);
                    rbInBuf[1][(size_t) chunk] = readAt (inR, pos);
                    rbInPos = pos + inStep;
                }
                if (chunk > 0 || ended)
                {
                    const float* ptrs[2] = { rbInBuf[0].data(),
                                             rbInBuf[1].data() };
                    rbStretcher->process (ptrs, (size_t) chunk, ended);
                }
                if (ended) rbFinalFed = true;
                if (chunk == 0 && ! ended) break;
            }
            int filled = 0;
            while (filled < num && rbStretcher->available() > 0)
            {
                float* ptrs[2] = { rbOutBuf[0].data(), rbOutBuf[1].data() };
                const int want = juce::jmin (num - filled, 8192);
                const int got = (int) rbStretcher->retrieve (
                    ptrs, (size_t) want);
                if (got <= 0) break;
                for (int i = 0; i < got; ++i)
                {
                    outL[filled + i] = rbOutBuf[0][(size_t) i] * gain;
                    outR[filled + i] = rbOutBuf[1][(size_t) i] * gain;
                }
                filled += got;
            }
            // 表示位置は投入位置から遅延分を差し引いた概算
            playerPos.store (juce::jlimit (0.0, (double) len,
                rbInPos - (double) rbStretcher->getLatency()
                              * speed * playerFileRate / sr));
            if (rbFinalFed && rbStretcher->available() <= 0)
            {
                rbFinalFed = false;
                rbActive = false;
                playerPos.store ((double) len);
                playerPlaying.store (false);
                playerEnded.store (true);
            }
            return;
        }

        // WSOLA再生(v0.43): 粒は約43ms(2048@48k、sr比例)を75%重ねる。
        // 基準位置(olaSourcePos)は速度分だけ進め、波形合わせのずらし量は
        // その粒だけに効かせる(v0.42の速度/音程分離を維持)。
        // v0.43の品質調整:
        //  - 粒サイズを速度/音程で微調整(遅い/低い時は少し大きく、
        //    速い/高い時は少し小さく)。大きくし過ぎると高域が打ち消し
        //    合って籠るため、調整幅は控えめにした(シミュレーション確認)。
        //  - 波形合わせは左右別々の相関の合計(モノ化すると逆相成分が
        //    消えて合わせ位置がぶれる)。ずらしは左右共通で位相を保つ。
        //  - ずらし量は整数サンプルに留める(小数ずらしは補間が高域を
        //    鈍らせるため、シミュレーションで悪化を確認して不採用)。
        //  - 窓和を別バッファに溜めて割り算で正規化し、粒サイズ変化や
        //    A/B巻き戻し・末尾で音量がうねらないようにする。
        //  - 過渡音(アタック)を検出したら粒を短くし探索を狭めて、
        //    アタックが二重化・ぼやけるのを抑える。
        //  - ピッチ上げ(srcStep>1)は読み取りに簡易アンチエイリアスを
        //    掛けて折り返しのパリパリ感を減らす。
        const double srScale = sr / 48000.0;
        const double fileScale = playerFileRate / 48000.0;
        auto round64 = [] (double v) {
            return juce::jlimit (768, 4096,
                                 (int) std::lround (v / 64.0) * 64);
        };
        const int baseGrain = round64 (2048.0 * srScale);
        double grainFactor = 1.0;
        if (speed < 1.0)      grainFactor = 1.0 + 0.15 * juce::jmin (1.0, 1.0 - speed);
        else if (speed > 1.0) grainFactor = 0.90;
        if (semis >= 7)       grainFactor *= 0.85;
        else if (semis <= -7) grainFactor *= 1.15;
        const int normalGrain = round64 (baseGrain * grainFactor);
        // 軽度変更モード(v0.44): 男性Vo→女性用ピッチ(#2〜4)や
        // 速度0.85〜0.95x付近を最優先にパリパリを消す妥協点。
        // シミュレーション比較(合成Vo+伴奏+ドラム、0.85/0.90/0.95x・
        // #2/#3/#4)で、重なり75%→87.5%(送り粒/8)がクリック指標を
        // 約1〜4割下げ、窓をHann^0.65にするとさらに下がった。
        // 代償は高域が少し痩せる(重心低下)ため、下のシェルフで補う。
        // 過渡音保護は軽度域では誤検出の粒短縮が逆にパリパリの
        // 一因だったため止め、極端な変更時だけ使う。
        const bool mild = speed >= 0.78 && speed <= 1.12
                          && semis >= -6 && semis <= 6;
        const int hopDivisor = mild ? 8 : 4;
        int lastGrain = normalGrain, lastHop = normalGrain / hopDivisor;
        // 短絡でexchangeが飛ぶと次ブロックでもう一度リセットされ、
        // 冒頭が繰り返されていたため、先に必ず消費する(v0.40.1)
        const bool olaReset = olaResetPending.exchange (false);
        // 軽度域/極端値の境界を跨いだら粒を捨てて組み直す(v0.45.1)。
        // 分割(低域別ストリーム)は軽度域だけ。極端値では従来の
        // 1ストリームに戻す(長い低域粒の重なりで低域が痩せるため
        // シミュレーションで確認)。混ぜると低域が二重になる。
        if (! olaActive || olaReset || mild != olaSplitMode)
        {
            for (auto& chBuf : olaBuf) chBuf.fill (0.0f);
            olaWinBuf.fill (0.0f);
            olaReadPos = 0;
            olaNextGrain = 0;
            olaSourcePos = playerPos.load();
            if (! std::isfinite (olaSourcePos) || olaSourcePos < 0.0)
                olaSourcePos = 0.0;
            olaPrevGrainPos = -1.0;
            olaPrevGrain = 0;
            olaPrevHop = 0;
            olaEndedPending = false;
            for (auto& chBuf : olaLowBuf) chBuf.fill (0.0f); // v0.45
            olaLowWinBuf.fill (0.0f);
            olaLowNextGrain = 0;
            olaLowSourcePos = olaSourcePos;
            olaLowPrevGrainPos = -1.0;
            olaLowPrevGrain = 0;
            olaLowPrevHop = 0;
            olaLowEndedPending = false;
            olaHistCount = 0; // v0.45.1 高域粒の位置履歴
            olaHighScratchCount = 0; // v0.48 帯域キャッシュも捨てる
            olaLowScratchCount = 0;
            olaBandCacheLen = -1;
            olaSplitMode = mild;
            olaShelfDb = 0.0f;
            olaMakeup = 1.0f;
            for (int c = 0; c < 2; ++c)
                olaShelfX1[c] = olaShelfX2[c] = olaShelfY1[c] = olaShelfY2[c] = 0.0f;
            olaActive = true;
        }
        const double srcStep = pitchRatio * playerFileRate / sr; // 粒内の読み進み
        // 探索用の線形補間読み(相関計算専用。粒本体は3次補間のまま)
        auto readLin = [&] (const float* in, double pos) -> float
        {
            if (len < 2) return in[0];
            // 曲頭の過渡音検出は負の位置を読む(v0.43.1)。丸めないと
            // 外挿で値が数倍〜数十倍になり検出が壊れる
            pos = juce::jlimit (0.0, (double) (len - 1), pos);
            const int i0 = juce::jlimit (0, len - 2, (int) std::floor (pos));
            const float frac = (float) (pos - (double) i0);
            return in[i0] * (1.0f - frac) + in[i0 + 1] * frac;
        };
        // ピッチ上げ時の簡易アンチエイリアス付き読み(v0.43)。
        // v0.44: #2で既にパリパリが出ていたため、半音数に応じて
        // 幅を広げる(#2で約0.48、#4で約0.57、#12で0.65)。
        // 広げ過ぎると籠るため、シェルフ補正とセットの妥協点。
        const double aaWidth = 0.40 + 0.25 * juce::jmin (1.0,
            juce::jmax (0, semis) / 6.0);
        auto readGrain = [&] (const float* in, double pos) -> float
        {
            if (srcStep <= 1.03)
                return readAt (in, pos);
            return 0.25f * (readAt (in, pos - aaWidth * srcStep)
                            + 2.0f * readAt (in, pos)
                            + readAt (in, pos + aaWidth * srcStep));
        };
        // 帯域抽出(v0.45.1): 粒の範囲+プリロール分を180Hzの
        // Linkwitz-Riley 4次クロスオーバー(2次バターワース2段)へ
        // 通し、低域/高域成分をスクラッチへ作る。v0.45の
        // 「高域=原音-低域(2次LP)」は位相遅れのため低域側にも
        // 高域成分が大きく残り、低域/高域で粒位置がずれると
        // 干渉してバスが消えたり膨らんだりした(シミュレーション:
        // 110Hz正弦でRMSが約1/4、音楽信号で+38%)。LR4は帯域外の
        // 漏れが小さく、足すとほぼ平坦に戻る。
        const double xoW0 = 2.0 * juce::MathConstants<double>::pi
                            * 180.0 / juce::jmax (8000.0, playerFileRate);
        const double xoAlpha = std::sin (xoW0) / (2.0 * 0.7071);
        const double xoCos = std::cos (xoW0);
        const double xoA0 = 1.0 + xoAlpha, xoA1 = -2.0 * xoCos;
        const double xoA2 = 1.0 - xoAlpha;
        // lowBand=true: LP2段→olaLowScratch / false: HP2段→olaHighScratch
        auto computeBand = [&] (double startPos, double endPos,
                                int& scratchStart, bool lowBand) -> int
        {
            const double b0 = lowBand ? (1.0 - xoCos) / 2.0
                                      : (1.0 + xoCos) / 2.0;
            const double b1 = lowBand ? (1.0 - xoCos) : -(1.0 + xoCos);
            const double b2 = b0;
            const int preroll = (int) std::lround (4096.0 * fileScale);
            scratchStart = (int) std::floor (startPos);
            const int from = scratchStart - preroll;
            int count = (int) std::ceil (endPos) - scratchStart + 2;
            count = juce::jlimit (0, olaLowScratchSize, count);
            double x1[2] = {}, x2[2] = {}, y1[2] = {}, y2[2] = {};
            double u1[2] = {}, u2[2] = {}, v1[2] = {}, v2[2] = {};
            for (int pp = from; pp < scratchStart + count; ++pp)
            {
                double wp = (double) pp;
                const bool ok = wrapPos (wp);
                for (int c = 0; c < 2; ++c)
                {
                    const double x = ok ? (double) readLin (c == 0 ? inL : inR, wp)
                                        : 0.0;
                    const double y = (b0 * x + b1 * x1[c] + b2 * x2[c]
                                      - xoA1 * y1[c] - xoA2 * y2[c]) / xoA0;
                    x2[c] = x1[c]; x1[c] = x;
                    y2[c] = y1[c]; y1[c] = y;
                    const double z = (b0 * y + b1 * u1[c] + b2 * u2[c]
                                      - xoA1 * v1[c] - xoA2 * v2[c]) / xoA0;
                    u2[c] = u1[c]; u1[c] = y;
                    v2[c] = v1[c]; v1[c] = z;
                    if (pp >= scratchStart)
                        (lowBand ? olaLowScratch : olaHighScratch)
                            [(size_t) c][(size_t) (pp - scratchStart)]
                            = (float) z;
                }
            }
            return count;
        };
        auto bandAt = [&] (bool lowBand, int c, double pos,
                           int scratchStart, int scratchCount) -> float
        {
            const double rel = pos - (double) scratchStart;
            if (rel < 0.0 || rel >= (double) (scratchCount - 1))
                return 0.0f; // 範囲外はその帯域なし(粒の端で窓も小さい)
            const int i0 = (int) std::floor (rel);
            const float frac = (float) (rel - (double) i0);
            const auto& buf = (lowBand ? olaLowScratch : olaHighScratch)
                                  [(size_t) c];
            return buf[(size_t) i0] * (1.0f - frac)
                   + buf[(size_t) (i0 + 1)] * frac;
        };
        // 帯域チャンクの確保(v0.48)。必要な範囲がキャッシュ内に
        // あれば使い回し、無ければ32768サンプル分まとめて抽出する。
        // 曲・A/B・リピート・ファイルレートが変わったら作り直す。
        auto ensureBand = [&] (double needStart, double needEnd,
                               bool lowBand, int& scratchStart,
                               int& scratchCount)
        {
            const int repeatMode = playerRepeat.load();
            if (olaBandCacheLen != len || olaBandCacheRepeat != repeatMode
                || olaBandCacheA != aSamp || olaBandCacheB != bSamp
                || olaBandCacheRate != playerFileRate)
            {
                olaHighScratchCount = 0;
                olaLowScratchCount = 0;
                olaBandCacheLen = len;
                olaBandCacheRepeat = repeatMode;
                olaBandCacheA = aSamp;
                olaBandCacheB = bSamp;
                olaBandCacheRate = playerFileRate;
            }
            int& cacheStart = lowBand ? olaLowScratchStart
                                      : olaHighScratchStart;
            int& cacheCount = lowBand ? olaLowScratchCount
                                      : olaHighScratchCount;
            if (cacheCount > 0
                && needStart >= (double) cacheStart
                && needEnd < (double) (cacheStart + cacheCount - 1))
            {
                scratchStart = cacheStart;
                scratchCount = cacheCount;
                return;
            }
            const double chunkStart = std::floor (needStart) - 1024.0;
            const int chunkCount = juce::jlimit (
                0, olaLowScratchSize,
                juce::jmax (32768,
                            (int) std::ceil (needEnd - chunkStart) + 2));
            cacheCount = computeBand (chunkStart,
                                      chunkStart + chunkCount - 2,
                                      cacheStart, lowBand);
            scratchStart = cacheStart;
            scratchCount = cacheCount;
        };
        // 窓テーブル確保(v0.48)。値は従来のcos+pow計算と同じ。
        auto ensureWinTable = [&] (int grainSize, bool mildWindow,
                                   std::array<float, olaWinTableSize>& table,
                                   int& tableGrain, bool* tableMild)
        {
            if (tableGrain == grainSize
                && (tableMild == nullptr || *tableMild == mildWindow))
                return;
            const int n = juce::jmin (grainSize, olaWinTableSize);
            for (int i = 0; i < n; ++i)
            {
                const float hann = 0.5f - 0.5f * std::cos (
                    2.0f * juce::MathConstants<float>::pi * (float) i
                    / (float) grainSize);
                table[(size_t) i] = mildWindow ? std::pow (hann, 0.65f)
                                               : hann;
            }
            tableGrain = grainSize;
            if (tableMild != nullptr) *tableMild = mildWindow;
        };
        // 末尾待ちの間に1曲リピート/A-Bが有効になったら通常再生へ戻す
        if (olaEndedPending && (abValid || playerRepeat.load() == 1))
            olaEndedPending = false;
        if (olaLowEndedPending && (abValid || playerRepeat.load() == 1))
            olaLowEndedPending = false; // v0.45
        // このブロック+粒1つ分先まで粒を置く
        // リングバッファを一周して未読分を上書きしない範囲まで置く
        const juce::int64 placeLimit = olaReadPos
            + (std::min<juce::int64>) (num + normalGrain,
                                       olaSize - normalGrain - 64);
        while (olaNextGrain < placeLimit && ! olaEndedPending)
        {
            if (! wrapPos (olaSourcePos))
            {
                // 基準位置が末尾に達しても、置いた粒の尾がまだ出力されて
                // いない。出し切ってから終了する(v0.42.1)。
                olaEndedPending = true;
                // 前の粒の実寸で尾を測る(v0.43.1。ブロックをまたぐと
                // ローカルのlastGrainが通常粒に戻り尾を長く読み過ぎた)
                olaEndPos = (olaNextGrain > 0 && olaPrevHop > 0)
                                ? olaNextGrain - olaPrevHop + olaPrevGrain
                                : (olaNextGrain > 0
                                       ? olaNextGrain - lastHop + lastGrain
                                       : olaReadPos);
                break;
            }
            // 過渡音検出(v0.43): 粒の範囲を短い窓で見て、直前窓より
            // 急に大きくなった所があればアタックとみなす
            bool transient = false;
            if (! mild) // 軽度域では誤検出がパリパリの一因(v0.44)
            {
                const int winSamp = juce::jmax (64, (int) std::lround (128.0 * fileScale));
                const double span = normalGrain * srcStep;
                double prevE = -1.0;
                for (double off = -winSamp; off < span && ! transient; off += winSamp)
                {
                    double e = 0.0;
                    float peak = 0.0f;
                    const int step = juce::jmax (1, winSamp / 32);
                    for (int k = 0; k < winSamp; k += step)
                    {
                        double pp = olaSourcePos + off + k;
                        if (! wrapPos (pp)) pp = olaSourcePos;
                        const float v = 0.5f * (readLin (inL, pp) + readLin (inR, pp));
                        e += (double) v * v;
                        peak = juce::jmax (peak, std::abs (v));
                    }
                    if (prevE >= 0.0 && e > 9.0 * juce::jmax (prevE, 1.0e-9)
                        && peak > 0.12f)
                        transient = true;
                    prevE = e;
                }
            }
            const int grain = transient ? round64 (baseGrain * 0.70)
                                        : normalGrain;
            const int hop = grain / hopDivisor;
            lastGrain = grain;
            lastHop = hop;
            double grainPos = olaSourcePos;
            // 波形合わせ(WSOLA): 前の粒の自然な続きと一番合う位置を
            // 基準位置の周辺から探す(粗く→細かく)。探索範囲は遅い/
            // 低い時(低音の周期が長い)は広く、アタック時は狭くする。
            const int search = transient
                ? juce::jlimit (32, 256, (int) std::lround (96.0 * fileScale))
                : juce::jlimit (128, 1024, (int) std::lround (
                      ((speed < 0.6 || semis <= -5) ? 768.0 : 512.0)
                      * fileScale));
            if (olaPrevGrainPos >= 0.0 && olaSourcePos > search + 100.0
                && (abValid || playerRepeat.load() == 1
                    || olaSourcePos + search + grain * srcStep < (double) len))
            {
                // v0.48: 候補ごとに補間読み+巻き戻し判定を繰り返す
                // 旧方式は粒1つで約27万回の読み直しになり、音声
                // スレッドの負荷が跳ねて速度変更時に音がバグる一因
                // だった。候補位置をsrcStep刻みの格子にして1回だけ
                // 読み、相関は単純な積和で取る(シミュレーション:
                // 速度0.85/0.9/0.95xの指標は従来と同一、#2〜4も
                // 包絡のばらつきは改善、処理は約4倍速)。
                const int cmpLen = juce::jmin (
                    (int) std::lround (1024.0 * fileScale), grain - hop);
                const int cmpN = juce::jlimit (16, 512, (int) std::lround (
                    cmpLen / (2.0 * juce::jmax (0.25, srcStep))));
                const int jMax = juce::jlimit (8, 3000, (int) std::lround (
                    search / juce::jmax (0.25, srcStep)));
                const int baseN = juce::jmin (8192, 2 * jMax + 2 * cmpN + 1);
                const int prevHop = olaPrevHop > 0 ? olaPrevHop : hop;
                double eTail = 0.0;
                for (int k = 0; k < cmpN; ++k)
                {
                    // 重なり区間の頭ほど重く見る(v0.44)
                    const float kw = 1.0f - 0.5f * (float) k
                                     / (float) juce::jmax (1, cmpN);
                    olaSearchKw[(size_t) k] = kw;
                    // 自然な続きは「前の粒の送り」分先(v0.43.1)
                    double tp = olaPrevGrainPos
                                + (prevHop + 2 * k) * srcStep;
                    if (! wrapPos (tp)) tp = olaPrevGrainPos;
                    for (int c = 0; c < 2; ++c)
                    {
                        const float v = readLin (c == 0 ? inL : inR, tp) * kw;
                        olaSearchTarget[(size_t) c][(size_t) k] = v;
                        eTail += (double) v * v;
                    }
                }
                for (int m = 0; m < baseN; ++m)
                {
                    double bp = olaSourcePos + (m - jMax) * srcStep;
                    if (! wrapPos (bp)) bp = olaSourcePos;
                    olaSearchBase[0][(size_t) m] = readLin (inL, bp);
                    olaSearchBase[1][(size_t) m] = readLin (inR, bp);
                }
                auto scoreJ = [&] (int j) -> double
                {
                    const int off = j + jMax;
                    if (off < 0 || off + 2 * (cmpN - 1) >= baseN)
                        return -1.0e30;
                    float dot = 0.0f, eCand = 0.0f;
                    for (int c = 0; c < 2; ++c)
                    {
                        const float* base = olaSearchBase[(size_t) c].data()
                                            + off;
                        const float* tgt = olaSearchTarget[(size_t) c].data();
                        for (int k = 0; k < cmpN; ++k)
                        {
                            const float v = base[2 * k]
                                            * olaSearchKw[(size_t) k];
                            dot += tgt[k] * v;
                            eCand += v * v;
                        }
                    }
                    return (double) dot
                           / std::sqrt ((double) eCand * eTail + 1.0e-12);
                };
                double bestScore = -1.0e30;
                int bestJ = 0;
                for (int j = -jMax; j <= jMax; j += 4)
                {
                    const double sc = scoreJ (j);
                    if (sc > bestScore) { bestScore = sc; bestJ = j; }
                }
                for (int j = bestJ - 3; j <= bestJ + 3; ++j)
                {
                    if (j < -jMax || j > jMax) continue;
                    const double sc = scoreJ (j);
                    if (sc > bestScore) { bestScore = sc; bestJ = j; }
                }
                grainPos = olaSourcePos + bestJ * srcStep;
            }
            // 高域側の粒(v0.45.1): 軽度域はLR4高域、極端値では
            // 従来通り原音そのまま(1ストリーム)
            int hiScratchStart = 0, hiScratchCount = 0;
            if (mild)
                ensureBand (grainPos - aaWidth * srcStep - 2.0,
                            grainPos + grain * srcStep
                                + aaWidth * srcStep + 2.0,
                            false, hiScratchStart, hiScratchCount);
            ensureWinTable (grain, mild, olaWinTable, olaWinTableGrain,
                            &olaWinTableMild);
            auto readHigh = [&] (int c, const float* in, double sp,
                                 double wrapped) -> float
            {
                if (! mild) return readGrain (in, wrapped);
                if (srcStep <= 1.03)
                    return bandAt (false, c, sp, hiScratchStart,
                                   hiScratchCount);
                // ピッチ上げ時の簡易AA(v0.43)を高域スクラッチにも
                return 0.25f * (bandAt (false, c, sp - aaWidth * srcStep,
                                        hiScratchStart, hiScratchCount)
                                + 2.0f * bandAt (false, c, sp,
                                                 hiScratchStart,
                                                 hiScratchCount)
                                + bandAt (false, c, sp + aaWidth * srcStep,
                                          hiScratchStart, hiScratchCount));
            };
            for (int i = 0; i < grain; ++i)
            {
                const double sp = grainPos + i * srcStep;
                if (sp >= (double) len && ! abValid
                    && playerRepeat.load() != 1)
                    break; // 曲末尾の粒は途中まで
                double wrapped = sp;
                if (! wrapPos (wrapped)) break;
                // 窓はテーブル参照(v0.48)。軽度域はHann^0.65(v0.44)
                const float w = olaWinTable[(size_t) i];
                const int idx = (int) ((olaNextGrain + i) & (olaSize - 1));
                olaBuf[0][(size_t) idx] += readHigh (0, inL, sp, wrapped) * w;
                olaBuf[1][(size_t) idx] += readHigh (1, inR, sp, wrapped) * w;
                olaWinBuf[(size_t) idx] += w; // 窓和正規化用(v0.43)
            }
            olaPrevGrainPos = grainPos;
            olaPrevGrain = grain;
            olaPrevHop = hop;
            // 低域粒が同じずれ量を使えるよう位置を記録(v0.45.1)
            if (olaHistCount >= (1 << 30)) // 長時間再生で溢れないよう
                olaHistCount -= (1 << 30) / olaHistSize * olaHistSize;
            olaHistStart[(size_t) (olaHistCount % olaHistSize)] = olaNextGrain;
            olaHistPos[(size_t) (olaHistCount % olaHistSize)] = grainPos;
            ++olaHistCount;
            olaNextGrain += hop;
            olaSourcePos += hop * speed * playerFileRate / sr;
        }
        // 低域専用ストリーム(v0.45.1): 長い粒(約128ms)を87.5%重ねる。
        // 粒位置は高域粒の波形合わせのずれ量をそのまま共有する。
        // v0.45は低域側でも独立に探索(±1536・全帯域)していたため、
        // 低域と高域のタイミングが数十ms単位でずれて干渉し、
        // バスのレベルが暴れた。共有にするとクロスオーバー付近も
        // 揃い、探索も無くなるのでCPUはv0.44並みに戻る
        // (シミュレーション: 音楽信号RMSが単体比+38%→約0%、
        // 110Hz正弦の相殺も解消、低域包絡のばらつきは改善維持)。
        // 軽度域以外では置かない(上の境界リセット参照)。
        if (mild)
        {
            const int lowGrain = juce::jlimit (2048, 12288,
                (int) std::lround (6144.0 * srScale / 64.0) * 64);
            const int lowHop = lowGrain / 8;
            juce::int64 lowPlaceLimit = olaReadPos
                + (std::min<juce::int64>) (num + lowGrain,
                                           olaSize - lowGrain - 64);
            // 対応する高域粒が置かれた所までしか置かない。
            // 曲末尾で高域が止まった後は上限を外し、低域の尾を
            // 最後のずれ量のまま出し切る(外さないと終了判定に
            // 届かず曲が終わらない)。
            if (! olaEndedPending)
                lowPlaceLimit = (std::min) (lowPlaceLimit, olaNextGrain);
            while (olaLowNextGrain < lowPlaceLimit && ! olaLowEndedPending)
            {
                if (! wrapPos (olaLowSourcePos))
                {
                    olaLowEndedPending = true;
                    olaLowEndPos = (olaLowNextGrain > 0 && olaLowPrevHop > 0)
                        ? olaLowNextGrain - olaLowPrevHop + olaLowPrevGrain
                        : olaReadPos;
                    break;
                }
                // 直近の高域粒(開始位置<=低域粒の開始)のずれ量を継ぐ
                double grainPos = olaLowSourcePos;
                const int histN = (std::min) (olaHistCount, olaHistSize);
                for (int i = 0; i < histN; ++i)
                {
                    const int idx = (olaHistCount - 1 - i) % olaHistSize;
                    if (olaHistStart[(size_t) idx] <= olaLowNextGrain)
                    {
                        grainPos = olaHistPos[(size_t) idx]
                            + (double) (olaLowNextGrain
                                        - olaHistStart[(size_t) idx])
                                  * speed * playerFileRate / sr;
                        break;
                    }
                }
                // v0.47: v0.46のずれ平滑化は実機で揺れが悪化したため
                // 撤去し、v0.45.1通り高域粒のずれ量をそのまま共有する。
                // 平滑化すると低域だけ高域と数msずれた位置の音になり、
                // クロスオーバー付近で干渉してうねりが増えたとみられる。
                int loScratchStart = 0, loScratchCount = 0;
                ensureBand (grainPos - 2.0,
                            grainPos + lowGrain * srcStep + 2.0,
                            true, loScratchStart, loScratchCount);
                ensureWinTable (lowGrain, true, olaLowWinTable,
                                olaLowWinTableGrain, nullptr);
                for (int i = 0; i < lowGrain; ++i)
                {
                    const double sp = grainPos + i * srcStep;
                    if (sp >= (double) len && ! abValid
                        && playerRepeat.load() != 1)
                        break;
                    double wrapped = sp;
                    if (! wrapPos (wrapped)) break;
                    const float w = olaLowWinTable[(size_t) i]; // v0.48
                    const int idx = (int) ((olaLowNextGrain + i)
                                           & (olaSize - 1));
                    olaLowBuf[0][(size_t) idx] +=
                        bandAt (true, 0, sp, loScratchStart, loScratchCount)
                        * w * 1.06f; // 低域レベル補正(v0.45.1)
                    olaLowBuf[1][(size_t) idx] +=
                        bandAt (true, 1, sp, loScratchStart, loScratchCount)
                        * w * 1.06f;
                    olaLowWinBuf[(size_t) idx] += w;
                }
                olaLowPrevGrainPos = grainPos;
                olaLowPrevGrain = lowGrain;
                olaLowPrevHop = lowHop;
                olaLowNextGrain += lowHop;
                olaLowSourcePos += lowHop * speed * playerFileRate / sr;
            }
        }
        // 遅くした時の籠り・音量低下の補正(v0.42): 粒の重なりで高域が
        // 打ち消し合う分をハイシェルフ+少しのメイクアップで戻す。
        // 速度が1に近い時はほぼ素通し。急に切り替わらないよう平滑化。
        {
            const float stretch = (float) juce::jlimit (0.0, 0.75, 1.0 - speed);
            // v0.43: 補正を少し強めた(0.5xで+4.5dB)。速くした時も
            // 粒の間引きで高域が痩せる分を少し戻す
            const float targetDb = 9.0f * stretch
                + (speed > 1.0 ? (float) (3.0 * juce::jmin (0.5, speed - 1.0))
                               : 0.0f)
                // v0.44: 軽度域の重なり87.5%+AA拡大で高域が痩せる分と、
                // ピッチ上げで痩せる分を少し戻す(#4で約+2.6dB)
                + (mild ? 1.2f : 0.0f)
                + (semis > 0 ? (float) juce::jmin (2.1, 0.35 * semis)
                             : 0.0f);
            const float targetMakeup = 1.0f + 0.55f * stretch * stretch
                + (speed > 1.0 ? (float) (0.10 * juce::jmin (1.0, speed - 1.0))
                               : 0.0f);
            olaShelfDb += (targetDb - olaShelfDb) * 0.15f;
            olaMakeup += (targetMakeup - olaMakeup) * 0.15f;
        }
        // ハイシェルフ係数(RBJ)。0dB付近ではほぼ素通しになる。
        float sb0 = 1.0f, sb1 = 0.0f, sb2 = 0.0f, sa1 = 0.0f, sa2 = 0.0f;
        if (olaShelfDb > 0.02f)
        {
            const double A = std::pow (10.0, olaShelfDb / 40.0);
            const double w0 = 2.0 * juce::MathConstants<double>::pi
                              * 3500.0 / sr;
            const double alpha = std::sin (w0) / (2.0 * 0.7071);
            const double cw = std::cos (w0);
            const double sqA = std::sqrt (A);
            const double b0 = A * ((A + 1.0) + (A - 1.0) * cw + 2.0 * sqA * alpha);
            const double b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cw);
            const double b2 = A * ((A + 1.0) + (A - 1.0) * cw - 2.0 * sqA * alpha);
            const double a0 = (A + 1.0) - (A - 1.0) * cw + 2.0 * sqA * alpha;
            const double a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cw);
            const double a2 = (A + 1.0) - (A - 1.0) * cw - 2.0 * sqA * alpha;
            sb0 = (float) (b0 / a0); sb1 = (float) (b1 / a0);
            sb2 = (float) (b2 / a0); sa1 = (float) (a1 / a0);
            sa2 = (float) (a2 / a0);
        }
        const float outGain = gain * olaMakeup;
        for (int i = 0; i < num; ++i)
        {
            const int idx = (int) (olaReadPos & (olaSize - 1));
            // 窓和正規化(v0.43): 定常時は窓和=2で従来の半分と同じ。
            // 粒サイズ変化・A/B巻き戻し・末尾でも音量がうねらない。
            // 冒頭/末尾で窓和が小さい所は下限で割り、急な立ち上がりや
            // 尾の持ち上げ過ぎを防ぐ
            const float winSum = olaWinBuf[(size_t) idx];
            const float norm = outGain / juce::jmax (winSum, 0.9f);
            float vL = olaBuf[0][(size_t) idx] * norm;
            float vR = olaBuf[1][(size_t) idx] * norm;
            olaBuf[0][(size_t) idx] = 0.0f; // 読んだら消す(次の周回用)
            olaBuf[1][(size_t) idx] = 0.0f;
            olaWinBuf[(size_t) idx] = 0.0f;
            // 低域ストリームを足す(v0.45)。窓和正規化は別々に。
            // v0.47: v0.46の動的低域補正(EQ的な持ち上げ)は実機で
            // 揺れが悪化したため撤去。補正ゲイン自体のうねりが
            // バスの強弱に重なって聞こえたとみられる。
            {
                const float lowNorm = outGain
                    / juce::jmax (olaLowWinBuf[(size_t) idx], 0.9f);
                vL += olaLowBuf[0][(size_t) idx] * lowNorm;
                vR += olaLowBuf[1][(size_t) idx] * lowNorm;
                olaLowBuf[0][(size_t) idx] = 0.0f;
                olaLowBuf[1][(size_t) idx] = 0.0f;
                olaLowWinBuf[(size_t) idx] = 0.0f;
            }
            // シェルフは0dB付近でも常時通す(v0.42.1)。止めると状態が
            // 古いまま凍り、速度を戻して再開した瞬間にクリックになる。
            // 0dBでは係数が恒等(sb0=1・他0)なので音は変わらない。
            {
                const float yL = sb0 * vL + sb1 * olaShelfX1[0]
                                 + sb2 * olaShelfX2[0]
                                 - sa1 * olaShelfY1[0] - sa2 * olaShelfY2[0];
                const float yR = sb0 * vR + sb1 * olaShelfX1[1]
                                 + sb2 * olaShelfX2[1]
                                 - sa1 * olaShelfY1[1] - sa2 * olaShelfY2[1];
                olaShelfX2[0] = olaShelfX1[0]; olaShelfX1[0] = vL;
                olaShelfY2[0] = olaShelfY1[0]; olaShelfY1[0] = yL;
                olaShelfX2[1] = olaShelfX1[1]; olaShelfX1[1] = vR;
                olaShelfY2[1] = olaShelfY1[1]; olaShelfY1[1] = yR;
                vL = yL; vR = yR;
            }
            outL[i] = vL;
            outR[i] = vR;
            ++olaReadPos;
        }
        // 表示/一時停止位置は「先読みした粒の分」を差し引いた現在位置。
        // 以前は粒長固定で引いていたため速度/半音で最大約85msずれ、
        // 速度1.0へ戻した時や再開時に跳んでいた(v0.40.1)
        playerPos.store (juce::jlimit (0.0, (double) len,
            olaSourcePos - (double) (olaNextGrain - olaReadPos)
                               * speed * playerFileRate / sr));
        if (olaEndedPending && olaReadPos >= olaEndPos
            && (! olaSplitMode
                || (olaLowEndedPending && olaReadPos >= olaLowEndPos)))
        {
            olaEndedPending = false;
            olaLowEndedPending = false;
            playerPos.store ((double) len);
            playerPlaying.store (false);
            playerEnded.store (true);
            olaActive = false;
        }
    }
    // 曲のドラッグ＆ドロップ追加(v0.40): 表へ落とすとプレイリストへ。
    // 音声ファイルchが無い時は勝手にマイクを奪わず、案内を出す。
    static bool isAudioFileName (const juce::String& name)
    {
        const auto lower = name.toLowerCase();
        return lower.endsWith (".wav") || lower.endsWith (".mp3")
            || lower.endsWith (".flac") || lower.endsWith (".ogg")
            || lower.endsWith (".aif") || lower.endsWith (".aiff");
    }
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (auto& f : files)
            if (isAudioFileName (f)) return true;
        return false;
    }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        int added = 0;
        for (auto& f : files)
            if (isAudioFileName (f))
            { playlist.push_back (juce::File (f)); ++added; }
        if (added == 0) return;
        if (playlistIndex < 0 && ! playlist.empty())
            playerLoadIndex (0, false);
        bool hasFileCh = false;
        for (int c = 0; c < channelCount(); ++c)
            if (channels[(size_t) c].fileInput.load()) hasFileCh = true;
        soloStatusLabel.setText (
            juce::String::fromUTF8 ("曲を") + juce::String (added)
                + juce::String::fromUTF8 ("曲追加しました")
                + (hasFileCh ? juce::String()
                             : juce::String::fromUTF8 (
                                   "。流すにはチャンネルの設定でaudio typeを"
                                   "「音声ファイル（プレイリスト）」にしてください")),
            juce::dontSendNotification);
        updateRemoteSnapshot();
        repaint();
    }
    // プレイリストは別窓ではなく右ドロワー(v0.41)。表内を圧迫しない
    // よう、開く時は窓幅をドロワー分広げ、閉じたら元の幅へ戻す(v0.42)。
    void togglePlaylistDrawer (bool show)
    {
        if (show == playlistDrawerShown)
        {
            if (playlistPanel != nullptr)
                playlistPanel->setVisible (show);
            resized();
            repaint();
            return;
        }
        playlistDrawerShown = show;
        if (playlistPanel != nullptr)
            playlistPanel->setVisible (show);
        auto* w = findParentComponentOfClass<juce::DocumentWindow>();
        // 最大化中(WindowsではisFullScreen=最大化)は窓幅を変えない。
        // 広げようとするとドロワー分が画面右へはみ出して見えなくなる
        // ため、最大化中は窓内で表を圧迫して出す(v0.42.1)。
        const bool maximised = w != nullptr && w->isFullScreen();
        if (show)
        {
            playlistDrawerWidenedBy = 0;
            if (! maximised)
            {
                const int delta = playlistDrawerWidth + 10;
                int target = getWidth() + delta;
                // 画面(userArea)に収まる幅までしか広げない。収まらない
                // 分は表が圧迫されるが、ドロワー自体は必ず見える。
                if (w != nullptr)
                    if (auto* disp = juce::Desktop::getInstance().getDisplays()
                                         .getDisplayForRect (w->getBounds()))
                    {
                        const int frame = juce::jmax (0, w->getWidth() - getWidth());
                        target = juce::jmin (target,
                                             disp->userArea.getWidth() - frame);
                    }
                target = juce::jmax (getWidth(), target);
                playlistDrawerWidenedBy = target - getWidth();
                if (playlistDrawerWidenedBy > 0)
                    setSize (target, getHeight());
                // 広げた分が画面右へはみ出す時は窓を左へ寄せる
                if (w != nullptr)
                    if (auto* disp = juce::Desktop::getInstance().getDisplays()
                                         .getDisplayForRect (w->getBounds()))
                    {
                        const auto user = disp->userArea;
                        if (w->getRight() > user.getRight())
                        {
                            playlistDrawerPreOpenX = w->getX();
                            w->setTopLeftPosition (
                                juce::jmax (user.getX(),
                                            user.getRight() - w->getWidth()),
                                w->getY());
                            playlistDrawerShiftedX = w->getX();
                        }
                        else
                            playlistDrawerShiftedX = playlistDrawerPreOpenX
                                                   = w->getX();
                    }
            }
        }
        else if (! maximised)
        {
            // 開く時に実際に広げた分だけ戻す(開いている間の手動
            // リサイズは壊さない)。左へ寄せていて、その後窓を動かして
            // いなければ元のXへも戻す(v0.42.1)。
            if (playlistDrawerWidenedBy > 0)
                setSize (juce::jmax (1100,
                                     getWidth() - playlistDrawerWidenedBy),
                         getHeight());
            if (w != nullptr && w->getX() == playlistDrawerShiftedX
                && playlistDrawerPreOpenX != playlistDrawerShiftedX)
                w->setTopLeftPosition (playlistDrawerPreOpenX, w->getY());
            playlistDrawerWidenedBy = 0;
        }
        else
            playlistDrawerWidenedBy = 0; // 最大化中に閉じたら幅は触らない
        repaint();
    }
    void openPlaylistWindow()
    {
        if (playlistPanel != nullptr)
        {
            togglePlaylistDrawer (! playlistDrawerShown);
            return;
        }
        struct Content : public juce::Component,
                         public juce::FileDragAndDropTarget, // ここへもD&D(v0.41)
                         private juce::ListBoxModel,
                         private juce::Timer
        {
            MainComponent& owner;
            // 一覧(v0.50): Deleteキーとドラッグ挿入位置の線を担当。
            // 選択・スクロールはListBox標準(Ctrl/Shift複数選択)。
            struct PlaylistListBox : public juce::ListBox
            {
                std::function<void()> onDeleteKey;
                int dragInsertRow = -1; // ドラッグ中の挿入位置(-1=なし)
                PlaylistListBox()
                {
                    setComponentID ("playlistList");
                    setMultipleSelectionEnabled (true);
                    setWantsKeyboardFocus (true);
                }
                bool keyPressed (const juce::KeyPress& key) override
                {
                    if (key == juce::KeyPress::deleteKey && onDeleteKey)
                    { onDeleteKey(); return true; }
                    return juce::ListBox::keyPressed (key);
                }
                void paintOverChildren (juce::Graphics& g) override
                {
                    if (dragInsertRow < 0) return;
                    int y = 2;
                    const int numRows = getListBoxModel() != nullptr ? getListBoxModel()->getNumRows() : 0;
                    if (numRows > 0)
                        y = dragInsertRow < numRows
                            ? getRowPosition (dragInsertRow, true).getY()
                            : getRowPosition (numRows - 1, true).getBottom();
                    g.setColour (ui::accent);
                    g.fillRect (4, y - 2, getWidth() - 8, 4);
                    juce::Path tri;
                    tri.startNewSubPath (4.0f, (float) y - 7.0f);
                    tri.lineTo (14.0f, (float) y);
                    tri.lineTo (4.0f, (float) y + 7.0f);
                    tri.closeSubPath();
                    g.fillPath (tri);
                }
            };
            PlaylistListBox list;
            std::vector<int> dragRows;       // ドラッグ中の曲(複数可)
            juce::Point<int> dragStartPos;
            bool draggingRows = false;
            bool deleteConfirmOpen = false;  // 確認ポップアップ二重防止
            juce::Label titleLabel, posLabel, statusLabel, hintLabel;
            IconButton addButton { IconButton::Kind::musicPlus }; // 曲を追加
            IconButton removeButton { IconButton::Kind::trash }; // 選択曲を削除
            IconButton clearButton { IconButton::Kind::clearAll }; // 全消去
            PlayerIconButton prevButton { PlayerIconButton::Kind::prev };
            PlayerIconButton playButton { PlayerIconButton::Kind::play };
            PlayerIconButton stopButton { PlayerIconButton::Kind::stop };
            PlayerIconButton nextButton { PlayerIconButton::Kind::next };
            IconButton closeButton { IconButton::Kind::close };
            PlayerIconButton repeatButton { PlayerIconButton::Kind::repeat };
            PlayerIconButton shuffleButton { PlayerIconButton::Kind::shuffle };
            juce::TextButton aButton { "A" }, bButton { "B" };
            // A/B解除ボタンはv0.51で削除(A/B再押で解除できるため)
            SeekBar seekBar; // A/B区間が青くなる再生バー(v0.41)
            NoArrowSlider gainSlider; // 上下は音量側だけ(v0.51)
            StepSlider speedSlider, pitchSlider; // バークリックで一定量増減(v0.40)
            juce::Label speedLabel, gainLabel, pitchLabel;
            explicit Content (MainComponent& o) : owner (o)
            {
                titleLabel.setFont (ui::fontTitle()); // v0.50 タイトル少し拡大
                addAndMakeVisible (titleLabel);
                closeButton.setTooltip (juce::String::fromUTF8 ("プレイリストを閉じる"));
                closeButton.onClick = [this] { owner.togglePlaylistDrawer (false); };
                closeButton.setWantsKeyboardFocus (false);
                addAndMakeVisible (closeButton);
                // A/Bは今は1文字だけなので大きくてよい(v0.52.2。
                // 時刻はツールチップへ移したため切れる心配はない)
                for (juce::TextButton* b : std::initializer_list<juce::TextButton*> {
                                 &prevButton, &playButton, &stopButton,
                                 &nextButton,
                                 &repeatButton, &shuffleButton })
                { b->setComponentID ("icon"); b->setWantsKeyboardFocus (false); }
                // こちらもフォーカスを取らない(v0.42.1)。取るとクリック後の
                // スペースが再生/一時停止でなくそのボタンの再押下になる。
                for (juce::TextButton* b : std::initializer_list<juce::TextButton*> {
                                 &aButton, &bButton,
                                 &addButton, &removeButton, &clearButton })
                    b->setWantsKeyboardFocus (false);
                aButton.setComponentID ("abButton"); // v0.52.2
                bButton.setComponentID ("abButton");
                posLabel.setFont (ui::fontBody());
                addAndMakeVisible (posLabel);
                statusLabel.setFont (ui::fontSmall());
                addAndMakeVisible (statusLabel);
                hintLabel.setFont (ui::fontBody()); // v0.45 説明は大きく簡潔に
                hintLabel.setText (juce::String::fromUTF8 (
                    "Ctrl/Shiftで複数選択、ドラッグで並び替え、Deleteで削除。曲はD&Dでも追加可。"),
                    juce::dontSendNotification);
                addAndMakeVisible (hintLabel);
                list.setModel (this);
                list.setRowHeight (34);
                list.onDeleteKey = [this] { requestDeleteSelected (true); };
                list.addMouseListener (this, true); // ドラッグ並び替え(v0.50)
                list.setTooltip (juce::String::fromUTF8 (
                    "Ctrl/Shiftクリックで複数選択。ドラッグで順番変更。Deleteキーで削除"));
                addAndMakeVisible (list);
                addButton.setTooltip (juce::String::fromUTF8 ("曲を追加（複数選択可）"));
                addButton.onClick = [this]
                {
                    owner.playlistChooser = std::make_unique<juce::FileChooser> (
                        juce::String::fromUTF8 ("曲を追加（複数選択可）"),
                        juce::File::getSpecialLocation (
                            juce::File::userMusicDirectory),
                        "*.wav;*.mp3;*.flac;*.ogg;*.aif;*.aiff");
                    owner.playlistChooser->launchAsync (
                        juce::FileBrowserComponent::openMode
                            | juce::FileBrowserComponent::canSelectFiles
                            | juce::FileBrowserComponent::canSelectMultipleItems,
                        [this] (const juce::FileChooser& fc)
                        {
                            for (auto& f : fc.getResults())
                                owner.playlist.push_back (f);
                            if (owner.playlistIndex < 0 && ! owner.playlist.empty())
                                owner.playerLoadIndex (0, false);
                            refresh();
                        });
                };
                addAndMakeVisible (addButton);
                removeButton.onClick = [this] { requestDeleteSelected (false); };
                removeButton.setTooltip (juce::String::fromUTF8 (
                    "選択した曲を削除（複数選択可）"));
                addAndMakeVisible (removeButton);
                clearButton.setTooltip (juce::String::fromUTF8 ("プレイリストを全消去"));
                clearButton.onClick = [this]
                {
                    owner.playerStop();
                    owner.playlist.clear();
                    owner.playlistIndex = -1;
                    owner.playerClearLoaded();
                    refresh();
                };
                addAndMakeVisible (clearButton);
                prevButton.setTooltip (juce::String::fromUTF8 ("前の曲へ"));
                playButton.setTooltip (juce::String::fromUTF8 ("再生 / 一時停止"));
                stopButton.setTooltip (juce::String::fromUTF8 ("停止"));
                nextButton.setTooltip (juce::String::fromUTF8 ("次の曲へ"));
                prevButton.onClick = [this] { owner.playerPrev(); refresh(); };
                addAndMakeVisible (prevButton);
                playButton.onClick = [this]
                {
                    if (owner.playerPlaying.load()) owner.playerPause();
                    else owner.playerPlay();
                    refresh();
                };
                addAndMakeVisible (playButton);
                stopButton.onClick = [this] { owner.playerStop(); refresh(); };
                addAndMakeVisible (stopButton);
                nextButton.onClick = [this] { owner.playerNext (true); refresh(); };
                addAndMakeVisible (nextButton);
                repeatButton.onClick = [this]
                {   // オフ→全曲→1曲→オフ(表と同順 v0.41)
                    const int r = owner.playerRepeat.load();
                    owner.playerRepeat.store (r == 0 ? 2 : r == 2 ? 1 : 0);
                    refresh();
                };
                addAndMakeVisible (repeatButton);
                shuffleButton.onClick = [this]
                {
                    owner.playerShuffle.store (! owner.playerShuffle.load());
                    refresh();
                };
                addAndMakeVisible (shuffleButton);
                aButton.onClick = [this] { owner.playerToggleA(); refresh(); };
                addAndMakeVisible (aButton);
                bButton.onClick = [this] { owner.playerToggleB(); refresh(); };
                addAndMakeVisible (bButton);
                seekBar.onSeek = [this] (double ratio)
                {
                    const double dur = owner.playerDurationSec();
                    if (dur > 0.0) owner.playerSeekSec (ratio * dur);
                };
                addAndMakeVisible (seekBar);
                speedLabel.setText (juce::String::fromUTF8 ("速度"),
                                    juce::dontSendNotification);
                addAndMakeVisible (speedLabel);
                speedSlider.setComponentID ("playerSpeed"); // v0.51 白線・上下キー判定
                speedSlider.setRange (0.25, 2.0, 0.01);
                speedSlider.stepAmount = 0.05; // バー左右クリックで5%ずつ(v0.40)
                speedSlider.setValue (owner.playerSpeed.load(),
                                      juce::dontSendNotification);
                speedSlider.setTextValueSuffix ("x");
                speedSlider.setDoubleClickReturnValue (true, 1.0);
                speedSlider.onValueChange = [this]
                { owner.playerSpeed.store ((float) speedSlider.getValue()); };
                addAndMakeVisible (speedSlider);
                pitchLabel.setText (juce::String::fromUTF8 ("音程"),
                                    juce::dontSendNotification);
                addAndMakeVisible (pitchLabel);
                pitchSlider.setComponentID ("playerPitch"); // v0.51 上下キー判定
                pitchSlider.setRange (-12.0, 12.0, 1.0); // 半音ずつ(v0.40)
                pitchSlider.stepAmount = 1.0; // バー左右クリックで半音増減
                pitchSlider.setValue (owner.playerPitch.load(),
                                      juce::dontSendNotification);
                // 音程は#2/♭4表記(v0.42。たみ指定)
                pitchSlider.textFromValueFunction = [] (double v)
                {
                    const int n = (int) std::lround (v);
                    if (n > 0) return "#" + juce::String (n);
                    if (n < 0) return juce::String::fromUTF8 ("♭")
                                      + juce::String (-n);
                    return juce::String ("0");
                };
                pitchSlider.valueFromTextFunction = [this] (const juce::String& t)
                {
                    // #2/♭4/b4 のほか全角＃・♯も受ける。不正入力は
                    // 0へ飛ばさず今の値を保つ(v0.42.1。以前は"abc"や
                    // "♭-4"で意図と逆/0になっていた)。
                    auto u = t.trim();
                    int sign = 0; // 0=符号なし 1=# -1=♭
                    if (u.startsWith ("#")
                        || u.startsWith (juce::String::fromUTF8 ("＃"))
                        || u.startsWith (juce::String::fromUTF8 ("♯")))
                        sign = 1;
                    else if (u.startsWith (juce::String::fromUTF8 ("♭"))
                             || u.startsWithIgnoreCase ("b"))
                        sign = -1;
                    if (sign != 0) u = u.substring (1).trim();
                    if (u.isEmpty()
                        || ! u.containsOnly ("0123456789.+-")
                        || ! u.containsAnyOf ("0123456789"))
                        return pitchSlider.getValue();
                    const double v = u.getDoubleValue();
                    return sign != 0 ? sign * std::abs (v) : v;
                };
                pitchSlider.setDoubleClickReturnValue (true, 0.0);
                pitchSlider.onValueChange = [this]
                { owner.playerPitch.store ((int) std::lround (pitchSlider.getValue())); };
                addAndMakeVisible (pitchSlider);
                gainLabel.setText (juce::String::fromUTF8 ("再生音量"),
                                   juce::dontSendNotification);
                addAndMakeVisible (gainLabel);
                gainSlider.setComponentID ("playerGain"); // v0.51 上下キー判定
                gainSlider.setRange (0.0, 1.5, 0.01);
                gainSlider.setValue (owner.playerGain.load(),
                                     juce::dontSendNotification);
                gainSlider.onValueChange = [this]
                { owner.playerGain.store ((float) gainSlider.getValue()); };
                addAndMakeVisible (gainSlider);
                setSize (360, 640); // v0.45 ドロワー幅に合わせる
                refresh();
                startTimer (250);
            }
            bool isInterestedInFileDrag (const juce::StringArray& files) override
            { return owner.isInterestedInFileDrag (files); }
            void filesDropped (const juce::StringArray& files, int, int) override
            { owner.filesDropped (files, 0, 0); refresh(); }
            void paint (juce::Graphics& g) override
            {
                ui::drawCard (g, getLocalBounds().toFloat().reduced (1.0f),
                              ui::panelHi, ui::panel, ui::accent.withAlpha (0.5f),
                              1.2f);
            }
            int getNumRows() override { return (int) owner.playlist.size(); }
            void paintListBoxItem (int row, juce::Graphics& g, int w, int h,
                                   bool selected) override
            {
                if (selected) { g.setColour (ui::accent.darker (0.6f)); g.fillAll(); }
                g.setColour (row == owner.playlistIndex ? ui::accent : ui::text);
                g.setFont (ui::fontBody());
                const auto name = row < (int) owner.playlist.size()
                    ? owner.playlist[(size_t) row].getFileName() : juce::String();
                g.drawText ((row == owner.playlistIndex
                                 ? juce::String ("> ") : juce::String ("  "))
                                + juce::String (row + 1) + ". " + name,
                            8, 0, w - 16, h, juce::Justification::centredLeft);
            }
            void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
            { owner.playerLoadIndex (row, true); refresh(); }
            // ===== 曲の複数選択・削除・並び替え(v0.50) =====
            std::vector<int> selectedRows() const
            {
                std::vector<int> rows;
                const auto sel = list.getSelectedRows();
                for (int i = 0; i < (int) owner.playlist.size(); ++i)
                    if (sel.contains (i)) rows.push_back (i);
                return rows;
            }
            void deleteRows (std::vector<int> rows)
            {
                std::sort (rows.begin(), rows.end());
                rows.erase (std::unique (rows.begin(), rows.end()), rows.end());
                rows.erase (std::remove_if (rows.begin(), rows.end(),
                    [this] (int r) { return r < 0 || r >= (int) owner.playlist.size(); }),
                    rows.end());
                if (rows.empty()) return;
                const int firstRemoved = rows.front();
                const bool wasCurrent =
                    std::find (rows.begin(), rows.end(), owner.playlistIndex)
                        != rows.end();
                // 残る曲の元の位置を覚え、再生中の曲の新しい位置を引く
                std::vector<juce::File> kept;
                int newIndex = -1;
                for (int i = 0; i < (int) owner.playlist.size(); ++i)
                {
                    if (std::find (rows.begin(), rows.end(), i) != rows.end())
                        continue;
                    if (i == owner.playlistIndex) newIndex = (int) kept.size();
                    kept.push_back (owner.playlist[(size_t) i]);
                }
                owner.playlist = std::move (kept);
                if (wasCurrent)
                {
                    owner.playerStop();
                    owner.playlistIndex = -1;
                    // 次の曲が読めない/無い時は消した曲を残さない(v0.39.1)
                    if (owner.playlist.empty()
                        || ! owner.playerLoadIndex (
                               juce::jmin (firstRemoved,
                                           (int) owner.playlist.size() - 1),
                               false))
                    {
                        owner.playlistIndex = -1;
                        owner.playerClearLoaded();
                    }
                }
                else
                    owner.playlistIndex = newIndex;
                refresh();
                if (! owner.playlist.empty())
                    list.selectRow (juce::jlimit (0,
                        (int) owner.playlist.size() - 1, firstRemoved));
                list.grabKeyboardFocus();
            }
            // confirm=trueはDeleteキー経由。はい/いいえ+「次回から
            // 表示しない」チェック付きポップアップを出す(v0.50)。
            // 削除ボタン経由は従来通り即削除。
            void requestDeleteSelected (bool confirm)
            {
                const auto rows = selectedRows();
                if (rows.empty() || deleteConfirmOpen) return;
                if (! confirm || owner.playlistDeleteConfirmSkip)
                { deleteRows (rows); return; }
                deleteConfirmOpen = true;
                juce::String message = juce::String::fromUTF8 ("選択した")
                    + juce::String ((int) rows.size())
                    + juce::String::fromUTF8 ("曲をプレイリストから削除しますか？\n");
                const int shown = juce::jmin (3, (int) rows.size());
                for (int i = 0; i < shown; ++i)
                    message += juce::String::fromUTF8 ("・") + owner.playlist[(size_t) rows[(size_t) i]]
                                           .getFileName() + "\n";
                if ((int) rows.size() > shown)
                    message += juce::String::fromUTF8 ("ほか")
                             + juce::String ((int) rows.size() - shown)
                             + juce::String::fromUTF8 ("曲\n");
                message += juce::String::fromUTF8 (
                    "（曲ファイル自体は消えません）");
                auto* alert = new juce::AlertWindow (
                    juce::String::fromUTF8 ("曲を削除"),
                    message, juce::AlertWindow::QuestionIcon);
                auto* skipToggle = new juce::ToggleButton (
                    juce::String::fromUTF8 ("次回から表示しない"));
                skipToggle->setSize (260, 34);
                alert->addCustomComponent (skipToggle);
                alert->addButton (juce::String::fromUTF8 ("はい"), 1);
                alert->addButton (juce::String::fromUTF8 ("いいえ"), 0);
                alert->enterModalState (true,
                    juce::ModalCallbackFunction::create (
                        [this, alert, skipToggle, rows] (int result)
                        {
                            const bool skip = skipToggle->getToggleState();
                            delete skipToggle;
                            delete alert;
                            deleteConfirmOpen = false;
                            if (skip && ! owner.playlistDeleteConfirmSkip)
                            {
                                owner.playlistDeleteConfirmSkip = true;
                                owner.saveAutosaveNow(); // 設定保存(v0.50)
                            }
                            if (result == 1) deleteRows (rows);
                            else list.grabKeyboardFocus();
                        }), false);
            }
            void reorderRows (const std::vector<int>& rows, int insertBefore)
            {
                if (rows.empty()) return;
                const int n = (int) owner.playlist.size();
                insertBefore = juce::jlimit (0, n, insertBefore);
                // 元の位置の並びを作り替えてから曲と再生位置を引く
                std::vector<int> order, moved;
                for (int i = 0; i < n; ++i)
                    if (std::find (rows.begin(), rows.end(), i) == rows.end())
                        order.push_back (i);
                for (int r : rows)
                    if (r >= 0 && r < n) moved.push_back (r);
                if (moved.empty()) return;
                int at = insertBefore;
                for (int r : moved) if (r < insertBefore) --at;
                at = juce::jlimit (0, (int) order.size(), at);
                order.insert (order.begin() + at, moved.begin(), moved.end());
                std::vector<juce::File> reordered;
                int newIndex = -1;
                for (int i = 0; i < n; ++i)
                {
                    if (order[(size_t) i] == owner.playlistIndex) newIndex = i;
                    reordered.push_back (owner.playlist[(size_t) order[(size_t) i]]);
                }
                owner.playlist = std::move (reordered);
                owner.playlistIndex = newIndex; // 再生中の曲はそのまま追随
                refresh();
                juce::SparseSet<int> sel;
                sel.addRange (juce::Range<int> (at, at + (int) moved.size()));
                list.setSelectedRows (sel, juce::dontSendNotification);
                list.scrollToEnsureRowIsOnscreen (at);
                list.grabKeyboardFocus();
            }
            // ドラッグ並び替え: 選択中の曲(複数可)を掴んで上下へ。
            // Ctrl/Shiftクリックは複数選択操作なのでドラッグにしない。
            void mouseDown (const juce::MouseEvent& e) override
            {
                dragRows.clear(); draggingRows = false;
                list.dragInsertRow = -1;
                if (! e.mods.isLeftButtonDown()
                    || e.mods.isCtrlDown() || e.mods.isShiftDown()
                    || e.mods.isCommandDown())
                    return;
                if (e.eventComponent != &list
                    && ! list.isParentOf (e.eventComponent))
                    return;
                const auto pos = list.getLocalPoint (e.eventComponent,
                                                     e.getPosition());
                if (pos.x >= list.getWidth() - 18) return; // スクロールバー操作
                const int row = list.getRowContainingPosition (pos.x, pos.y);
                list.grabKeyboardFocus(); // Deleteキーを効かせる
                if (row < 0 || row >= (int) owner.playlist.size()) return;
                const auto sel = selectedRows();
                dragRows = std::find (sel.begin(), sel.end(), row) != sel.end()
                    ? sel : std::vector<int> { row };
                dragStartPos = pos;
            }
            void mouseDrag (const juce::MouseEvent& e) override
            {
                if (dragRows.empty()) return;
                const auto pos = list.getLocalPoint (e.eventComponent,
                                                     e.getPosition());
                if (! draggingRows
                    && pos.getDistanceFrom (dragStartPos) < 6)
                    return; // クリック/ダブルクリックと区別する
                draggingRows = true;
                const int n = (int) owner.playlist.size();
                const int idx = list.getInsertionIndexForPosition (pos.x, pos.y);
                const int insert = juce::jlimit (0, n,
                    idx >= 0 ? idx : (pos.y < 0 ? 0 : n));
                list.dragInsertRow = insert;
                if (pos.y < 24 && insert > 0)
                    list.scrollToEnsureRowIsOnscreen (insert - 1);
                else if (pos.y > list.getHeight() - 24 && insert < n)
                    list.scrollToEnsureRowIsOnscreen (insert);
                list.repaint();
            }
            bool keyPressed (const juce::KeyPress& key) override
            {
                if (key == juce::KeyPress::deleteKey)
                { requestDeleteSelected (true); return true; }
                return juce::Component::keyPressed (key);
            }
            void mouseUp (const juce::MouseEvent&) override
            {
                if (draggingRows && list.dragInsertRow >= 0)
                    reorderRows (dragRows, list.dragInsertRow);
                dragRows.clear(); draggingRows = false;
                list.dragInsertRow = -1;
                list.repaint();
            }
            void refresh()
            {
                list.updateContent();
                list.repaint();
                titleLabel.setText (owner.playerLoadedName.isNotEmpty()
                                        ? owner.playerLoadedName
                                        : juce::String::fromUTF8 ("（曲が選ばれていません）"),
                                    juce::dontSendNotification);
                playButton.setKind (owner.playerPlaying.load()
                    ? PlayerIconButton::Kind::pause
                    : PlayerIconButton::Kind::play);
                // v0.45: アイコン+点灯で状態表示(表下プレイヤーと同方式)
                const int repMode = owner.playerRepeat.load();
                repeatButton.setKind (repMode == 1
                    ? PlayerIconButton::Kind::repeatOne
                    : PlayerIconButton::Kind::repeat);
                repeatButton.setColour (juce::TextButton::buttonColourId,
                    repMode != 0 ? ui::accent.darker (0.25f) : ui::button);
                repeatButton.setTooltip (juce::String::fromUTF8 (
                    repMode == 1 ? "リピート: 1曲" : repMode == 2
                        ? "リピート: 全曲" : "リピート: なし"));
                shuffleButton.setColour (juce::TextButton::buttonColourId,
                    owner.playerShuffle.load() ? ui::accent.darker (0.25f)
                                                : ui::button);
                shuffleButton.setTooltip (juce::String::fromUTF8 (
                    owner.playerShuffle.load() ? "シャッフル: ON"
                                                : "シャッフル: OFF"));
                const double a = owner.playerLoopA.load();
                const double b = owner.playerLoopB.load();
                aButton.setButtonText ("A"); // v0.46 小さく。時刻はツールチップ
                bButton.setButtonText ("B");
                aButton.setColour (juce::TextButton::buttonColourId,
                    a >= 0.0 ? ui::amber.darker (0.25f) : ui::button);
                bButton.setColour (juce::TextButton::buttonColourId,
                    b >= 0.0 ? ui::amber.darker (0.25f) : ui::button);
                aButton.setTooltip (juce::String::fromUTF8 ("A点（再押で解除）")
                    + (a >= 0.0 ? " " + MainComponent::playerTimeText (a)
                                : juce::String()));
                bButton.setTooltip (juce::String::fromUTF8 ("B点（再押で解除）")
                    + (b >= 0.0 ? " " + MainComponent::playerTimeText (b)
                                : juce::String()));
                statusLabel.setText (owner.playerStatus,
                                     juce::dontSendNotification);
            }
            void timerCallback() override
            {
                const double dur = owner.playerDurationSec();
                const double pos = owner.playerPositionSec();
                posLabel.setText (MainComponent::playerTimeText (pos) + " / "
                                      + MainComponent::playerTimeText (dur),
                                  juce::dontSendNotification);
                seekBar.setState (dur > 0.0 ? pos / dur : 0.0,
                    dur > 0.0 && owner.playerLoopA.load() >= 0.0
                        ? owner.playerLoopA.load() / dur : -1.0,
                    dur > 0.0 && owner.playerLoopB.load() >= 0.0
                        ? owner.playerLoopB.load() / dur : -1.0);
                if ((int) std::lround (pitchSlider.getValue())
                        != owner.playerPitch.load()
                    && ! pitchSlider.isMouseButtonDown())
                    pitchSlider.setValue (owner.playerPitch.load(),
                                          juce::dontSendNotification);
                if (std::abs (gainSlider.getValue()
                              - (double) owner.playerGain.load()) > 0.005
                    && ! gainSlider.isMouseButtonDown())
                    gainSlider.setValue (owner.playerGain.load(),
                                         juce::dontSendNotification);
                if (std::abs (speedSlider.getValue()
                              - (double) owner.playerSpeed.load()) > 0.005
                    && ! speedSlider.isMouseButtonDown())
                    speedSlider.setValue (owner.playerSpeed.load(),
                                          juce::dontSendNotification);
                refresh();
            }
            void resized() override
            {
                auto area = getLocalBounds().reduced (14);
                auto titleRow = area.removeFromTop (40);
                closeButton.setBounds (titleRow.removeFromRight (44).reduced (3));
                titleLabel.setBounds (titleRow);
                auto seekRow = area.removeFromTop (36);
                posLabel.setBounds (seekRow.removeFromRight (120));
                seekBar.setBounds (seekRow);
                // v0.45: アイコン中心のコンパクト配置。ボタン幅は固定で
                // 中央に寄せ、ドロワーを狭くしても崩れない
                auto transport = area.removeFromTop (52);
                transport = transport.withSizeKeepingCentre (juce::jmin (transport.getWidth(), 4 * 72), 52);
                prevButton.setBounds (transport.removeFromLeft (72).reduced (3));
                playButton.setBounds (transport.removeFromLeft (72).reduced (3));
                stopButton.setBounds (transport.removeFromLeft (72).reduced (3));
                nextButton.setBounds (transport.reduced (3));
                auto modes = area.removeFromTop (48);
                // v0.51: A/B解除を消し、上の再生系4ボタン(72x4=288)と
                // 同じ総幅で4つ均等に。A/Bも押しやすい大きさになる。
                modes = modes.withSizeKeepingCentre (
                    juce::jmin (modes.getWidth(), 4 * 72), 48);
                repeatButton.setBounds (modes.removeFromLeft (72).reduced (3));
                shuffleButton.setBounds (modes.removeFromLeft (72).reduced (3));
                aButton.setBounds (modes.removeFromLeft (72).reduced (3));
                bButton.setBounds (modes.reduced (3));
                auto sliders = area.removeFromTop (44);
                speedLabel.setBounds (sliders.removeFromLeft (56));
                speedSlider.setBounds (sliders);
                auto sliders2 = area.removeFromTop (44);
                pitchLabel.setBounds (sliders2.removeFromLeft (56));
                pitchSlider.setBounds (sliders2);
                auto sliders3 = area.removeFromTop (44);
                gainLabel.setBounds (sliders3.removeFromLeft (84));
                gainSlider.setBounds (sliders3);
                statusLabel.setBounds (area.removeFromTop (26));
                hintLabel.setBounds (area.removeFromBottom (64));
                auto edits = area.removeFromBottom (48);
                edits = edits.withSizeKeepingCentre (juce::jmin (edits.getWidth(), 3 * 96), 48);
                addButton.setBounds (edits.removeFromLeft (96).reduced (3));
                removeButton.setBounds (edits.removeFromLeft (96).reduced (3));
                clearButton.setBounds (edits.reduced (3));
                list.setBounds (area.reduced (0, 4));
            }
        };
        playlistPanel = std::make_unique<Content> (*this);
        addAndMakeVisible (playlistPanel.get());
        togglePlaylistDrawer (true);
    }

    // ===== スマホPAD操作(v0.37): 同一Wi-Fi内向けの簡易ページ。
    // ユーザーがメニューで開始した時だけ待ち受け、URLのトークンが
    // 合わない接続は全部拒否する。外部公開・ポート開放はしない。
    // URLはQRコード表示+コピーボタンで渡す(v0.38)。 =====
    struct RemoteButton { int index; juce::String name; bool on; bool momentary; };
    // mutedはレイヤー別[耳/配/VC](v0.64.6)。スマホPADのフェーダー
    // タブはPAD側で選んだレイヤー(PC側レイヤーとは独立)のM状態を
    // 表示する。PADにM操作ボタンは無い(表示のみ、従来通り)。
    struct RemoteChannel { juce::String name; float ear, stream, vc; bool muted[3]; };
    struct RemotePlayer
    {
        juce::String title; bool playing = false;
        double pos = 0.0, dur = 0.0, loopA = -1.0, loopB = -1.0;
        int repeat = 0; bool shuffle = false; float speed = 1.0f; int pitch = 0;
        int index = -1, count = 0;
    };
    void updateRemoteSnapshot()
    {
        std::vector<RemoteButton> snap;
        for (int i = 0; i < (int) quickButtons.size(); ++i)
        {
            const auto& def = quickButtons[(size_t) i];
            if (def.empty) continue;
            int total = 0, onCount = 0;
            quickCounts (def, total, onCount);
            snap.push_back ({ i, def.name, total > 0 && onCount == total,
                              quickIsMomentary (def) });
        }
        std::vector<RemoteChannel> chans;
        for (int c = 0; c < channelCount(); ++c)
        {
            auto& ch = channels[(size_t) c];
            RemoteChannel rc { ch.nameEditor.getText(), ch.talkbackGain.load(),
                               ch.streamGain.load(), ch.vcGain.load(),
                               { ch.busMutedAt (0), ch.busMutedAt (1),
                                 ch.busMutedAt (2) } };
            chans.push_back (rc);
        }
        RemotePlayer pl;
        pl.title = playerLoadedName;
        pl.playing = playerPlaying.load();
        pl.pos = playerPositionSec();
        pl.dur = playerDurationSec();
        pl.loopA = playerLoopA.load();
        pl.loopB = playerLoopB.load();
        pl.repeat = playerRepeat.load();
        pl.shuffle = playerShuffle.load();
        pl.speed = playerSpeed.load();
        pl.pitch = playerPitch.load();
        pl.index = playlistIndex;
        pl.count = (int) playlist.size();
        const juce::ScopedLock lock (remoteLock);
        remoteSnapshot = std::move (snap);
        remoteChannels = std::move (chans);
        remotePlayer = pl;
    }
    static juce::String jsonEscape (juce::String t)
    {
        return t.replace ("\\", "\\\\").replace ("\"", "\\\"")
                .replace ("\n", "\\n").replace ("\r", "")
                .replace ("\t", "\\t"); // タブ入り名前でJSONが壊れないように(v0.39.1)
    }
    juce::String remoteStateJson()
    {
        std::vector<RemoteButton> snap;
        std::vector<RemoteChannel> chans;
        RemotePlayer pl;
        { const juce::ScopedLock lock (remoteLock);
          snap = remoteSnapshot; chans = remoteChannels; pl = remotePlayer; }
        juce::String j = "{\"buttons\":[";
        for (size_t i = 0; i < snap.size(); ++i)
            j += (i ? "," : "") + juce::String ("{\"i\":") + juce::String (snap[i].index)
               + ",\"on\":" + (snap[i].on ? "1" : "0")
               + ",\"m\":" + (snap[i].momentary ? "1" : "0")
               + ",\"name\":\"" + jsonEscape (snap[i].name) + "\"}";
        j += "],\"channels\":[";
        for (size_t i = 0; i < chans.size(); ++i)
            j += (i ? "," : "") + juce::String ("{\"name\":\"")
               + jsonEscape (chans[i].name) + "\",\"ear\":"
               + juce::String (chans[i].ear, 3) + ",\"stream\":"
               + juce::String (chans[i].stream, 3) + ",\"vc\":"
               + juce::String (chans[i].vc, 3) + ",\"muted\":["
               + (chans[i].muted[0] ? "1" : "0") + ","
               + (chans[i].muted[1] ? "1" : "0") + ","
               + (chans[i].muted[2] ? "1" : "0") + "]}";
        j += "],\"player\":{\"title\":\"" + jsonEscape (pl.title)
           + "\",\"playing\":" + (pl.playing ? "1" : "0")
           + ",\"pos\":" + juce::String (pl.pos, 2)
           + ",\"dur\":" + juce::String (pl.dur, 2)
           + ",\"loopA\":" + juce::String (pl.loopA, 2)
           + ",\"loopB\":" + juce::String (pl.loopB, 2)
           + ",\"repeat\":" + juce::String (pl.repeat)
           + ",\"shuffle\":" + (pl.shuffle ? "1" : "0")
           + ",\"speed\":" + juce::String (pl.speed, 3)
           + ",\"pitch\":" + juce::String (pl.pitch)
           + ",\"index\":" + juce::String (pl.index)
           + ",\"count\":" + juce::String (pl.count) + "}}";
        return j;
    }
    // スマホのフェーダー操作(v0.39)。UIスレッドで本体スライダーと同期する
    void setRemoteFader (int c, int layer, float value)
    {
        if (c < 0 || c >= channelCount()) return;
        if (layer < 0 || layer > 2 || ! std::isfinite (value)) return; // 不正値で別レイヤーを触らない(v0.39.1)
        value = juce::jlimit (0.0f, 1.5f, value);
        auto& ch = channels[(size_t) c];
        if (layer == 0)
        {
            ch.talkbackGain.store (value);
            ch.talkbackSlider.setValue (value, juce::dontSendNotification);
        }
        else if (layer == 2)
        {
            ch.vcGain.store (value);
            ch.vcSlider.setValue (value, juce::dontSendNotification);
        }
        else
            ch.streamGain.store (value);
        if (faderLayer.load() == layer)
            ch.streamSlider.setValue (value, juce::dontSendNotification);
        repaint();
        updateRemoteSnapshot();
    }
    // スマホの再生操作(v0.39)。曲の追加はPC側のみ、操作はここから可
    void remotePlayerAction (const juce::String& action, double value)
    {
        if      (action == "play")    playerPlay();
        else if (action == "pause")   playerPause();
        else if (action == "toggle")  { if (playerPlaying.load()) playerPause(); else playerPlay(); }
        else if (action == "stop")    playerStop();
        else if (action == "next")    playerNext (true);
        else if (action == "prev")    playerPrev();
        else if (action == "repeat")  // 表/ドロワーと同順: オフ→全曲→1曲(v0.42.1)
            { const int r = playerRepeat.load();
              playerRepeat.store (r == 0 ? 2 : r == 2 ? 1 : 0); }
        else if (action == "shuffle") playerShuffle.store (! playerShuffle.load());
        else if (action == "setA")    playerToggleA();
        else if (action == "setB")    playerToggleB();
        else if (action == "clearAB") { playerLoopA.store (-1.0); playerLoopB.store (-1.0); }
        else if (action == "speed" && std::isfinite (value))
            playerSpeed.store (juce::jlimit (0.25f, 2.0f, (float) value));
        else if (action == "pitch" && std::isfinite (value))
            playerPitch.store (juce::jlimit (-12, 12, (int) std::lround (value)));
        else if (action == "seek" && std::isfinite (value))
            playerSeekSec (juce::jlimit (0.0, 1.0, value) * playerDurationSec());
        updateRemoteSnapshot();
    }
    static juce::String htmlEscape (juce::String t)
    {
        return t.replace ("&", "&amp;").replace ("<", "&lt;")
                .replace (">", "&gt;").replace ("\"", "&quot;");
    }
    juce::String remotePageHtml()
    {
        std::vector<RemoteButton> snap;
        std::vector<RemoteChannel> chans;
        { const juce::ScopedLock lock (remoteLock);
          snap = remoteSnapshot; chans = remoteChannels; }
        juce::String html =
            "<!doctype html><html lang=\"ja\"><head><meta charset=\"utf-8\">"
            "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
            "<title>TVVSM PAD</title><style>"
            "body{background:#0f1a2b;color:#e8f2ff;font-family:sans-serif;margin:12px}"
            ".tabs{display:flex;gap:8px;margin-bottom:12px}"
            ".tab{flex:1;min-height:56px;font-size:20px;border-radius:12px;"
            "border:2px solid #35507a;background:#1a2a42;color:#e8f2ff}"
            ".tab.on{background:#155e75;border-color:#22d3ee}"
            ".grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(140px,1fr));gap:12px}"
            "button{min-height:72px;font-size:19px;border-radius:14px;border:2px solid #35507a;"
            "background:#1a2a42;color:#e8f2ff;touch-action:none;"
            "-webkit-user-select:none;user-select:none;-webkit-touch-callout:none}"
            "button.on{background:#155e75;border-color:#22d3ee}"
            ".layers{display:flex;gap:8px;margin-bottom:12px}"
            ".layer{flex:1}"
            ".frow{background:#16263e;border:1px solid #2e4a6e;border-radius:12px;"
            "padding:10px 12px;margin-bottom:10px}"
            ".frow .nm{font-size:19px;margin-bottom:6px}"
            ".frow input[type=range]{width:100%;height:44px}"
            ".frow .val{float:right;color:#7dd3fc}"
            ".fnum{width:92px;font-size:19px;padding:6px;border-radius:8px;"
            "border:1px solid #35507a;background:#0f1a2b;color:#e8f2ff;"
            "float:right;margin-left:8px}"
            ".prow{display:flex;gap:8px;margin-bottom:10px}"
            ".prow button{flex:1}"
            "#ptitle{font-size:20px;margin:8px 0}"
            "#ppos{color:#a3b9d1;margin-bottom:8px}"
            "input[type=range]{width:100%;height:44px}"
            ".lbl{color:#a3b9d1;margin-top:10px}"
            "</style></head><body>"
            "<div class=\"tabs\">" +
            juce::String::fromUTF8 ("<button class=\"tab on\" data-tab=\"pad\">ボタン</button>") +
            juce::String::fromUTF8 ("<button class=\"tab\" data-tab=\"fader\">フェーダー</button>") +
            juce::String::fromUTF8 ("<button class=\"tab\" data-tab=\"player\">再生</button></div>") +
            "<section id=\"tab-pad\"><div class=\"grid\">";
        if (snap.empty())
            html += juce::String::fromUTF8 ("<p>クイックボタンがまだありません。</p>");
        for (auto& b : snap)
            html += "<button class=\"padbtn " + juce::String (b.on ? "on" : "")
                  + "\" data-i=\"" + juce::String (b.index)
                  + "\" data-m=\"" + juce::String (b.momentary ? 1 : 0) + "\">"
                  + htmlEscape (b.name) + "</button>";
        html += juce::String ("</div></section><section id=\"tab-fader\" hidden>"
            "<div class=\"layers\">") +
            "<button class=\"layer on\" data-layer=\"0\">"
                + htmlEscape (faderLayerNames[0]) + "</button>" +
            "<button class=\"layer\" data-layer=\"1\">"
                + htmlEscape (faderLayerNames[1]) + "</button>" +
            "<button class=\"layer\" data-layer=\"2\">"
                + htmlEscape (faderLayerNames[2]) + "</button></div>";
        if (chans.empty())
            html += juce::String::fromUTF8 ("<p>チャンネルがありません。</p>");
        for (size_t i = 0; i < chans.size(); ++i)
            html += "<div class=\"frow\"><div class=\"nm\"><span id=\"fn"
                  + juce::String ((int) i) + "\">"
                  + htmlEscape (chans[i].name) + "</span>"
                  + "<input type=\"number\" class=\"fnum\" id=\"fnum"
                  + juce::String ((int) i) + "\" data-c=\""
                  + juce::String ((int) i)
                  + "\" min=\"0\" max=\"1.5\" step=\"0.01\">"
                  + "<span class=\"val\" id=\"fv" + juce::String ((int) i)
                  + "\"></span></div>"
                  + "<input type=\"range\" class=\"fader\" data-c=\""
                  + juce::String ((int) i)
                  + "\" min=\"0\" max=\"1.5\" step=\"0.01\" value=\"0\"></div>";
        html += "</section><section id=\"tab-player\" hidden>" +
            juce::String::fromUTF8 ("<div id=\"ptitle\">（曲が選ばれていません）</div>") +
            "<div id=\"ppos\">0:00 / 0:00</div>"
            "<input type=\"range\" id=\"pseek\" min=\"0\" max=\"1000\" step=\"1\" value=\"0\">"
            "<div class=\"prow\">" +
            juce::String::fromUTF8 ("<button class=\"pbtn\" data-a=\"prev\">⏮ 前</button>") +
            juce::String::fromUTF8 ("<button class=\"pbtn\" data-a=\"toggle\" id=\"pplay\">▶ 再生</button>") +
            juce::String::fromUTF8 ("<button class=\"pbtn\" data-a=\"stop\">⏹ 停止</button>") +
            juce::String::fromUTF8 ("<button class=\"pbtn\" data-a=\"next\">⏭ 次</button></div>") +
            "<div class=\"prow\">" +
            juce::String::fromUTF8 ("<button class=\"pbtn\" data-a=\"repeat\" id=\"prepeat\">リピート: なし</button>") +
            juce::String::fromUTF8 ("<button class=\"pbtn\" data-a=\"shuffle\" id=\"pshuffle\">シャッフル: OFF</button></div>") +
            "<div class=\"prow\">" +
            // A/B解除はv0.51で削除(A/B再押で解除。旧ページの
            // clearAB送信はハンドラ側で受け続ける)
            juce::String::fromUTF8 ("<button class=\"pbtn\" data-a=\"setA\" id=\"pa\">A（再押で解除）</button>") +
            juce::String::fromUTF8 ("<button class=\"pbtn\" data-a=\"setB\" id=\"pb\">B（再押で解除）</button></div>") +
            juce::String::fromUTF8 ("<div class=\"lbl\">速度 <span id=\"pspeedv\">1.00x</span>（音程は変わりません）</div>") +
            "<input type=\"range\" id=\"pspeed\" min=\"0.25\" max=\"2\" step=\"0.05\" value=\"1\">" +
            juce::String::fromUTF8 ("<div class=\"lbl\">音程 <span id=\"ppitchv\">0</span></div>") +
            "<input type=\"range\" id=\"ppitch\" min=\"-12\" max=\"12\" step=\"1\" value=\"0\">" +
            juce::String::fromUTF8 ("<p style=\"color:#a3b9d1\">曲の追加はPC側のプレイリスト窓から。") +
            juce::String::fromUTF8 ("流すにはチャンネルのaudio typeを「音声ファイル（プレイリスト）」に。</p>") +
            "</section><script>"
            "const t=new URLSearchParams(location.search).get('token');"
            "const post=u=>fetch(u+'&token='+encodeURIComponent(t),{method:'POST',keepalive:true}).catch(()=>{});"
            // タブ切替(v0.39) +
            "const showTab=n=>{document.querySelectorAll('.tab').forEach(x=>"
            "x.classList.toggle('on',x.dataset.tab===n));"
            "['pad','fader','player'].forEach(m=>document.getElementById('tab-'+m).hidden=m!==n);"
            "try{sessionStorage.setItem('padtab',n)}catch(_){}};"
            "document.querySelectorAll('.tab').forEach(b=>b.onclick=()=>showTab(b.dataset.tab));"
            "try{const sv=sessionStorage.getItem('padtab');if(sv)showTab(sv)}catch(_){}"
            // クイックボタン(v0.38: 再読み込みせずその場で切り替え、アンラッチ生存信号) +
            "document.querySelectorAll('.padbtn').forEach(b=>{"
            "let timer=null,pid=null;"
            "const send=a=>post('/'+a+'?i='+b.dataset.i);"
            "const release=e=>{if(pid===null||(e&&e.pointerId!==undefined&&e.pointerId!==pid))return;"
            "pid=null;if(timer){clearInterval(timer);timer=null;"
            "b.classList.remove('on');send('up');}};"
            "b.addEventListener('pointerdown',e=>{e.preventDefault();"
            "if(pid!==null)return;pid=e.pointerId;"
            "try{b.setPointerCapture(e.pointerId)}catch(_){}"
            "if(b.dataset.m==='1'){b.classList.add('on');send('down');"
            "timer=setInterval(()=>send('down'),400);}"
            "else{b.classList.toggle('on');send('press');}});"
            "b.addEventListener('pointerup',release);"
            "b.addEventListener('pointercancel',release);"
            "b.addEventListener('lostpointercapture',release);"
            "b.addEventListener('contextmenu',e=>e.preventDefault());"
            "window.addEventListener('pagehide',()=>release(null));"
            "});"
            // フェーダー(v0.39): レイヤー切替で耳/配/VCの値を並べ替える
            "let layer=0,lastState=null;"
            "const faders=[...document.querySelectorAll('.fader')];"
            "const layerKey=['ear','stream','vc'];"
            // v0.39.1: 操作直後はポーリングで値を戻さない(hold)。
            // 送信値は入力時点のレイヤー/値で固定する(切替直後の混線防止)。
            "function showFaders(){if(!lastState)return;"
            "faders.forEach((f,i)=>{const ch=lastState.channels[i];if(!ch)return;"
            "const nm=document.getElementById('fn'+i);if(nm)nm.textContent=ch.name;"
            "if(!f.dataset.drag&&!(Number(f.dataset.hold||0)>Date.now()))"
            "f.value=ch[layerKey[layer]];"
            "document.getElementById('fv'+i).textContent=" +
            // PADで選んだレイヤーのM状態だけ出す(v0.64.6)
            juce::String::fromUTF8 ("(ch.muted[layer]?'(M中)':'');") +
            "const nb=document.getElementById('fnum'+i);"
            "if(nb&&document.activeElement!==nb)nb.value=Number(f.value).toFixed(2);});}"
            "const showLayer=n=>{layer=n;"
            "document.querySelectorAll('.layer').forEach(x=>"
            "x.classList.toggle('on',Number(x.dataset.layer)===n));"
            "try{sessionStorage.setItem('padlayer',String(n))}catch(_){}"
            "showFaders();};"
            "document.querySelectorAll('.layer').forEach(b=>b.onclick=()=>"
            "showLayer(Number(b.dataset.layer)));"
            "try{const sl=sessionStorage.getItem('padlayer');"
            "if(sl!==null)showLayer(Number(sl))}catch(_){}"
            "faders.forEach(f=>{let deb=null;"
            "f.addEventListener('pointerdown',()=>f.dataset.drag='1');"
            "const rel=()=>delete f.dataset.drag;"
            "f.addEventListener('pointerup',rel);"
            "f.addEventListener('pointercancel',rel);"
            "f.addEventListener('lostpointercapture',rel);"
            "f.addEventListener('input',()=>{const v=f.value,lay=layer;"
            "f.dataset.hold=String(Date.now()+1200);"
            "const nb=document.getElementById('fnum'+f.dataset.c);"
            "if(nb)nb.value=Number(v).toFixed(2);"
            "clearTimeout(deb);deb=setTimeout(()=>post('/fader?c='+f.dataset.c"
            "+'&layer='+lay+'&v='+v),60);});});"
            // 数値入力(v0.40): 打ち込んで確定でその値へ
            "document.querySelectorAll('.fnum').forEach(nb=>{"
            "nb.addEventListener('change',()=>{const f=faders[Number(nb.dataset.c)];"
            // 空欄で確定するとNumber('')=0で音量0になっていた(v0.40.1)
            "if(nb.value.trim()===''){if(f)nb.value=Number(f.value).toFixed(2);return;}"
            "let v=Number(nb.value);"
            "if(!isFinite(v))return;v=Math.max(0,Math.min(1.5,v));"
            "nb.value=v.toFixed(2);const lay=layer;"
            "if(f){f.value=v;f.dataset.hold=String(Date.now()+1200);}"
            "post('/fader?c='+nb.dataset.c+'&layer='+lay+'&v='+v);});});"
            // 再生操作(v0.39) +
            "document.querySelectorAll('.pbtn').forEach(b=>"
            "b.onclick=()=>post('/player?a='+b.dataset.a));"
            "const pseek=document.getElementById('pseek');"
            "pseek.addEventListener('pointerdown',()=>pseek.dataset.drag='1');"
            "const srel=()=>delete pseek.dataset.drag;"
            "pseek.addEventListener('pointerup',srel);"
            "pseek.addEventListener('pointercancel',srel);"
            "pseek.addEventListener('lostpointercapture',srel);"
            "pseek.addEventListener('change',()=>{const v=pseek.value/1000;"
            "pseek.dataset.hold=String(Date.now()+1200);"
            "post('/player?a=seek&v='+v)});"
            "const pspeed=document.getElementById('pspeed');"
            "pspeed.addEventListener('pointerdown',()=>pspeed.dataset.drag='1');"
            "const prel=()=>delete pspeed.dataset.drag;"
            "pspeed.addEventListener('pointerup',prel);"
            "pspeed.addEventListener('pointercancel',prel);"
            "pspeed.addEventListener('lostpointercapture',prel);"
            "const ppitch=document.getElementById('ppitch');"
            "ppitch.addEventListener('pointerdown',()=>ppitch.dataset.drag='1');"
            "const qrel=()=>delete ppitch.dataset.drag;"
            "ppitch.addEventListener('pointerup',qrel);"
            "ppitch.addEventListener('pointercancel',qrel);"
            "ppitch.addEventListener('lostpointercapture',qrel);"
            "ppitch.addEventListener('input',()=>{const v=ppitch.value;"
            "ppitch.dataset.hold=String(Date.now()+1200);" +
            juce::String::fromUTF8 ("document.getElementById('ppitchv').textContent=fmtPitch(v);") +
            "post('/player?a=pitch&v='+v)});"
            "let sdeb=null;"
            "pspeed.addEventListener('input',()=>{const v=pspeed.value;"
            "pspeed.dataset.hold=String(Date.now()+1200);"
            "document.getElementById('pspeedv').textContent=Number(v).toFixed(2)+'x';"
            "clearTimeout(sdeb);sdeb=setTimeout(()=>post('/player?a=speed&v='+v),80);});" +
            juce::String::fromUTF8 ("const fmtPitch=v=>{v=Math.round(v);return v>0?'#'+v:(v<0?'♭'+(-v):'0')};") +
            "const fmt=s=>{s=Math.max(0,Math.floor(s));"
            "return Math.floor(s/60)+':'+String(s%60).padStart(2,'0')};"
            "async function poll(){try{"
            "const r=await fetch('/state?token='+encodeURIComponent(t));"
            "if(!r.ok)return;const st=await r.json();lastState=st;"
            // ch増減で名前と操作先がずれるため作り直す(v0.39.1。タブ/レイヤーは保持) +
            "if(st.channels.length!==faders.length){location.reload();return;}"
            // 合成/入れ替え/削除で名前・並びが変わったら作り直す(v0.64.7)
            "const sig=st.buttons.map(x=>x.i+':'+x.m+':'+x.name).join('|');"
            "const dom=[...document.querySelectorAll('.padbtn')]"
            ".map(b=>b.dataset.i+':'+b.dataset.m+':'+b.textContent).join('|');"
            "if(sig!==dom){location.reload();return;}"
            "st.buttons.forEach(x=>{const b=document.querySelector('.padbtn[data-i=\"'+x.i+'\"]');"
            "if(b&&b.dataset.m!=='1')b.classList.toggle('on',!!x.on);});"
            "showFaders();"
            "const p=st.player;"
            "document.getElementById('ptitle').textContent=" +
            juce::String::fromUTF8 ("p.title||'（曲が選ばれていません）';") +
            "document.getElementById('ppos').textContent=fmt(p.pos)+' / '+fmt(p.dur)" +
            juce::String::fromUTF8 ("+(p.count?'  ('+(p.index+1)+'/'+p.count+'曲目)':'');") +
            juce::String::fromUTF8 ("document.getElementById('pplay').textContent=p.playing?'⏸ 一時停止':'▶ 再生';") +
            "document.getElementById('prepeat').textContent=" +
            juce::String::fromUTF8 ("'リピート: '+['なし','1曲','全曲'][p.repeat];") +
            "document.getElementById('pshuffle').textContent=" +
            juce::String::fromUTF8 ("'シャッフル: '+(p.shuffle?'ON':'OFF');") +
            "document.getElementById('pa').textContent='A'+(p.loopA>=0?' '+fmt(p.loopA):'');"
            "document.getElementById('pb').textContent='B'+(p.loopB>=0?' '+fmt(p.loopB):'');"
            "if(!pseek.dataset.drag&&!(Number(pseek.dataset.hold||0)>Date.now())"
            "&&p.dur>0)pseek.value=p.pos/p.dur*1000;"
            "if(!pspeed.dataset.drag&&!(Number(pspeed.dataset.hold||0)>Date.now()))"
            "{pspeed.value=p.speed;"
            "document.getElementById('pspeedv').textContent=Number(p.speed).toFixed(2)+'x';}"
            "if(!ppitch.dataset.drag&&!(Number(ppitch.dataset.hold||0)>Date.now()))"
            "{ppitch.value=p.pitch;" +
            juce::String::fromUTF8 ("document.getElementById('ppitchv').textContent=fmtPitch(p.pitch);}") +
            "}catch(_){}}"
            "poll();setInterval(poll,700);"
            "</script></body></html>";
        return html;
    }
    void remotePress (int index, const juce::String& action)
    {
        if (index < 0 || index >= (int) quickButtons.size()) return;
        const auto& def = quickButtons[(size_t) index];
        if (def.empty) return;
        if (action == "up")
        {
            remotePressedAtMs.erase (index);
            remotePressedIndices.erase (std::remove (remotePressedIndices.begin(),
                remotePressedIndices.end(), index), remotePressedIndices.end());
            // 本体マウス/キーで押している間はOFFにしない(v0.38.1)
            releaseQuickMomentary (index, 2);
            refreshQuick();
        }
        else if (action == "down" && quickIsMomentary (def))
        {
            const bool firstDown = std::find (remotePressedIndices.begin(),
                                              remotePressedIndices.end(), index)
                                   == remotePressedIndices.end();
            remotePressedAtMs[index] = juce::Time::getMillisecondCounter();
            setQuickTargets (def, true, true);
            if (firstDown) toggleQuickLatchTargets (def); // 生存信号の再送では反転させない
            if (std::find (remotePressedIndices.begin(), remotePressedIndices.end(), index)
                    == remotePressedIndices.end())
                remotePressedIndices.push_back (index);
            refreshQuick();
        }
        else
            pressQuickIndex (index);
    }
    // スマホPADのQR/URL窓(v0.38): カメラで読み取るか、URLをコピーして渡す
    void openRemotePadWindow (const juce::String& urlText)
    {
        struct Content : public juce::Component
        {
            MainComponent& owner;
            juce::String url;
            qr::Code code;
            juce::Label title, hint;
            juce::TextEditor urlEditor;
            juce::TextButton copyButton { juce::String::fromUTF8 ("URLをコピー") };
            juce::TextButton closeButton { juce::String::fromUTF8 ("閉じる") };
            Content (MainComponent& o, const juce::String& allUrls)
                : owner (o), url (o.remoteUrl)
            {
                if (url.isNotEmpty())
                    code = qr::encode (url.toStdString());
                title.setText (juce::String::fromUTF8 (
                    "スマホのカメラでQRコードを読み取ってください"),
                    juce::dontSendNotification);
                title.setFont (ui::fontHeading());
                title.setJustificationType (juce::Justification::centred);
                addAndMakeVisible (title);
                hint.setText (juce::String::fromUTF8 (
                    "同じWi-Fiにつないだスマホ／タブレットで開けます。"
                    "トークン付きURLなので、知る人だけが操作できます。\n"
                    "止める時はメニュー「設定」→「スマホPAD操作」をもう一度。"
                    "ルーターのポート開放はしないでください。"),
                    juce::dontSendNotification);
                hint.setFont (ui::fontSmall());
                hint.setJustificationType (juce::Justification::centred);
                addAndMakeVisible (hint);
                urlEditor.setMultiLine (true);
                urlEditor.setReadOnly (true);
                urlEditor.setFont (ui::fontBody()); // v0.40
                urlEditor.setText (allUrls, false);
                addAndMakeVisible (urlEditor);
                copyButton.setEnabled (url.isNotEmpty());
                copyButton.onClick = [this]
                {
                    juce::SystemClipboard::copyTextToClipboard (url);
                    copyButton.setButtonText (
                        juce::String::fromUTF8 ("コピーしました"));
                };
                addAndMakeVisible (copyButton);
                closeButton.onClick = [this]
                {
                    if (auto* w = findParentComponentOfClass<juce::DocumentWindow>())
                        w->setVisible (false);
                };
                addAndMakeVisible (closeButton);
                setSize (520, 640);
            }
            void resized() override
            {
                auto area = getLocalBounds().reduced (16);
                title.setBounds (area.removeFromTop (36));
                area.removeFromBottom (8);
                auto buttons = area.removeFromBottom (48);
                copyButton.setBounds (buttons.removeFromLeft (200));
                closeButton.setBounds (buttons.removeFromRight (140));
                area.removeFromBottom (8);
                hint.setBounds (area.removeFromBottom (64));
                area.removeFromBottom (8);
                urlEditor.setBounds (area.removeFromBottom (56));
                qrArea = area.reduced (8);
            }
            void paint (juce::Graphics& g) override
            {
                juce::ColourGradient grad (ui::bg, 0.0f, 0.0f,
                                           ui::bgDeep, 0.0f,
                                           (float) getHeight(), false);
                g.setGradientFill (grad);
                g.fillAll();
                if (code.size <= 0 || qrArea.isEmpty())
                {
                    g.setColour (ui::muted);
                    g.setFont (ui::fontBody());
                    g.drawText (juce::String::fromUTF8 (
                        "LANのIPが見つからないためQRを作れませんでした"),
                        qrArea, juce::Justification::centred);
                    return;
                }
                const int quiet = 4;
                const int cells = code.size + quiet * 2;
                const int cell = juce::jmax (1, juce::jmin (qrArea.getWidth(),
                                                            qrArea.getHeight()) / cells);
                const int side = cell * cells;
                auto box = juce::Rectangle<int> (side, side)
                               .withCentre (qrArea.getCentre());
                g.setColour (juce::Colours::white);
                g.fillRoundedRectangle (box.toFloat(), 8.0f);
                g.setColour (juce::Colours::black);
                for (int y = 0; y < code.size; ++y)
                    for (int x = 0; x < code.size; ++x)
                        if (code.dark[(size_t) y][(size_t) x])
                            g.fillRect (box.getX() + (x + quiet) * cell,
                                        box.getY() + (y + quiet) * cell,
                                        cell, cell);
            }
            juce::Rectangle<int> qrArea;
        };
        struct Window : public juce::DocumentWindow
        {
            Window (MainComponent& o, const juce::String& urls)
                : DocumentWindow (juce::String::fromUTF8 ("スマホPAD操作") + MainComponent::versionSuffix(),
                                  ui::bg, DocumentWindow::closeButton)
            {
                setUsingNativeTitleBar (true);
                setContentOwned (new Content (o, urls), true);
                setResizable (false, false);
                centreWithSize (getWidth(), getHeight());
                setVisible (true);
            }
            void closeButtonPressed() override { setVisible (false); }
        };
        remotePadWindow = std::make_unique<Window> (*this, urlText);
    }
    void startRemotePad()
    {
        if (remoteRunning.load()) return;
        auto& rng = juce::Random::getSystemRandom();
        remoteToken = juce::String::toHexString ((juce::int64) rng.nextInt64())
                    + juce::String::toHexString ((juce::int64) rng.nextInt64());
        remoteListener = std::make_unique<juce::StreamingSocket>();
        int port = 18765;
        while (port < 18775 && ! remoteListener->createListener (port)) ++port;
        if (port >= 18775)
        {
            remoteListener.reset();
            soloStatusLabel.setText (juce::String::fromUTF8 (
                "⚠ スマホPADを開始できませんでした（ポートが使えません）"),
                juce::dontSendNotification);
            return;
        }
        remotePort = port;
        remoteRunning.store (true);
        updateRemoteSnapshot();
        remoteThread = std::thread ([this] { remoteServerLoop(); });
        // 同一Wi-Fi内のプライベートIPだけを案内する。QR/コピーは先頭の
        // URLを使うので、家庭内LANらしい順(192.168 > 10 > 172.16-31)に
        // 並べる(v0.38.1。仮想アダプタのIPが先頭だとQRが繋がらない)。
        std::vector<std::pair<int, juce::String>> candidates;
        for (auto& ip : juce::IPAddress::getAllAddresses (false))
        {
            const auto t = ip.toString();
            juce::StringArray parts;
            parts.addTokens (t, ".", "");
            int priority = -1;
            if (t.startsWith ("192.168.")) priority = 0;
            else if (t.startsWith ("10.")) priority = 1;
            else if (parts.size() == 4 && parts[0] == "172"
                     && parts[1].getIntValue() >= 16
                     && parts[1].getIntValue() <= 31) priority = 2;
            if (priority >= 0)
                candidates.push_back ({ priority,
                    "http://" + t + ":" + juce::String (remotePort)
                    + "/?token=" + remoteToken });
        }
        std::stable_sort (candidates.begin(), candidates.end(),
                          [] (auto& a, auto& b) { return a.first < b.first; });
        juce::StringArray urls;
        for (auto& c : candidates) urls.add (c.second);
        const auto urlText = urls.isEmpty()
            ? juce::String::fromUTF8 ("（LANのIPが見つかりませんでした）")
            : urls.joinIntoString ("\n");
        remoteUrl = urls.isEmpty() ? juce::String() : urls[0];
        remoteUrlText = urlText; // QR窓の再表示用(v0.38.1)
        soloStatusLabel.setText (juce::String::fromUTF8 ("スマホPAD開始: ") + urlText,
                                 juce::dontSendNotification);
        openRemotePadWindow (urlText); // QR+URLコピー窓(v0.38)
    }
    void stopRemotePad()
    {
        if (! remoteRunning.exchange (false))
        {
            if (remoteThread.joinable()) remoteThread.join();
            return;
        }
        // accept待ちを起こすため自分へ1回つなぐ(閉じるだけだと
        // 待ちが解けない環境がある)
        {
            juce::StreamingSocket wake;
            wake.connect ("127.0.0.1", remotePort, 500);
            wake.close();
        }
        if (remoteListener != nullptr) remoteListener->close();
        if (remoteThread.joinable()) remoteThread.join();
        remoteListener.reset();
        // 押したままのアンラッチを残さない（本体側で押している分は残す）
        const auto wasPressed = remotePressedIndices;
        remotePressedIndices.clear();
        remotePressedAtMs.clear();
        for (int idx : wasPressed) releaseQuickMomentary (idx, 2);
        remoteUrl.clear(); remoteUrlText.clear();
        if (remotePadWindow != nullptr) remotePadWindow->setVisible (false);
    }
    void remoteServerLoop()
    {
        while (remoteRunning.load())
        {
            std::unique_ptr<juce::StreamingSocket> conn (
                remoteListener != nullptr ? remoteListener->waitForNextConnection()
                                          : nullptr);
            if (! remoteRunning.load()) break; // 停止時の起こし接続
            if (conn == nullptr)
            {
                juce::Thread::sleep (50);
                continue;
            }
            // ヘッダが分割到着しても取りこぼさないよう終端まで読む(v0.38)
            juce::String req;
            {
                char buf[4096] = {};
                for (int tries = 0; tries < 8 && ! req.contains ("\r\n\r\n"); ++tries)
                {
                    if (conn->waitUntilReady (true, 2000) <= 0) break;
                    const int got = conn->read (buf, (int) sizeof (buf) - 1, false);
                    if (got <= 0) break;
                    req += juce::String::fromUTF8 (buf, got);
                }
            }
            const auto firstLine = req.upToFirstOccurrenceOf ("\r\n", false, false);
            auto param = [&firstLine] (const juce::String& key)
            {
                const auto marker = key + "=";
                const int at = firstLine.indexOf (marker);
                if (at < 0) return juce::String();
                auto rest = firstLine.substring (at + marker.length());
                return rest.upToFirstOccurrenceOf ("&", false, false)
                           .upToFirstOccurrenceOf (" ", false, false);
            };
            juce::String body;
            int code = 200;
            if (param ("token") != remoteToken || remoteToken.isEmpty())
            { code = 403; body = "forbidden"; }
            else if (firstLine.startsWith ("GET /state"))
                body = remoteStateJson(); // スマホ表示の追随(v0.39)
            else if (firstLine.startsWith ("GET /?") || firstLine.startsWith ("GET / "))
                body = remotePageHtml();
            else if (firstLine.startsWith ("POST /fader"))
            {
                const int c = param ("c").getIntValue();
                const int layer = param ("layer").getIntValue();
                const float v = param ("v").getFloatValue();
                juce::MessageManager::callAsync ([this, c, layer, v]
                { if (remoteRunning.load()) setRemoteFader (c, layer, v); });
                body = "ok";
            }
            else if (firstLine.startsWith ("POST /player"))
            {
                const auto action = param ("a");
                const double v = param ("v").getDoubleValue();
                juce::MessageManager::callAsync ([this, action, v]
                { if (remoteRunning.load()) remotePlayerAction (action, v); });
                body = "ok";
            }
            else if (firstLine.startsWith ("POST /press")
                     || firstLine.startsWith ("POST /down")
                     || firstLine.startsWith ("POST /up"))
            {
                const int index = param ("i").getIntValue();
                const auto action = firstLine.contains ("/down") ? juce::String ("down")
                                  : firstLine.contains ("/up")   ? juce::String ("up")
                                                                 : juce::String ("press");
                juce::MessageManager::callAsync ([this, index, action]
                { if (remoteRunning.load()) remotePress (index, action); });
                body = "ok";
            }
            else { code = 404; body = "not found"; }
            const auto resp = "HTTP/1.1 " + juce::String (code)
                + (code == 200 ? " OK" : " NG")
                + "\r\nContent-Type: text/html; charset=utf-8"
                + "\r\nContent-Length: " + juce::String (body.getNumBytesAsUTF8())
                + "\r\nCache-Control: no-store"
                + "\r\nConnection: close\r\n\r\n" + body;
            conn->write (resp.toRawUTF8(), (int) resp.getNumBytesAsUTF8());
            conn->close();
        }
    }

    // ===== 設定ファイルの書き出し/読み込み(v0.37): 別PCへ持ち運び用。
    // 中身はプロファイルと同じXML(VST状態含む)。デバイス名も含むので、
    // 別PCに無いデバイスは未発見として扱われる。 =====
    void exportSettingsFile()
    {
        fileChooser = std::make_unique<juce::FileChooser> (
            juce::String::fromUTF8 ("設定を書き出す"),
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                .getChildFile ("TVVSM-settings.xml"),
            "*.xml");
        fileChooser->launchAsync (
            juce::FileBrowserComponent::saveMode
                | juce::FileBrowserComponent::canSelectFiles
                | juce::FileBrowserComponent::warnAboutOverwriting,
            [this] (const juce::FileChooser& fc)
            {
                const auto file = fc.getResult();
                if (file == juce::File()) return;
                const bool ok = writeStateToFile (file);
                soloStatusLabel.setText (juce::String::fromUTF8 (ok
                    ? "設定を書き出しました: " : "⚠ 設定の書き出しに失敗しました: ")
                    + file.getFullPathName(), juce::dontSendNotification);
            });
    }
    void importSettingsFile()
    {
        fileChooser = std::make_unique<juce::FileChooser> (
            juce::String::fromUTF8 ("設定ファイルを読み込む"),
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
            "*.xml");
        fileChooser->launchAsync (
            juce::FileBrowserComponent::openMode
                | juce::FileBrowserComponent::canSelectFiles,
            [this] (const juce::FileChooser& fc)
            {
                const auto file = fc.getResult();
                if (file == juce::File()) return;
                auto xml = juce::XmlDocument::parse (file);
                if (xml == nullptr || ! xml->hasTagName ("LatencyProbeState"))
                {
                    soloStatusLabel.setText (juce::String::fromUTF8 (
                        "⚠ このファイルは設定形式ではありません: ")
                        + file.getFileName(), juce::dontSendNotification);
                    return;
                }
                auto shared = std::shared_ptr<juce::XmlElement> (std::move (xml));
                auto* alert = new juce::AlertWindow (
                    juce::String::fromUTF8 ("設定ファイルの読み込み"),
                    juce::String::fromUTF8 ("今の設定をこのファイルの内容に置き換えます。\n")
                        + file.getFullPathName(),
                    juce::AlertWindow::QuestionIcon);
                alert->addButton (juce::String::fromUTF8 ("読み込む"), 1);
                alert->addButton (juce::String::fromUTF8 ("キャンセル"), 0);
                alert->enterModalState (true,
                    juce::ModalCallbackFunction::create (
                        [this, alert, shared, file] (int result)
                        {
                            delete alert;
                            if (result != 1) return;
                            const int failures = applyStateXml (*shared, true);
                            if (failures < 0)
                            {
                                soloStatusLabel.setText (juce::String::fromUTF8 (
                                    "⚠ 設定を読み込めませんでした"),
                                    juce::dontSendNotification);
                                return;
                            }
                            populateOutputDevices();
                            applyAllOutputBuses();
                            refreshQuick();
                            saveAutosaveNow();
                            soloStatusLabel.setText (
                                juce::String::fromUTF8 ("設定を読み込みました: ")
                                + file.getFileName()
                                + (failures > 0
                                       ? juce::String::fromUTF8 ("（復元できないVSTが")
                                             + juce::String (failures)
                                             + juce::String::fromUTF8 ("個）")
                                       : juce::String()),
                                juce::dontSendNotification);
                        }), false);
            });
    }

    // 標準FXスロット生成（初期値は追加時と復元時で共通。復元時は後から上書き）
    std::unique_ptr<PluginSlot> makeBuiltinSlot (SlotKind kind, const juce::String& name)
    {
        auto slot = std::make_unique<PluginSlot>();
            slot->kind = kind;
            slot->builtinName = name;
            for (auto& prm : slot->params) prm.store (0.0f);
            if (slot->kind == SlotKind::gate) slot->params[0].store (-50.0f);
            if (slot->kind == SlotKind::comp) { slot->params[0].store (-18.0f); slot->params[1].store (3.0f); }
            if (slot->kind == SlotKind::limiter) slot->params[0].store (-1.0f);
            if (slot->kind == SlotKind::noise) slot->params[0].store (60.0f);
            if (slot->kind == SlotKind::deesser) { slot->params[0].store (30.0f); slot->params[1].store (4500.0f); slot->params[2].store (3000.0f); slot->params[3].store (-48.0f); }
            if (slot->kind == SlotKind::reverb) { slot->params[0].store (25.0f); slot->params[1].store (70.0f); slot->params[3].store (100.0f); slot->params[4].store (40.0f); slot->params[5].store (100.0f); }
            if (slot->kind == SlotKind::delay) { slot->params[0].store (375.0f); slot->params[1].store (35.0f); slot->params[2].store (25.0f); slot->params[3].store (30.0f); slot->params[5].store (100.0f); slot->params[9].store (50.0f); }
            if (slot->kind == SlotKind::saturation) { slot->params[0].store (35.0f); slot->params[1].store (70.0f); slot->params[2].store (30.0f); }
            if (slot->kind == SlotKind::telephone) { slot->params[0].store (400.0f); slot->params[1].store (3400.0f); slot->params[2].store (20.0f); slot->params[3].store (100.0f); slot->params[4].store (2.0f); }
            if (slot->kind == SlotKind::expander) { slot->params[0].store (-38.0f); slot->params[1].store (3.0f); slot->params[2].store (18.0f); }
            if (slot->kind == SlotKind::beep)
            {   // 追加時はバイパス開始・アンラッチ初期値（押している間だけ鳴る）
                slot->params[0].store (1000.0f); slot->params[1].store (-12.0f);
                slot->setBypassed (true); slot->momentary.store (true); slot->smoothedGain = 0.0f;
            }
            if (slot->kind == SlotKind::pitch) { slot->params[0].store (-6.0f); slot->params[1].store (100.0f); slot->params[2].store (0.0f); }
            if (slot->kind == SlotKind::popguard) { slot->params[0].store (70.0f); }
            if (slot->kind == SlotKind::monoPhase) { slot->params[0].store (1.0f); slot->params[1].store (0.0f); slot->params[2].store (0.0f); }
            if (slot->kind == SlotKind::chorus) { slot->params[0].store (0.8f); slot->params[1].store (50.0f); slot->params[2].store (50.0f); }
            if (slot->kind == SlotKind::robot) { slot->params[0].store (80.0f); slot->params[1].store (100.0f); }
            if (slot->kind == SlotKind::tremolo) { slot->params[0].store (5.0f); slot->params[1].store (60.0f); }
            if (slot->kind == SlotKind::eq)
            {
                const float f[10] = { 80,62,125,250,500,1000,2000,4000,8000,16000 };
                for (int b = 0; b < 10; ++b)
                {
                    slot->params[(size_t) b * 3].store (f[b]);
                    slot->params[(size_t) b * 3 + 1].store (0.0f);
                    slot->params[(size_t) b * 3 + 2].store ((b == 0 || b == 9) ? 0.707f : 1.0f);
                }
                slot->params[30].store (0.0f); // 0=ローカット落とす 1=ピンポイント
                slot->params[31].store (0.0f); // ハイカット同上
                slot->params[32].store (1.0f); // 傾斜 0=12 1=24 2=48 dB/oct
            }
        return slot;
    }
    // VSTスロット生成。stateがあればプラグイン状態も復元を試みる
    std::unique_ptr<PluginSlot> makeVstSlot (const juce::PluginDescription& desc,
                                             const juce::MemoryBlock* state,
                                             juce::String& error)
    {
        const double sr = currentSampleRate > 0 ? currentSampleRate : 48000.0;
        const int block = currentBlockSize > 0 ? currentBlockSize : 512;
        auto instance = formatManager.createPluginInstance (desc, sr, block, error);
        if (instance == nullptr)
            return nullptr;
        // mono版プラグインで片側だけにならないよう、ステレオ入出力を要求する
        {
            auto layout = instance->getBusesLayout();
            if (! layout.inputBuses.isEmpty())
                layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
            if (! layout.outputBuses.isEmpty())
                layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
            instance->setBusesLayout (layout);
        }
        instance->setPlayConfigDetails (2, 2, sr, block);
        instance->prepareToPlay (sr, block);
        if (state != nullptr && state->getSize() > 0)
            instance->setStateInformation (state->getData(), (int) state->getSize());
        auto slot = std::make_unique<PluginSlot>();
        slot->plugin = std::move (instance);
        return slot;
    }

    void addSelected()
    {
        const int id = pluginBox.getSelectedId();
        if (id >= 10001 && id <= 10019)
        {
            auto slot = makeBuiltinSlot (builtinFxKinds[id - 10001],
                                         juce::String::fromUTF8 (builtinFxNames[id - 10001]));
            slot->id = nextSlotId++;
            {
                const juce::ScopedLock lock (chainLock);
                fxChain().push_back (std::move (slot));
            }
            chainList.updateContent();
            chainList.selectRow ((int) fxChain().size() - 1);
            statusLabel.setText ("[" + channels[(size_t) fxChannel].nameEditor.getText()
                                     + " / " + fxTargetName (fxBusTarget) + "] "
                                     + juce::String::fromUTF8 (builtinFxNames[id - 10001])
                                     + juce::String::fromUTF8 (" を追加（開くで調整）"),
                                 juce::dontSendNotification);
            return;
        }
        if (id <= 0 || id > descriptions.size())
            return;
        juce::String error;
        auto slot = makeVstSlot (descriptions[id - 1], nullptr, error);
        if (slot == nullptr)
        {
            statusLabel.setText (juce::String::fromUTF8 ("読み込み失敗: ") + error,
                                 juce::dontSendNotification);
            return;
        }
        const double sr = currentSampleRate > 0 ? currentSampleRate : 48000.0;
        const juce::String name = slot->plugin->getName();
        const int lat = slot->plugin->getLatencySamples();
        slot->id = nextSlotId++;
        {
            const juce::ScopedLock lock (chainLock);
            fxChain().push_back (std::move (slot));
        }
        chainList.updateContent();
        chainList.selectRow ((int) fxChain().size() - 1);
        statusLabel.setText ("[" + channels[(size_t) fxChannel].nameEditor.getText()
                                 + " / " + fxTargetName (fxBusTarget) + "] "
                                 + name + juce::String::fromUTF8 (" を追加 / 遅延 ")
                                 + juce::String (lat * 1000.0 / sr, 2) + "ms",
                             juce::dontSendNotification);
    }

    PluginSlot* selectedSlot()
    {
        const int row = chainList.getSelectedRow();
        if (row < 0 || row >= (int) fxChain().size())
            return nullptr;
        return fxChain()[(size_t) row].get();
    }

    // EQプリセット適用(v0.64.2): params[0..32]を一括で差し替える。
    // 係数は音声側がブロックごとに作り直すので次ブロックから効く。
    // 適用したらEQ自体もONにする(切替えたのに無効、を防ぐ)。
    bool applyEqPreset (PluginSlot& slot, int index)
    {
        if (slot.kind != SlotKind::eq || index < 0
            || index >= (int) slot.eqPresets.size())
            return false;
        for (int i = 0; i < 33; ++i)
            slot.params[(size_t) i].store (slot.eqPresets[(size_t) index].values[(size_t) i]);
        slot.eqPresetIndex = index;
        slot.setBypassed (false);
        // 連携コピーへ即時反映(v0.64.8。タイマー同期でも追随する)
        for (int id : linkedSlotIds (slot.id))
            if (id != slot.id)
                if (auto* other = slotById (id))
                {
                    for (int i = 0; i < 33; ++i)
                        other->params[(size_t) i].store (
                            slot.params[(size_t) i].load());
                    other->eqPresets = slot.eqPresets;
                    other->eqPresetIndex = index;
                    other->setBypassed (false);
                    if (other->eqEditorSync) other->eqEditorSync();
                }
        for (int id : linkedSlotIds (slot.id))
            if (auto* s2 = slotById (id)) captureLinkSnapshot (*s2);
        chainList.repaint();
        if (slot.eqEditorSync) slot.eqEditorSync(); // 開いているEQ窓を追随
        return true;
    }
    bool applyEqPresetByName (PluginSlot& slot, const juce::String& name)
    {
        for (int i = 0; i < (int) slot.eqPresets.size(); ++i)
            if (slot.eqPresets[(size_t) i].name == name)
                return applyEqPreset (slot, i);
        return false;
    }
    // EQ窓「表へ」: プリセット切替クイックボタンを作る(v0.64.2)。
    // 同じEQ+同じプリセットのボタンが既にあれば重複させない。
    void addEqPresetQuickButton (PluginSlot& slot, const juce::String& presetName)
    {
        bool exists = false;
        for (auto& preset : slot.eqPresets)
            if (preset.name == presetName) exists = true;
        if (! exists) return;
        const auto groupIds = linkedSlotIds (slot.id);
        for (auto& def : quickButtons)
            if (! def.empty
                && std::find (groupIds.begin(), groupIds.end(),
                              def.eqPresetSlotId) != groupIds.end()
                && def.eqPresetName == presetName)
            {
                soloStatusLabel.setText (juce::String::fromUTF8 ("EQプリセット「")
                                             + presetName
                                             + juce::String::fromUTF8 ("」のボタンは既に表にあります"),
                                         juce::dontSendNotification);
                return;
            }
        QuickButtonDef def;
        def.name = presetName + slotTargetSuffix (slot.id);
        def.targetIds = { slot.id };
        def.eqPresetSlotId = slot.id;
        def.eqPresetName = presetName;
        quickButtons.push_back (std::move (def));
        soloStatusLabel.setText (juce::String::fromUTF8 ("EQプリセット「") + presetName
                                     + juce::String::fromUTF8 ("」を表へ出しました（押すと切替。右クリックで編集・削除・ホットキー）"),
                                 juce::dontSendNotification);
        refreshQuick();
        saveAutosaveNow();
    }

    void openEditor()
    {
        auto* slot = selectedSlot();
        if (slot == nullptr) return;
        // 連携コピーのエディタを同時に開くと、同期で値が変わっても
        // 片方の表示が古いままになるため、他コピーの窓は閉じる(v0.64.8)
        for (int id : linkedSlotIds (slot->id))
            if (id != slot->id)
                if (auto* other = slotById (id))
                {
                    if (other->editor != nullptr) other->editor->setVisible (false);
                    if (other->builtinEditor != nullptr)
                        other->builtinEditor->setVisible (false);
                }
        // 既に窓がある時は作り直さず前に出す(v0.64.5監査)。作り直すと
        // 旧窓の破棄と新エディタ生成が重なり、プラグイン側エディタの
        // 二重所有で落ちることがある。閉じる操作は非表示化なので、
        // ここで再表示すれば位置・大きさもそのまま戻る。
        if (slot->editor != nullptr)
        {
            slot->editor->setVisible (true);
            slot->editor->toFront (true);
            return;
        }
        if (slot->builtinEditor != nullptr)
        {
            if (slot->builtinEditorSync) slot->builtinEditorSync();
            if (slot->eqEditorSync) slot->eqEditorSync();
            slot->builtinEditor->setVisible (true);
            slot->builtinEditor->toFront (true);
            return;
        }
        if (slot->kind == SlotKind::vst)
        {
            const int slotId = slot->id;
            slot->editor = std::make_unique<PluginEditorWindow> (
                *slot->plugin,
                [this, slotId] { return addQuickForSlot (slotId); });
            return;
        }

        if (slot->kind == SlotKind::eq)
        {
            struct EqContent : public juce::Component
            {
                MainComponent& owner;
                PluginSlot& slot;
                int selected = 4;
                juce::Slider freqSlider, gainSlider, qSlider;
                juce::Label freqLabel, gainLabel, qLabel, bandLabel;
                juce::ComboBox lcMode, hcMode, slopeBox;
                // EQプリセット(v0.64.2): ゲーム別に保存して切り替える
                juce::Label presetLabel, presetStatusLabel;
                juce::ComboBox presetBox;
                juce::TextEditor presetNameEditor;
                juce::TextButton presetSaveButton { juce::String::fromUTF8 ("保存") };
                juce::TextButton presetDeleteButton { juce::String::fromUTF8 ("削除") };
                juce::TextButton presetQuickButton { juce::String::fromUTF8 ("表へ（切替ボタン）") };
                juce::TextButton presetApplyButton { juce::String::fromUTF8 ("適用") };
                IconButton padButton { IconButton::Kind::gridPlus }; // 表/PADへ出す(v0.64.5)
                std::shared_ptr<bool> aliveFlag = std::make_shared<bool> (true);
                EqContent (MainComponent& o, PluginSlot& sl) : owner (o), slot (sl)
                {
                    // 外部(クイック等)で切り替わったら表示を合わせる。
                    // 窓が作り直されても古い窓を触らないよう生存フラグで守る。
                    std::weak_ptr<bool> weakAlive = aliveFlag;
                    slot.eqEditorSync = [this, weakAlive]
                    {
                        if (auto alive = weakAlive.lock(); alive != nullptr && *alive)
                            syncFromExternal();
                    };
                    auto setup = [this] (juce::Slider& sld, juce::Label& lb, const char* name,
                                         double lo, double hi, const char* suffix)
                    {
                        lb.setText (juce::String::fromUTF8 (name), juce::dontSendNotification);
                        addAndMakeVisible (lb);
                        sld.setRange (lo, hi, 0.01);
                        sld.setTextValueSuffix (suffix);
                        addAndMakeVisible (sld);
                    };
                    setup (freqSlider, freqLabel, "周波数", 20, 20000, " Hz");
                    freqSlider.setSkewFactorFromMidPoint (1000.0);
                    setup (gainSlider, gainLabel, "ゲイン", -15, 15, " dB");
                    setup (qSlider, qLabel, "Q", 0.3, 10, "");
                    qSlider.setSkewFactorFromMidPoint (1.0);
                    addAndMakeVisible (bandLabel);
                    freqSlider.onValueChange = [this] { setParam (0, (float) freqSlider.getValue()); };
                    gainSlider.onValueChange = [this] { setParam (1, (float) gainSlider.getValue()); };
                    qSlider.onValueChange = [this] { setParam (2, (float) qSlider.getValue()); };
                    lcMode.addItem (juce::String::fromUTF8 ("ローカット: 落とす"), 1);
                    lcMode.addItem (juce::String::fromUTF8 ("ローカット: ピンポイント"), 2);
                    hcMode.addItem (juce::String::fromUTF8 ("ハイカット: 落とす"), 1);
                    hcMode.addItem (juce::String::fromUTF8 ("ハイカット: ピンポイント"), 2);
                    slopeBox.addItem ("12 dB/oct", 1);
                    slopeBox.addItem ("24 dB/oct", 2);
                    slopeBox.addItem ("48 dB/oct", 3);
                    lcMode.setSelectedId (slot.params[30].load() < 0.5f ? 1 : 2, juce::dontSendNotification);
                    hcMode.setSelectedId (slot.params[31].load() < 0.5f ? 1 : 2, juce::dontSendNotification);
                    slopeBox.setSelectedId ((int) slot.params[32].load() + 1, juce::dontSendNotification);
                    lcMode.onChange = [this] { slot.params[30].store ((float) (lcMode.getSelectedId() - 1)); markManual(); repaint(); };
                    hcMode.onChange = [this] { slot.params[31].store ((float) (hcMode.getSelectedId() - 1)); markManual(); repaint(); };
                    slopeBox.onChange = [this] { slot.params[32].store ((float) (slopeBox.getSelectedId() - 1)); markManual(); repaint(); };
                    addAndMakeVisible (lcMode); addAndMakeVisible (hcMode); addAndMakeVisible (slopeBox);
                    // プリセット行(v0.64.2): 選ぶと即切替、名前を付けて保存、
                    // 「表へ」でクイックボタン(押すと切替)を作る。
                    presetLabel.setText (juce::String::fromUTF8 ("プリセット（ゲーム別）"),
                                         juce::dontSendNotification);
                    addAndMakeVisible (presetLabel);
                    presetBox.setTextWhenNothingSelected (
                        juce::String::fromUTF8 ("（未選択・手動調整中）"));
                    presetBox.onChange = [this]
                    {
                        const int idx = presetBox.getSelectedId() - 1;
                        if (idx >= 0 && owner.applyEqPreset (slot, idx))
                        {
                            presetNameEditor.setText (slot.eqPresets[(size_t) idx].name, false);
                            presetStatusLabel.setText (juce::String::fromUTF8 ("「")
                                                           + slot.eqPresets[(size_t) idx].name
                                                           + juce::String::fromUTF8 ("」に切り替えました"),
                                                       juce::dontSendNotification);
                            syncAllFromSlot();
                            owner.refreshQuick(); // 切替ボタンの点灯を追随
                            owner.saveAutosaveNow();
                        }
                    };
                    addAndMakeVisible (presetBox);
                    styleSingleLineEditor (presetNameEditor, ui::fontBody());
                    presetNameEditor.setTextToShowWhenEmpty (
                        juce::String::fromUTF8 ("名前（例: ゲーム名）"), ui::muted);
                    addAndMakeVisible (presetNameEditor);
                    presetSaveButton.setTooltip (juce::String::fromUTF8 (
                        "今のEQ設定をこの名前で保存します（同じ名前は上書き）"));
                    presetSaveButton.onClick = [this] { savePreset(); };
                    addAndMakeVisible (presetSaveButton);
                    presetDeleteButton.setTooltip (juce::String::fromUTF8 (
                        "選んでいるプリセットを削除します"));
                    presetDeleteButton.onClick = [this] { deletePreset(); };
                    addAndMakeVisible (presetDeleteButton);
                    presetQuickButton.setTooltip (juce::String::fromUTF8 (
                        "このプリセットへ切り替えるクイックボタンを表へ出します"
                        "（PAD・スマホ・ホットキーでも切替できます）"));
                    presetQuickButton.onClick = [this]
                    {
                        const int idx = presetBox.getSelectedId() - 1;
                        if (idx < 0 || idx >= (int) slot.eqPresets.size())
                        {
                            presetStatusLabel.setText (
                                juce::String::fromUTF8 ("先にプリセットを選ぶか保存してください"),
                                juce::dontSendNotification);
                            return;
                        }
                        owner.addEqPresetQuickButton (slot, slot.eqPresets[(size_t) idx].name);
                        presetStatusLabel.setText (juce::String::fromUTF8 ("「")
                                                       + slot.eqPresets[(size_t) idx].name
                                                       + juce::String::fromUTF8 ("」の切替ボタンを表へ出しました"),
                                                   juce::dontSendNotification);
                    };
                    addAndMakeVisible (presetQuickButton);
                    padButton.setButtonText (juce::String::fromUTF8 ("表/PADへ出す"));
                    padButton.setTooltip (juce::String::fromUTF8 ("このEQのON/OFFボタンを表のクイックボタンとPADへ出す（プリセット切替ボタンとは別です）"));
                    padButton.onClick = [this]
                    {
                        presetStatusLabel.setText (owner.addQuickForSlot (slot.id),
                                                   juce::dontSendNotification);
                    };
                    addAndMakeVisible (padButton);
                    presetApplyButton.setTooltip (juce::String::fromUTF8 (
                        "選んでいるプリセットを適用します"
                        "（EQがOFF中でもONにして適用）"));
                    presetApplyButton.onClick = [this]
                    {
                        const int idx = presetBox.getSelectedId() - 1;
                        if (idx < 0 || ! owner.applyEqPreset (slot, idx))
                        {
                            presetStatusLabel.setText (
                                juce::String::fromUTF8 ("先にプリセットを選んでください"),
                                juce::dontSendNotification);
                            return;
                        }
                        owner.refreshQuick();
                        owner.saveAutosaveNow();
                    };
                    addAndMakeVisible (presetApplyButton);
                    presetStatusLabel.setFont (ui::fontSmall());
                    addAndMakeVisible (presetStatusLabel);
                    refreshPresetBox();
                    if (slot.eqPresetIndex >= 0
                        && slot.eqPresetIndex < (int) slot.eqPresets.size())
                        presetNameEditor.setText (
                            slot.eqPresets[(size_t) slot.eqPresetIndex].name, false);
                    syncSliders();
                    setSize (720, 560);
                }
                float getParam (int off) const { return slot.params[(size_t) selected * 3 + off].load(); }
                void setParam (int off, float v)
                {
                    slot.params[(size_t) selected * 3 + off].store (v);
                    markManual();
                    repaint();
                }
                // 手で触ったら「プリセット適用中」ではなくなる(v0.64.2)。
                // 選択を外すので、同じプリセットを選び直せば元に戻せる。
                void markManual()
                {
                    if (slot.eqPresetIndex >= 0)
                    {
                        slot.eqPresetIndex = -1;
                        presetBox.setSelectedId (0, juce::dontSendNotification);
                        owner.refreshQuick();
                    }
                }
                ~EqContent() override { *aliveFlag = false; }
                void syncFromExternal() // クイック/ホットキー/スマホ切替の追随
                {
                    refreshPresetBox();
                    if (slot.eqPresetIndex >= 0
                        && slot.eqPresetIndex < (int) slot.eqPresets.size())
                    {
                        presetNameEditor.setText (
                            slot.eqPresets[(size_t) slot.eqPresetIndex].name, false);
                        presetStatusLabel.setText (juce::String::fromUTF8 ("「")
                                                       + slot.eqPresets[(size_t) slot.eqPresetIndex].name
                                                       + juce::String::fromUTF8 ("」に切り替えました"),
                                                   juce::dontSendNotification);
                    }
                    syncAllFromSlot();
                }
                void refreshPresetBox()
                {
                    presetBox.clear (juce::dontSendNotification);
                    for (int i = 0; i < (int) slot.eqPresets.size(); ++i)
                        presetBox.addItem (slot.eqPresets[(size_t) i].name, i + 1);
                    presetBox.setSelectedId (slot.eqPresetIndex + 1,
                                             juce::dontSendNotification);
                }
                void syncAllFromSlot() // プリセット適用後に全表示を合わせる
                {
                    lcMode.setSelectedId (slot.params[30].load() < 0.5f ? 1 : 2,
                                          juce::dontSendNotification);
                    hcMode.setSelectedId (slot.params[31].load() < 0.5f ? 1 : 2,
                                          juce::dontSendNotification);
                    slopeBox.setSelectedId ((int) slot.params[32].load() + 1,
                                            juce::dontSendNotification);
                    syncSliders();
                    repaint();
                }
                void savePreset()
                {
                    auto name = presetNameEditor.getText().trim();
                    if (name.isEmpty() && presetBox.getSelectedId() > 0
                        && presetBox.getSelectedId() <= (int) slot.eqPresets.size())
                        name = slot.eqPresets[(size_t) (presetBox.getSelectedId() - 1)].name;
                    if (name.isEmpty())
                    {
                        presetStatusLabel.setText (
                            juce::String::fromUTF8 ("名前を入れてください（例: ゲーム名）"),
                            juce::dontSendNotification);
                        return;
                    }
                    if (name.length() > 32) name = name.substring (0, 32);
                    int idx = -1;
                    for (int i = 0; i < (int) slot.eqPresets.size(); ++i)
                        if (slot.eqPresets[(size_t) i].name == name) idx = i;
                    if (idx < 0 && (int) slot.eqPresets.size() >= 32)
                    {
                        presetStatusLabel.setText (
                            juce::String::fromUTF8 ("プリセットは32件までです（不要なものを削除してください）"),
                            juce::dontSendNotification);
                        return;
                    }
                    PluginSlot::EqPreset preset;
                    preset.name = name;
                    for (int i = 0; i < 33; ++i)
                        preset.values[(size_t) i] = slot.params[(size_t) i].load();
                    if (idx >= 0) slot.eqPresets[(size_t) idx] = preset; // 同名は上書き
                    else { slot.eqPresets.push_back (preset); idx = (int) slot.eqPresets.size() - 1; }
                    slot.eqPresetIndex = idx;
                    presetNameEditor.setText (name, false);
                    refreshPresetBox();
                    presetStatusLabel.setText (juce::String::fromUTF8 ("「") + name
                                                   + juce::String::fromUTF8 (slot.bypassed.load()
                                                       ? "」を保存しました（EQはOFF中。「適用」でONにして使えます）"
                                                       : "」を保存しました"),
                                               juce::dontSendNotification);
                    owner.refreshQuick();
                    owner.saveAutosaveNow();
                }
                void deletePreset()
                {
                    int idx = presetBox.getSelectedId() - 1;
                    if (idx < 0) // 手動調整中は名前欄の名前で引く
                    {
                        auto name = presetNameEditor.getText().trim();
                        if (name.length() > 32) name = name.substring (0, 32);
                        for (int i = 0; i < (int) slot.eqPresets.size(); ++i)
                            if (slot.eqPresets[(size_t) i].name == name) idx = i;
                    }
                    if (idx < 0 || idx >= (int) slot.eqPresets.size())
                    {
                        presetStatusLabel.setText (
                            juce::String::fromUTF8 ("削除するプリセットを選んでください"),
                            juce::dontSendNotification);
                        return;
                    }
                    const auto name = slot.eqPresets[(size_t) idx].name;
                    slot.eqPresets.erase (slot.eqPresets.begin() + idx);
                    if (slot.eqPresetIndex == idx) slot.eqPresetIndex = -1;
                    else if (slot.eqPresetIndex > idx) --slot.eqPresetIndex;
                    refreshPresetBox();
                    presetStatusLabel.setText (juce::String::fromUTF8 ("「") + name
                                                   + juce::String::fromUTF8 ("」を削除しました（音はそのまま）"),
                                               juce::dontSendNotification);
                    owner.refreshQuick(); // 切替ボタンは「対象なし」表示になる
                    owner.saveAutosaveNow();
                }
                void syncSliders()
                {
                    freqSlider.setValue (getParam (0), juce::dontSendNotification);
                    gainSlider.setValue (getParam (1), juce::dontSendNotification);
                    qSlider.setValue (getParam (2), juce::dontSendNotification);
                    bandLabel.setText (juce::String::fromUTF8 ("ポイント ") + juce::String (selected + 1)
                                           + (selected == 0 ? juce::String::fromUTF8 ("（ローカット）")
                                              : selected == 9 ? juce::String::fromUTF8 ("（ハイカット）") : juce::String()),
                                       juce::dontSendNotification);
                }
                juce::Rectangle<float> plot() const
                { return getLocalBounds().toFloat().reduced (12).withTrimmedBottom (250).withTrimmedLeft (36); }
                float xForFreq (double f) const
                { auto pl = plot(); return pl.getX() + (float) (std::log10 (f / 20.0) / 3.0) * pl.getWidth(); }
                double freqForX (float x) const
                { auto pl = plot(); return 20.0 * std::pow (10.0, 3.0 * (x - pl.getX()) / pl.getWidth()); }
                float yForDb (double db) const
                { auto pl = plot(); return pl.getCentreY() - (float) (db / 18.0) * pl.getHeight() * 0.5f; }
                double dbForY (float y) const
                { auto pl = plot(); return (pl.getCentreY() - y) / (pl.getHeight() * 0.5f) * 18.0; }
                double responseDb (double f) const
                {
                    double total = 0.0;
                    for (int b = 0; b < 10; ++b)
                    {
                        const double bf = slot.params[(size_t) b * 3].load();
                        const double gain = slot.params[(size_t) b * 3 + 1].load();
                        const double q = juce::jmax (0.3f, slot.params[(size_t) b * 3 + 2].load());
                        const bool cut = (b == 0 && slot.params[30].load() < 0.5f)
                                      || (b == 9 && slot.params[31].load() < 0.5f);
                        if (cut)
                        {
                            const double slope = slot.params[32].load() < 0.5f ? 12.0
                                               : slot.params[32].load() < 1.5f ? 24.0 : 48.0;
                            const double oct = std::log2 (f / bf);
                            total += b == 0 ? juce::jmin (0.0, oct * slope) : juce::jmin (0.0, -oct * slope);
                        }
                        else
                        {
                            const double bw = std::log2 (f / bf) * q;
                            total += gain * std::exp (-bw * bw * 1.4);
                        }
                    }
                    return total;
                }
                void paint (juce::Graphics& g) override
                {
                    g.fillAll (ui::bgDeep);
                    auto pl = plot();
                    g.setFont (ui::fontCaption()); // v0.38
                    for (double db : { 15.0, 0.0, -15.0 })
                    {
                        g.setColour (db == 0 ? ui::muted : ui::border);
                        g.drawHorizontalLine ((int) yForDb (db), pl.getX(), pl.getRight());
                        g.setColour (ui::muted);
                        g.drawText (juce::String ((int) db), 0, (int) yForDb (db) - 7, 32, 14,
                                    juce::Justification::centredRight);
                    }
                    const struct { double f; const char* t; } fr[] = {
                        {20,"20"},{100,"100"},{1000,"1k"},{10000,"10k"},{20000,"20k"} };
                    for (auto& e : fr)
                        g.drawText (e.t, (int) xForFreq (e.f) - 20, (int) pl.getBottom() + 2, 40, 12,
                                    juce::Justification::centred);
                    juce::Path curve;
                    for (int x = 0; x <= (int) pl.getWidth(); x += 4)
                    {
                        const double f = freqForX (pl.getX() + x);
                        const float y = yForDb (juce::jlimit (-18.0, 18.0, responseDb (f)));
                        if (x == 0) curve.startNewSubPath (pl.getX() + x, y);
                        else curve.lineTo (pl.getX() + x, y);
                    }
                    g.setColour (ui::accent);
                    g.strokePath (curve, juce::PathStrokeType (2.5f));
                    for (int b = 0; b < 10; ++b)
                    {
                        const float x = xForFreq (slot.params[(size_t) b * 3].load());
                        const bool cut = (b == 0 && slot.params[30].load() < 0.5f)
                                      || (b == 9 && slot.params[31].load() < 0.5f);
                        const float y = cut ? yForDb (0) : yForDb (slot.params[(size_t) b * 3 + 1].load());
                        g.setColour (b == selected ? ui::yellow : juce::Colours::white);
                        g.fillEllipse (x - 8, y - 8, 16, 16);
                        g.setColour (juce::Colours::black);
                        g.drawText (juce::String (b + 1), (int) x - 8, (int) y - 7, 16, 14,
                                    juce::Justification::centred);
                    }
                }
                int bandAt (juce::Point<float> pos) const
                {
                    for (int b = 0; b < 10; ++b)
                    {
                        const float x = xForFreq (slot.params[(size_t) b * 3].load());
                        const bool cut = (b == 0 && slot.params[30].load() < 0.5f)
                                      || (b == 9 && slot.params[31].load() < 0.5f);
                        const float y = cut ? yForDb (0) : yForDb (slot.params[(size_t) b * 3 + 1].load());
                        if (pos.getDistanceFrom ({ x, y }) < 16.0f) return b;
                    }
                    return -1;
                }
                void mouseDown (const juce::MouseEvent& e) override
                {
                    const int b = bandAt (e.position);
                    if (b >= 0) { selected = b; syncSliders(); repaint(); }
                }
                void mouseDrag (const juce::MouseEvent& e) override
                {
                    slot.params[(size_t) selected * 3].store (
                        (float) juce::jlimit (20.0, 20000.0, freqForX (e.position.x)));
                    const bool cut = (selected == 0 && slot.params[30].load() < 0.5f)
                                  || (selected == 9 && slot.params[31].load() < 0.5f);
                    if (! cut)
                        slot.params[(size_t) selected * 3 + 1].store (
                            (float) juce::jlimit (-15.0, 15.0, dbForY (e.position.y)));
                    markManual();
                    syncSliders(); repaint();
                }
                void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
                {
                    const float q = juce::jlimit (0.3f, 10.0f,
                        getParam (2) * (w.deltaY > 0 ? 1.15f : 0.87f));
                    setParam (2, q); syncSliders();
                }
                void mouseDoubleClick (const juce::MouseEvent& e) override
                {
                    const int b = bandAt (e.position);
                    if (b >= 0)
                    {
                        selected = b;
                        slot.params[(size_t) b * 3 + 1].store (0.0f);
                        markManual();
                        syncSliders(); repaint();
                    }
                }
                void resized() override
                {
                    auto area = getLocalBounds().reduced (12);
                    area.removeFromTop ((int) plot().getHeight() + 24);
                    bandLabel.setBounds (area.removeFromTop (24));
                    auto row = [&area] (juce::Label& lb, juce::Slider& sld)
                    {
                        auto r = area.removeFromTop (28);
                        lb.setBounds (r.removeFromLeft (80)); sld.setBounds (r);
                    };
                    row (freqLabel, freqSlider); row (gainLabel, gainSlider); row (qLabel, qSlider);
                    auto r = area.removeFromTop (30);
                    lcMode.setBounds (r.removeFromLeft (210));
                    hcMode.setBounds (r.removeFromLeft (210));
                    slopeBox.setBounds (r.removeFromLeft (130));
                    // プリセット行(v0.64.2)
                    auto pr = area.removeFromTop (34);
                    presetLabel.setBounds (pr.removeFromLeft (170));
                    presetBox.setBounds (pr.removeFromLeft (220));
                    presetApplyButton.setBounds (pr.removeFromLeft (80));
                    presetQuickButton.setBounds (pr.removeFromLeft (170));
                    auto pr2 = area.removeFromTop (34);
                    presetNameEditor.setBounds (pr2.removeFromLeft (170));
                    presetSaveButton.setBounds (pr2.removeFromLeft (80));
                    presetDeleteButton.setBounds (pr2.removeFromLeft (80));
                    padButton.setBounds (pr2.removeFromLeft (160));
                    presetStatusLabel.setBounds (pr2);
                }
            };
            struct EqWin : public juce::DocumentWindow
            {
                EqWin (MainComponent& o, PluginSlot& sl)
                    : DocumentWindow (sl.displayName() + " v" + juce::JUCEApplication::getInstance()->getApplicationVersion(), ui::bg, DocumentWindow::closeButton)
                {
                    setUsingNativeTitleBar (true);
                    setContentOwned (new EqContent (o, sl), true);
                    centreWithSize (getWidth(), getHeight());
                    setVisible (true);
                }
                void closeButtonPressed() override { setVisible (false); }
            };
            slot->builtinEditor = std::make_unique<EqWin> (*this, *slot);
            return;
        }
        struct Content : public juce::Component
        {
            MainComponent& owner;
            PluginSlot& slot;
            IconButton padButton { IconButton::Kind::gridPlus }; // 表/PADへ出す(v0.64.5)
            juce::Label padStatusLabel;
            std::vector<std::unique_ptr<juce::Slider>> sliders;
            std::vector<std::unique_ptr<juce::Label>> labels;
            std::vector<int> sliderParams;
            int numCh = 2;
            Content (MainComponent& o, PluginSlot& sl, int nCh)
                : owner (o), slot (sl), numCh (nCh)
            {
                padButton.setButtonText (juce::String::fromUTF8 ("表/PADへ出す"));
                padButton.setTooltip (juce::String::fromUTF8 ("このFXのON/OFFボタンを表のクイックボタンとPADへ出す"));
                padButton.onClick = [this]
                {
                    padStatusLabel.setText (owner.addQuickForSlot (slot.id),
                                            juce::dontSendNotification);
                };
                addAndMakeVisible (padButton);
                addAndMakeVisible (padStatusLabel);
                slot.builtinEditorSync = [this] { syncSliders(); repaint(); };
                auto add = [this] (int idx, const char* name, double lo, double hi, const char* suffix, double interval = 0.1)
                {
                    auto lb = std::make_unique<juce::Label>();
                    lb->setText (juce::String::fromUTF8 (name), juce::dontSendNotification);
                    addAndMakeVisible (*lb); labels.push_back (std::move (lb));
                    auto sld = std::make_unique<juce::Slider>();
                    sld->setRange (lo, hi, interval);
                    sld->setValue (slot.params[(size_t) idx].load(), juce::dontSendNotification);
                    sld->setTextValueSuffix (suffix);
                    sld->onValueChange = [this, idx, s = sld.get()]
                    { slot.params[(size_t) idx].store ((float) s->getValue()); };
                    addAndMakeVisible (*sld); sliders.push_back (std::move (sld)); sliderParams.push_back (idx);
                };
                switch (slot.kind)
                {
                    case SlotKind::gain: add (0, "ゲイン", -24, 24, " dB"); break;
                    case SlotKind::gate: add (0, "閾値", -60, 0, " dB"); break;
                    case SlotKind::comp: add (0, "閾値", -40, 0, " dB"); add (1, "比率", 1, 10, " :1"); break;
                    case SlotKind::limiter: add (0, "上限", -12, 0, " dB"); break;
                    case SlotKind::noise: add (0, "強さ", 0, 100, " %"); break;
                    case SlotKind::deesser: add (0, "強さ", 0, 100, " %"); add (1, "ターゲット周波数", 3000, 7000, " Hz"); add (2, "保護周波数(下を落とさない)", 2000, 5000, " Hz"); add (3, "閾値(下げるほど反応)", -60, -10, " dB"); break;
                    case SlotKind::reverb:
                        add (0, "ミックス", 0, 100, " %"); add (1, "残響の長さ", 10, 92, " %");
                        add (3, "部屋の広さ", 30, 200, " %"); add (4, "高音の減衰", 0, 100, " %"); add (7, "Rate (反射の速さ)", 20, 300, " %");
                        add (5, "広がり", 0, 100, " %");
                        break;
                    case SlotKind::delay:
                        add (0, "時間", 10, 2000, " ms"); add (1, "フィードバック", 0, 85, " %");
                        add (2, "ミックス", 0, 100, " %"); add (3, "高音の減衰", 0, 100, " %");
                        add (4, "ピンポン (0/1)", 0, 1, ""); add (5, "広がり", 0, 100, " %");
                        add (7, "BPM (TAPで計測)", 40, 240, "");
                        add (9, "種類の強度", 0, 100, " %"); break;
                    case SlotKind::saturation:
                        add (0, "強さ", 0, 100, " %"); add (1, "ミックス", 0, 100, " %");
                        add (2, "丸さ", 0, 100, " %"); break;
                    case SlotKind::telephone:
                        add (0, "低い側カット", 100, 1000, " Hz"); add (1, "高い側カット", 1000, 8000, " Hz");
                        add (2, "ざらつき", 0, 100, " %"); add (3, "ミックス", 0, 100, " %");
                        add (4, "出力", -12, 18, " dB"); break;
                    case SlotKind::expander:
                        add (0, "閾値", -60, 0, " dB"); add (1, "比率", 1, 6, " :1");
                        add (2, "下げ幅の上限", 0, 24, " dB"); break;
                    case SlotKind::beep:
                        add (0, "周波数", 200, 3000, " Hz"); add (1, "音量", -40, 0, " dB"); break;
                    case SlotKind::pitch:
                        add (0, "半音", -12, 12, "", 1.0); add (1, "ミックス", 0, 100, " %");
                        add (2, "フォルマント", -12, 12, "", 1.0); break;
                    case SlotKind::popguard:
                        add (0, "強さ", 0, 100, " %"); break;
                    case SlotKind::chorus:
                        add (0, "速さ", 0.05, 5, " Hz"); add (1, "深さ", 0, 100, " %");
                        add (2, "ミックス", 0, 100, " %"); break;
                    case SlotKind::robot:
                        add (0, "周波数", 10, 1000, " Hz"); add (1, "ミックス", 0, 100, " %"); break;
                    case SlotKind::tremolo:
                        add (0, "速さ", 0.1, 15, " Hz"); add (1, "深さ", 0, 100, " %"); break;
                    case SlotKind::monoPhase:
                        add (0, "モノ化 (0/1)", 0, 1, "", 1.0);
                        add (1, "左右入替 (0/1)", 0, 1, "", 1.0);
                        add (2, "右ch位相反転 (0/1)", 0, 1, "", 1.0); break;
                    case SlotKind::eq:
                    {
                        add (0, "ローカット", 20, 300, " Hz");
                        const char* n[8] = { "62","125","250","500","1k","2k","4k","8k" };
                        for (int i = 0; i < 8; ++i) add (i + 1, n[i], -15, 15, " dB");
                        add (9, "ハイカット", 4000, 20000, " Hz");
                        break;
                    }
                    default: break;
                }
                if (slot.kind == SlotKind::delay)
                {
                    tapButton.setButtonText ("TAP");
                    tapButton.onClick = [this]
                    {
                        const double now = juce::Time::getMillisecondCounterHiRes();
                        if (lastTap > 0 && now - lastTap < 2000.0)
                        {
                            const float bpm = (float) (60000.0 / (now - lastTap));
                            slot.params[7].store (juce::jlimit (40.0f, 240.0f, bpm));
                            applyDivision();
                        }
                        lastTap = now;
                    };
                    addAndMakeVisible (tapButton);
                    divisionBox.addItem (juce::String::fromUTF8 ("4分"), 1);
                    divisionBox.addItem (juce::String::fromUTF8 ("付点8分"), 2);
                    divisionBox.addItem (juce::String::fromUTF8 ("8分"), 3);
                    divisionBox.addItem (juce::String::fromUTF8 ("16分"), 4);
                    divisionBox.setSelectedId (1, juce::dontSendNotification);
                    divisionBox.onChange = [this] { applyDivision(); };
                    addAndMakeVisible (divisionBox);
                }
                if (slot.kind == SlotKind::reverb)
                {
                    typeBox.addItem (juce::String::fromUTF8 ("ルーム"), 2);
                    typeBox.addItem (juce::String::fromUTF8 ("プレート"), 1);
                    typeBox.addItem (juce::String::fromUTF8 ("ホール"), 3);
                    typeBox.addItem (juce::String::fromUTF8 ("スプリング"), 4);
                    typeBox.setSelectedId ((int) slot.params[6].load() + 1, juce::dontSendNotification);
                    typeBox.onChange = [this] { slot.params[6].store ((float) (typeBox.getSelectedId() - 1)); };
                    addAndMakeVisible (typeBox);
                }
                if (slot.kind == SlotKind::delay)
                {
                    typeBox.addItem (juce::String::fromUTF8 ("デジタル"), 1);
                    typeBox.addItem (juce::String::fromUTF8 ("アナログ感"), 2);
                    typeBox.addItem (juce::String::fromUTF8 ("モジュレーション"), 3);
                    typeBox.setSelectedId ((int) slot.params[8].load() + 1, juce::dontSendNotification);
                    typeBox.onChange = [this] { slot.params[8].store ((float) (typeBox.getSelectedId() - 1)); };
                    addAndMakeVisible (typeBox);
                }
                if (slot.kind == SlotKind::beep)
                {
                    // ミュート対象(v0.28): 複数デバイスを混ぜている人向けに
                    // 両chまとめて消せる。params[2]に保存される。
                    // バス専用BEEP(v0.64.5)はそのバスで鳴るだけで相手を
                    // 消さないため、対象欄は出さず注記だけにする。
                    int locCh = 0, locTarget = 0;
                    const bool busBeep = owner.slotLocation (slot.id, locCh, locTarget)
                                         && locTarget > 0;
                    beepTargetLabel.setText (busBeep
                        ? juce::String::fromUTF8 ("バス専用BEEP: このバスでだけ鳴ります（相手ミュートなし）")
                        : juce::String::fromUTF8 ("ミュート対象"),
                        juce::dontSendNotification);
                    beepBusOnly = busBeep;
                    addAndMakeVisible (beepTargetLabel);
                    beepTargetBox.addItem (juce::String::fromUTF8 ("自分のchだけ"), 1);
                    beepTargetBox.addItem (juce::String::fromUTF8 ("全ch（まとめてMUTE）"), 2);
                    for (int t = 0; t < numCh; ++t)
                        beepTargetBox.addItem ("ch" + juce::String (t + 1)
                                                   + juce::String::fromUTF8 ("だけ"), t + 3);
                    beepTargetBox.setSelectedId (juce::jlimit (0, 1 + numCh,
                        (int) std::round (slot.params[2].load())) + 1,
                        juce::dontSendNotification);
                    beepTargetBox.onChange = [this]
                    { slot.params[2].store ((float) (beepTargetBox.getSelectedId() - 1)); };
                    addAndMakeVisible (beepTargetBox);
                    beepTargetBox.setVisible (! busBeep); // addAndMakeVisibleの後で隠す
                }
                if (slot.kind == SlotKind::beep || slot.kind == SlotKind::pitch
                    || slot.kind == SlotKind::telephone || slot.kind == SlotKind::robot)
                {
                    // ラッチ/アンラッチ切替（Mボタンの効き方）
                    typeBox.addItem (juce::String::fromUTF8 ("ラッチ: クリックでON/OFF"), 1);
                    typeBox.addItem (juce::String::fromUTF8 ("アンラッチ: 押している間だけON"), 2);
                    typeBox.setSelectedId (slot.momentary.load() ? 2 : 1, juce::dontSendNotification);
                    typeBox.onChange = [this]
                    {
                        const bool mom = typeBox.getSelectedId() == 2;
                        slot.momentary.store (mom);
                        if (mom) slot.setBypassed (true); // アンラッチ化したら一旦OFFに戻す
                    };
                    addAndMakeVisible (typeBox);
                }
                if (slot.kind == SlotKind::reverb || slot.kind == SlotKind::delay)
                {
                    simpleButton.setButtonText (juce::String::fromUTF8 ("簡易プリセット: 歌・配信向け"));
                    simpleButton.onClick = [this]
                    {
                        if (slot.kind == SlotKind::reverb)
                        { slot.params[0].store (22); slot.params[1].store (65); slot.params[3].store (100);
                          slot.params[4].store (45); slot.params[5].store (100); slot.params[6].store (1); }
                        else
                        { slot.params[0].store (375); slot.params[1].store (30); slot.params[2].store (22);
                          slot.params[3].store (40); slot.params[4].store (1); slot.params[5].store (100); slot.params[9].store (50); }
                        syncSliders();
                    };
                    addAndMakeVisible (simpleButton);
                }
                setSize (520, 164 + (int) sliders.size() * 34
                              + (slot.kind == SlotKind::beep ? 36 : 0));
            }
            void syncSliders()
            {
                for (size_t i = 0; i < sliders.size() && i < sliderParams.size(); ++i)
                    sliders[i]->setValue (slot.params[(size_t) sliderParams[i]].load(), juce::dontSendNotification);
                if (slot.kind == SlotKind::reverb) typeBox.setSelectedId ((int) slot.params[6].load() + 1, juce::dontSendNotification);
                if (slot.kind == SlotKind::delay) typeBox.setSelectedId ((int) slot.params[8].load() + 1, juce::dontSendNotification);
                if (slot.kind == SlotKind::beep || slot.kind == SlotKind::pitch
                    || slot.kind == SlotKind::telephone || slot.kind == SlotKind::robot)
                    typeBox.setSelectedId (slot.momentary.load() ? 2 : 1,
                                           juce::dontSendNotification);
                if (slot.kind == SlotKind::beep)
                    beepTargetBox.setSelectedId (
                        juce::jlimit (0, 1 + numCh,
                                      (int) std::round (slot.params[2].load())) + 1,
                        juce::dontSendNotification);
            }
            void applyDivision()
            {
                const float bpm = slot.params[7].load() > 0 ? slot.params[7].load() : 120.0f;
                const float beat = 60000.0f / bpm;
                const float mult[5] = { 1, 1.0f, 0.75f, 0.5f, 0.25f };
                const int id = juce::jlimit (1, 4, divisionBox.getSelectedId());
                slot.params[0].store (beat * mult[id]);
                syncSliders();
            }
            juce::TextButton tapButton, simpleButton;
            juce::ComboBox divisionBox, typeBox, beepTargetBox;
            juce::Label beepTargetLabel;
            bool beepBusOnly = false; // バス専用BEEP注記の幅用(v0.64.5)
            double lastTap = 0;
            void resized() override
            {
                auto area = getLocalBounds().reduced (12);
                for (size_t i = 0; i < sliders.size(); ++i)
                {
                    auto r = area.removeFromTop (32);
                    labels[i]->setBounds (r.removeFromLeft (190));
                    sliders[i]->setBounds (r);
                }
                auto r = area.removeFromTop (36);
                if (slot.kind == SlotKind::delay)
                {
                    tapButton.setBounds (r.removeFromLeft (100));
                    divisionBox.setBounds (r.removeFromLeft (140));
                }
                typeBox.setBounds (r.removeFromLeft (320));
                if (slot.kind == SlotKind::beep)
                {
                    auto r2 = area.removeFromTop (36);
                    beepTargetLabel.setBounds (r2.removeFromLeft (beepBusOnly ? 480 : 110));
                    beepTargetBox.setBounds (r2.removeFromLeft (280));
                }
                simpleButton.setBounds (area.removeFromTop (36));
                auto padRow = area.removeFromTop (40);
                padButton.setBounds (padRow.removeFromLeft (160));
                padStatusLabel.setBounds (padRow);
            }
        };
        struct Win : public juce::DocumentWindow
        {
            Win (MainComponent& o, PluginSlot& sl, int nCh)
                : DocumentWindow (sl.displayName() + " v" + juce::JUCEApplication::getInstance()->getApplicationVersion(), ui::bg, DocumentWindow::closeButton)
            {
                setUsingNativeTitleBar (true);
                setContentOwned (new Content (o, sl, nCh), true);
                centreWithSize (getWidth(), getHeight());
                setVisible (true);
            }
            void closeButtonPressed() override { setVisible (false); }
        };
        slot->builtinEditor = std::make_unique<Win> (*this, *slot, channelCount());
    }

    void toggleBypass()
    {
        if (auto* slot = selectedSlot(); slot != nullptr && ! slot->momentary.load())
        {
            setLinkedBypassed (slot->id, ! slot->bypassed.load());
            chainList.repaint();
        }
    }

    void moveSelected (int delta)
    {
        const int row = chainList.getSelectedRow();
        const int target = row + delta;
        if (row < 0 || target < 0 || target >= (int) fxChain().size())
            return;
        {
            const juce::ScopedLock lock (chainLock);
            std::swap (fxChain()[(size_t) row], fxChain()[(size_t) target]);
        }
        chainList.updateContent();
        chainList.selectRow (target);
    }

    void removeSelected()
    {
        const int row = chainList.getSelectedRow();
        if (row < 0 || row >= (int) fxChain().size())
            return;
        // 行き先パターン連携FXは全部のコピーを消す(v0.64.8)。
        // 1つの行き先だけ外したい時は「かける先」チェックを外す。
        const auto removedIds = linkedSlotIds (fxChain()[(size_t) row]->id);
        const juce::String removedName = fxChain()[(size_t) row]->displayName();
        std::vector<std::unique_ptr<PluginSlot>> removed;
        {
            const juce::ScopedLock lock (chainLock);
            auto& ch = channels[(size_t) fxChannel];
            for (int target = 0; target < 4; ++target)
            {
                auto& chain = chainOf (ch, target);
                for (int i = (int) chain.size() - 1; i >= 0; --i)
                    if (std::find (removedIds.begin(), removedIds.end(),
                                   chain[(size_t) i]->id) != removedIds.end())
                    {
                        removed.push_back (std::move (chain[(size_t) i]));
                        chain.erase (chain.begin() + i);
                    }
            }
        }
        for (auto& def : quickButtons) // 消えたFXはクイックボタンの対象から外す
        {
            for (int removedId : removedIds)
                def.targetIds.erase (std::remove (def.targetIds.begin(),
                                                  def.targetIds.end(), removedId),
                                     def.targetIds.end());
            if (std::find (removedIds.begin(), removedIds.end(),
                           def.eqPresetSlotId) != removedIds.end())
            { def.eqPresetSlotId = 0; def.eqPresetName.clear(); }
        }
        if (removedIds.size() > 1)
            statusLabel.setText (removedName + juce::String::fromUTF8 (
                " を全ての行き先から削除しました"),
                juce::dontSendNotification);
        chainList.updateContent();
        chainList.deselectAllRows();
        refreshFxDestToggles();
        refreshQuick();
    }

    void openFxWindow (int c)
    {
        selectChannel (c);
        if (fxWindow != nullptr) // 開いているFX+窓は対象チャンネルを切り替えて前に出す
        {
            fxWindow->setName (juce::String::fromUTF8 ("FX+ ")
                               + channels[(size_t) c].nameEditor.getText()
                               + versionSuffix());
            // モニターFXタブへ移っていた部品を窓へ戻す(v0.52)
            if (auto* content = fxWindow->getContentComponent();
                content != nullptr && chainList.getParentComponent() != content)
            {
                for (auto* comp : std::initializer_list<juce::Component*> {
                        &scanButton, &categoryBox, &pluginBox, &addButton,
                        &editorButton, &bypassButton, &upButton, &downButton,
                        &removeButton, &statusLabel, &quickAddButton,
                        &templateButton, &fxBusLabel, &fxBusBox, &fxDestLabel,
                        &fxDestToggles[0], &fxDestToggles[1], &fxDestToggles[2],
                        &earFxStatusLabel, &earFxFixButton,
                        &chainList, &spectrum })
                    content->addAndMakeVisible (comp);
                content->resized();
            }
            chainList.updateContent();
            fxWindow->setVisible (true);
            fxWindow->toFront (true);
            repaint(); // モニター側は「FX+窓で表示中」案内へ
            return;
        }
        struct FxContent : public juce::Component
        {
            MainComponent& owner;
            explicit FxContent (MainComponent& o) : owner (o)
            {
                for (auto* c : std::initializer_list<juce::Component*> {
                        &owner.scanButton, &owner.categoryBox, &owner.pluginBox, &owner.addButton,
                        &owner.editorButton, &owner.bypassButton, &owner.upButton, &owner.downButton,
                        &owner.removeButton, &owner.statusLabel, &owner.quickAddButton,
                        &owner.templateButton, &owner.fxBusLabel, &owner.fxBusBox,
                        &owner.fxDestLabel, &owner.fxDestToggles[0],
                        &owner.fxDestToggles[1], &owner.fxDestToggles[2],
                        &owner.earFxStatusLabel, &owner.earFxFixButton,
                        &owner.chainList, &owner.spectrum })
                    addAndMakeVisible (c);
                setWantsKeyboardFocus (true); // FX+窓でもホットキー(v0.36.1)
                addKeyListener (&owner);
                setSize (880, 640); // かける先チェック分の幅(v0.64.8)
            }
            void resized() override
            {
                auto area = getLocalBounds().reduced (12);
                auto row = area.removeFromTop (34);
                owner.scanButton.setBounds (row.removeFromLeft (120));
                owner.categoryBox.setBounds (row.removeFromLeft (130));
                owner.pluginBox.setBounds (row.removeFromLeft (220));
                owner.addButton.setBounds (row.removeFromLeft (60));
                owner.editorButton.setBounds (row.removeFromLeft (50));
                owner.bypassButton.setBounds (row.removeFromLeft (60));
                owner.upButton.setBounds (row.removeFromLeft (36));
                owner.downButton.setBounds (row.removeFromLeft (36));
                owner.removeButton.setBounds (row);
                {
                    auto srow = area.removeFromTop (32);
                    owner.quickAddButton.setBounds (srow.removeFromRight (130));
                    owner.templateButton.setBounds (srow.removeFromRight (150)); // v0.36
                    owner.fxBusLabel.setBounds (srow.removeFromLeft (64));
                    owner.fxBusBox.setBounds (srow.removeFromLeft (120));
                    owner.fxDestLabel.setBounds (srow.removeFromLeft (52));
                    owner.fxDestToggles[0].setBounds (srow.removeFromLeft (56));
                    owner.fxDestToggles[1].setBounds (srow.removeFromLeft (64));
                    owner.fxDestToggles[2].setBounds (srow.removeFromLeft (56));
                    owner.statusLabel.setBounds (srow);
                }
                {
                    auto erow = area.removeFromTop (30);
                    if (owner.earFxFixButton.isVisible())
                        owner.earFxFixButton.setBounds (erow.removeFromRight (140));
                    else
                        owner.earFxFixButton.setBounds ({});
                    owner.earFxStatusLabel.setBounds (erow);
                }
                owner.spectrum.setBounds (area.removeFromTop (200));
                owner.chainList.setBounds (area);
            }
        };
        struct FxWindow : public juce::DocumentWindow
        {
            MainComponent& owner;
            explicit FxWindow (MainComponent& o)
                : DocumentWindow (juce::String::fromUTF8 ("FX+ ")
                                      + o.channels[(size_t) o.fxChannel].nameEditor.getText()
                                      + MainComponent::versionSuffix(),
                                  ui::bg, DocumentWindow::closeButton),
                  owner (o)
            {
                setUsingNativeTitleBar (true);
                setContentOwned (new FxContent (o), true);
                centreWithSize (getWidth(), getHeight());
                setVisible (true);
            }
            void closeButtonPressed() override
            {
                setVisible (false);
                // モニターがFXタブなら部品をそちらへ戻す(v0.52)
                if (owner.monitorVisible && ! owner.monitorMinimised
                    && owner.monitorMode == 1)
                {
                    owner.attachFxControlsToMonitor();
                    owner.resized(); owner.repaint();
                }
            }
        };
        fxWindow = std::make_unique<FxWindow> (*this);
        repaint(); // モニター側の案内表示を合わせる(v0.52)
    }

    // ===== クイックボタン / PAD窓 =====
    PluginSlot* slotById (int id) // 全ch・共通/バス専用すべてのFXが対象(v0.64.5)
    {
        for (auto& ch : channels)
            for (int target = 0; target < 4; ++target)
                for (auto& slot : chainOf (ch, target))
                    if (slot->id == id) return slot.get();
        return nullptr;
    }
    // スロットの置き場所(ch・行き先)。見つからなければfalse。
    bool slotLocation (int id, int& channel, int& target)
    {
        for (int c = 0; c < maxChannels; ++c)
            for (int t = 0; t < 4; ++t)
                for (auto& slot : chainOf (channels[(size_t) c], t))
                    if (slot->id == id) { channel = c; target = t; return true; }
        return false;
    }

    // ===== 行き先パターン(v0.64.8 たみ指定) =====
    // FXごとに耳/配信/VCのどれに掛けるか(複数可)を選べる。
    // mask: bit0=耳 bit1=配信 bit2=VC。7=共通(全バス、従来の共通
    // チェーンで1実体)。部分集合はバスごとの連携コピー(linkIdで束ね、
    // 設定・ON/OFFを同期)として置く。1実体を複数バスで使い回すと
    // ディレイ/リバーブ/VSTの状態がバス数分進んでしまうため。
    // PADは連携コピー全部を対象にした1ボタンになるので、配信だけと
    // VCだけを並べて合成しなくても「配信+VC」が1FX・1PADで済む。
    static juce::String destinationMaskName (int mask)
    {
        switch (mask & 7)
        {
            case 7: return juce::String::fromUTF8 ("全バス");
            case 1: return juce::String::fromUTF8 ("耳だけ");
            case 2: return juce::String::fromUTF8 ("配信だけ");
            case 4: return juce::String::fromUTF8 ("VCだけ");
            case 3: return juce::String::fromUTF8 ("耳+配信");
            case 5: return juce::String::fromUTF8 ("耳+VC");
            case 6: return juce::String::fromUTF8 ("配信+VC");
            default: return juce::String::fromUTF8 ("なし");
        }
    }
    // 同じFXの全コピーID(共通/単独は自分だけ)。順序は共通→耳→配信→VC。
    std::vector<int> linkedSlotIds (int slotId)
    {
        auto* self = slotById (slotId);
        if (self == nullptr) return {};
        if (self->linkId <= 0) return { slotId };
        std::vector<int> ids;
        for (auto& ch : channels)
            for (int target = 0; target < 4; ++target)
                for (auto& slot : chainOf (ch, target))
                    if (slot->linkId == self->linkId) ids.push_back (slot->id);
        return ids.empty() ? std::vector<int> { slotId } : ids;
    }
    int slotDestinationMask (int slotId)
    {
        int c = 0, target = 0;
        if (! slotLocation (slotId, c, target)) return 0;
        if (target == 0) return 7;
        int mask = 0;
        for (int id : linkedSlotIds (slotId))
        {
            int cc = 0, tt = 0;
            if (slotLocation (id, cc, tt) && tt > 0) mask |= 1 << (tt - 1);
        }
        return mask != 0 ? mask : (1 << (target - 1));
    }
    void captureLinkSnapshot (PluginSlot& slot)
    {
        for (int i = 0; i < 40; ++i)
            slot.linkParams[(size_t) i] = slot.params[(size_t) i].load();
        slot.linkBypassed = slot.bypassed.load();
        slot.linkMomentary = slot.momentary.load();
        slot.linkEqPresetIndex = slot.eqPresetIndex;
        slot.linkEqPresets = slot.eqPresets;
        if (slot.kind == SlotKind::vst && slot.plugin != nullptr)
            slot.plugin->getStateInformation (slot.linkVstState);
        else
            slot.linkVstState.reset();
        slot.linkPendingVstState.reset();
        slot.linkPendingVstCount = 0;
        slot.linkSnapshotValid = true;
    }
    static bool eqPresetsEqual (const std::vector<PluginSlot::EqPreset>& a,
                                const std::vector<PluginSlot::EqPreset>& b)
    {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i)
        {
            if (a[i].name != b[i].name) return false;
            for (int k = 0; k < 33; ++k)
                if (! (a[i].values[(size_t) k] == b[i].values[(size_t) k])
                    && ! (std::isnan (a[i].values[(size_t) k])
                          && std::isnan (b[i].values[(size_t) k])))
                    return false;
        }
        return true;
    }
    // 連携コピー同士の設定同期(UIタイマーから)。分野ごとに「前回値と
    // 違うコピー」を発生元として他へ写す。VST状態は取得が重い場合が
    // あるため約0.5秒に1回だけ比べる(エディタでの変更は少し遅れて
    // 他バスへ反映される)。ON/OFFだけの変更ではVST状態を写さない
    // (写すと残響等がリセットされるプラグインがあるため)。
    void syncLinkedFx (bool force = false)
    {
        const bool checkVst = force || (++linkSyncTick % 8) == 0;
        std::map<int, std::vector<PluginSlot*>> groups;
        for (auto& ch : channels)
            for (int target = 1; target < 4; ++target)
                for (auto& slot : chainOf (ch, target))
                    if (slot->linkId > 0) groups[slot->linkId].push_back (slot.get());
        for (auto& [linkId, copies] : groups)
        {
            juce::ignoreUnused (linkId);
            if (copies.size() < 2) continue;
            for (auto* slot : copies)
                if (! slot->linkSnapshotValid) captureLinkSnapshot (*slot);
            // パラメータ/EQプリセット(標準FX)
            PluginSlot* src = nullptr;
            for (auto* slot : copies)
            {
                if (slot->kind == SlotKind::vst) continue;
                bool diff = slot->eqPresetIndex != slot->linkEqPresetIndex
                            || ! eqPresetsEqual (slot->eqPresets, slot->linkEqPresets);
                for (int i = 0; i < 40 && ! diff; ++i)
                {
                    const float v = slot->params[(size_t) i].load();
                    const float old = slot->linkParams[(size_t) i];
                    if (! (v == old) && ! (std::isnan (v) && std::isnan (old)))
                        diff = true;
                }
                if (diff) { src = slot; break; }
            }
            if (src != nullptr) chainList.repaint();
            if (src != nullptr)
                for (auto* slot : copies)
                {
                    if (slot != src)
                    {
                        for (int i = 0; i < 40; ++i)
                            slot->params[(size_t) i].store (
                                src->params[(size_t) i].load());
                        slot->eqPresets = src->eqPresets;
                        slot->eqPresetIndex = src->eqPresetIndex;
                        if (slot->eqEditorSync) slot->eqEditorSync();
                    }
                    for (int i = 0; i < 40; ++i)
                        slot->linkParams[(size_t) i] =
                            src->params[(size_t) i].load();
                    slot->linkEqPresets = src->eqPresets;
                    slot->linkEqPresetIndex = src->eqPresetIndex;
                }
            // ON/OFF・アンラッチ
            src = nullptr;
            for (auto* slot : copies)
                if (slot->bypassed.load() != slot->linkBypassed
                    || slot->momentary.load() != slot->linkMomentary)
                { src = slot; break; }
            if (src != nullptr) chainList.repaint();
            if (src != nullptr)
                for (auto* slot : copies)
                {
                    if (slot != src)
                    {
                        slot->momentary.store (src->momentary.load());
                        slot->setBypassed (src->bypassed.load());
                    }
                    slot->linkBypassed = src->bypassed.load();
                    slot->linkMomentary = src->momentary.load();
                }
            // VST状態(間引き)
            if (! checkVst) continue;
            src = nullptr;
            juce::MemoryBlock srcState;
            for (auto* slot : copies)
            {
                if (slot->kind != SlotKind::vst || slot->plugin == nullptr)
                    continue;
                juce::MemoryBlock state;
                slot->plugin->getStateInformation (state);
                auto differsFrom = [] (const juce::MemoryBlock& a,
                                       const juce::MemoryBlock& b)
                {
                    return a.getSize() != b.getSize()
                           || (a.getSize() > 0
                               && std::memcmp (a.getData(), b.getData(),
                                               a.getSize()) != 0);
                };
                if (! differsFrom (state, slot->linkVstState))
                {
                    slot->linkPendingVstState.reset();
                    slot->linkPendingVstCount = 0;
                    continue;
                }
                // 状態が勝手に変わり続けるプラグイン(LFO位相等を状態に
                // 含む)を毎回写すと他バスが途切れるため、同じ状態が
                // 2回続いて安定した時だけ写す(v0.64.8監査)。
                if (differsFrom (state, slot->linkPendingVstState))
                {
                    slot->linkPendingVstState = state;
                    slot->linkPendingVstCount = 1;
                    continue;
                }
                if ((force || ++slot->linkPendingVstCount >= 2)
                    && src == nullptr)
                { src = slot; srcState = state; }
            }
            if (src != nullptr)
            {
                // 音声側が処理中のプラグインへ状態を入れないよう
                // チェーンロックで囲む(取れないブロックはバス専用FX
                // なしの素の音で繋がる既存の仕組みに任せる)。
                const juce::ScopedLock lock (chainLock);
                for (auto* slot : copies)
                {
                    if (slot != src && slot->plugin != nullptr
                        && srcState.getSize() > 0)
                    {
                        slot->plugin->setStateInformation (
                            srcState.getData(), (int) srcState.getSize());
                        // 正規化して状態を返すプラグインで往復しないよう、
                        // 相手側の基準は読み戻した実状態にする(v0.64.8監査)
                        slot->plugin->getStateInformation (slot->linkVstState);
                    }
                    else
                        slot->linkVstState = srcState;
                    slot->linkPendingVstState.reset();
                    slot->linkPendingVstCount = 0;
                }
            }
        }
    }
    void setLinkedBypassed (int slotId, bool bypassed)
    {
        for (int id : linkedSlotIds (slotId))
            if (auto* slot = slotById (id))
            {
                slot->setBypassed (bypassed);
                slot->linkBypassed = bypassed;
            }
    }
    std::unique_ptr<PluginSlot> cloneSlotForLink (PluginSlot& src,
                                                  juce::String& error)
    {
        std::unique_ptr<PluginSlot> clone;
        if (src.kind == SlotKind::vst)
        {
            if (src.plugin == nullptr) { error = "VST"; return nullptr; }
            juce::MemoryBlock state;
            src.plugin->getStateInformation (state);
            clone = makeVstSlot (src.plugin->getPluginDescription(),
                                 state.getSize() > 0 ? &state : nullptr, error);
            if (clone == nullptr) return nullptr;
        }
        else
        {
            clone = makeBuiltinSlot (src.kind, src.builtinName);
            for (int i = 0; i < 40; ++i)
                clone->params[(size_t) i].store (src.params[(size_t) i].load());
            clone->eqPresets = src.eqPresets;
            clone->eqPresetIndex = src.eqPresetIndex;
        }
        clone->id = nextSlotId++;
        clone->momentary.store (src.momentary.load());
        clone->smoothedGain = src.smoothedGain;
        if (clone->kind == SlotKind::beep && src.bypassed.load())
            clone->smoothedGain = 0.0f; // 止まっているBEEPのコピーを鳴らさない
        clone->setBypassed (src.bypassed.load());
        return clone;
    }
    void refreshFxDestToggles()
    {
        auto* slot = selectedSlot();
        const int mask = slot != nullptr ? slotDestinationMask (slot->id) : 0;
        for (int b = 0; b < 3; ++b)
        {
            fxDestToggles[(size_t) b].setEnabled (slot != nullptr);
            fxDestToggles[(size_t) b].setToggleState (
                (mask & (1 << b)) != 0, juce::dontSendNotification);
        }
        fxDestLabel.setEnabled (slot != nullptr);
        refreshEarFxStatus();
    }
    // 耳返しの実状態をFX窓へ出す(v0.64.9)。「かける先 耳」チェックが
    // 入っていても、DIRECT中/取り出しFX前では耳は素の声になるため、
    // チェックだけ見て「耳に来ない」と迷わないようにする。
    void refreshEarFxStatus()
    {
        auto& ch = channels[(size_t) juce::jlimit (0, channelCount() - 1, fxChannel)];
        const int tap = juce::jlimit (0, 2, ch.talkbackTap.load());
        juce::String text;
        bool warn = false;
        if (ch.direct.load())
        {
            text = juce::String::fromUTF8 (
                "⚠ 耳返し: DIRECT中（素の声）— 共通FXは耳に来ません（耳だけFXは素の声に掛かります）");
            warn = true;
        }
        else if (tap == 0)
        {
            text = juce::String::fromUTF8 (
                "⚠ 耳返し: FX前（素の音）— 共通FXは耳に来ません（耳だけFXは素の声に掛かります）");
            warn = true;
        }
        else if (tap == 2)
            text = juce::String::fromUTF8 (
                "耳返し: 空間系のみ（標準ディレイ/リバーブ/コーラスは聞こえます）");
        else
            text = juce::String::fromUTF8 (
                "耳返し: FX後（共通/耳FXが耳に聞こえます）");
        if (ch.busMutedAt (0))
        { text += juce::String::fromUTF8 (" ／ ⚠ 耳M中"); warn = true; }
        if (ch.talkbackGain.load() <= 0.001f && ! mixMonitor.load())
        { text += juce::String::fromUTF8 (" ／ ⚠ 耳フェーダー0"); warn = true; }
        if (earFxStatusLabel.getText() != text)
            earFxStatusLabel.setText (text, juce::dontSendNotification);
        earFxStatusLabel.setColour (juce::Label::textColourId,
                                    warn ? ui::amber : ui::accent);
        const bool showFix = ch.direct.load() || tap != 1;
        if (earFxFixButton.isVisible() != showFix)
        {
            earFxFixButton.setVisible (showFix);
            if (auto* parent = earFxStatusLabel.getParentComponent())
                parent->resized(); // ボタン有無で状態文の幅を変える
        }
    }
    void applyFxDestinationToggle (int bus)
    {
        auto* slot = selectedSlot();
        if (slot == nullptr) { refreshFxDestToggles(); return; }
        const int oldMask = slotDestinationMask (slot->id);
        const int bit = 1 << juce::jlimit (0, 2, bus);
        const int newMask = fxDestToggles[(size_t) bus].getToggleState()
                                ? (oldMask | bit) : (oldMask & ~bit);
        if (newMask == 0)
        {
            statusLabel.setText (juce::String::fromUTF8 (
                "かける先は最低1つ必要です（FX自体を消す時は削除ボタン）"),
                juce::dontSendNotification);
            refreshFxDestToggles();
            return;
        }
        setSlotDestinationMask (slot->id, newMask);
    }
    // 行き先パターンの適用。コピー作成に失敗したら何も変えない。
    bool setSlotDestinationMask (int slotId, int mask)
    {
        mask &= 7;
        int channel = 0, selfTarget = 0;
        if (mask == 0 || ! slotLocation (slotId, channel, selfTarget))
            return false;
        syncLinkedFx (true); // 未同期の調整を捨てない(v0.64.8監査)
        quickEditWindow.reset(); // 旧コピーIDを保持した編集窓を閉じる
        auto* self = slotById (slotId);
        const int oldMask = slotDestinationMask (slotId);
        const juce::String oldSuffix = slotTargetSuffix (slotId);
        if (mask == oldMask) { refreshFxDestToggles(); return true; }
        const auto oldIds = linkedSlotIds (slotId);
        const juce::String fxName = self->displayName();
        // 既存コピーの置き場所(target→slot)
        std::map<int, PluginSlot*> existing;
        for (int id : oldIds)
        {
            int c = 0, t = 0;
            if (slotLocation (id, c, t)) existing[t] = slotById (id);
        }
        // 残す実体: 移動先に既にあるコピーを優先(エディタ窓・状態を保つ)
        PluginSlot* kept = self;
        if (mask != 7 && existing.count (selfTarget) > 0
            && selfTarget > 0 && (mask & (1 << (selfTarget - 1))) == 0)
            for (int b = 0; b < 3; ++b)
                if ((mask & (1 << b)) != 0 && existing.count (b + 1) > 0)
                { kept = existing[b + 1]; break; }
        // 不足バス分のコピーを先に作る(失敗したら無変更で戻る)。
        // keptが共通/外れるバスにいる場合は、不足バスの1つへkeptを移す。
        const int keptTarget = [&] {
            for (auto& [t, s] : existing) if (s == kept) return t;
            return selfTarget;
        }();
        int reuseBus = -1;
        if (mask != 7 && (keptTarget == 0
                          || (mask & (1 << (keptTarget - 1))) == 0))
            for (int b = 0; b < 3; ++b)
                if ((mask & (1 << b)) != 0 && existing.count (b + 1) == 0)
                { reuseBus = b; break; }
        std::map<int, std::unique_ptr<PluginSlot>> clones;
        if (mask != 7)
            for (int b = 0; b < 3; ++b)
            {
                if ((mask & (1 << b)) == 0 || existing.count (b + 1) > 0
                    || b == reuseBus)
                    continue;
                juce::String error;
                auto clone = cloneSlotForLink (*kept, error);
                if (clone == nullptr)
                {
                    statusLabel.setText (juce::String::fromUTF8 (
                        "かける先を変更できませんでした（コピー作成失敗: ")
                        + error + juce::String::fromUTF8 ("）"),
                        juce::dontSendNotification);
                    refreshFxDestToggles();
                    return false;
                }
                clones[b] = std::move (clone);
            }
        bool editorWasOpen = false;
        for (int id : oldIds)
            if (auto* s2 = slotById (id))
                if ((s2->editor != nullptr && s2->editor->isVisible())
                    || (s2->builtinEditor != nullptr
                        && s2->builtinEditor->isVisible()))
                    editorWasOpen = true;
        // BEEP窓の「バス専用」表示は作成時固定のため作り直させる
        if (kept->kind == SlotKind::beep) kept->builtinEditor.reset();
        const int newLinkId = (mask != 7
                               && (mask & (mask - 1)) != 0)
            ? (kept->linkId > 0 && (oldMask & (oldMask - 1)) != 0
                   ? kept->linkId : nextLinkId++)
            : 0;
        std::vector<int> newIds;
        std::vector<std::unique_ptr<PluginSlot>> leftovers;
        {
            const juce::ScopedLock lock (chainLock);
            // 旧コピーを全部抜き取る
            std::map<int, std::unique_ptr<PluginSlot>> extracted;
            auto& ch = channels[(size_t) channel];
            for (int target = 0; target < 4; ++target)
            {
                auto& chain = chainOf (ch, target);
                for (int i = (int) chain.size() - 1; i >= 0; --i)
                    if (std::find (oldIds.begin(), oldIds.end(),
                                   chain[(size_t) i]->id) != oldIds.end())
                    {
                        extracted[chain[(size_t) i]->id] =
                            std::move (chain[(size_t) i]);
                        chain.erase (chain.begin() + i);
                    }
            }
            auto takeByPtr = [&] (PluginSlot* ptr)
                -> std::unique_ptr<PluginSlot>
            {
                for (auto& [id, owned] : extracted)
                    if (owned.get() == ptr)
                    {
                        auto out = std::move (owned);
                        extracted.erase (id);
                        return out;
                    }
                return nullptr;
            };
            std::vector<std::pair<int, std::unique_ptr<PluginSlot>>> finals;
            if (mask == 7)
                finals.push_back ({ 0, takeByPtr (kept) });
            else
                for (int b = 0; b < 3; ++b)
                {
                    if ((mask & (1 << b)) == 0) continue;
                    std::unique_ptr<PluginSlot> owned;
                    if (existing.count (b + 1) > 0)
                        owned = takeByPtr (existing[b + 1]);
                    else if (b == reuseBus)
                        owned = takeByPtr (kept);
                    else
                        owned = std::move (clones[b]);
                    finals.push_back ({ b + 1, std::move (owned) });
                }
            for (auto& [target, owned] : finals)
            {
                if (owned == nullptr) continue;
                owned->linkId = newLinkId;
                // 押している間だけONのFXは、行き先変更でONが残らない
                // よう一旦OFFに戻す(押し直してください)
                if (owned->momentary.load() && ! owned->bypassed.load())
                    owned->setBypassed (true);
                newIds.push_back (owned->id);
                chainOf (ch, target).push_back (std::move (owned));
            }
            for (auto& [id, owned] : extracted)
            {
                juce::ignoreUnused (id);
                if (owned != nullptr) leftovers.push_back (std::move (owned));
            }
        }
        // leftovers(外れたバスのコピー)はここで破棄される
        for (int id : newIds)
            if (auto* slot = slotById (id)) captureLinkSnapshot (*slot);
        // PAD/クイックボタンの追随: FX全体を対象にしていたボタンは
        // 新しいコピー全部を対象にし直す(1ボタン維持)。一部だけを
        // 対象にしていたボタンは、残っている分をそのままにする。
        for (auto& def : quickButtons)
        {
            std::vector<int> groupTargets;
            for (int id : def.targetIds)
                if (std::find (oldIds.begin(), oldIds.end(), id) != oldIds.end())
                    groupTargets.push_back (id);
            if (! groupTargets.empty())
            {
                const bool whole = groupTargets.size() == oldIds.size()
                                   || oldIds.size() == 1;
                std::vector<int> replaced;
                bool inserted = false;
                for (int id : def.targetIds)
                {
                    if (std::find (oldIds.begin(), oldIds.end(), id)
                        == oldIds.end())
                    { replaced.push_back (id); continue; }
                    if (whole)
                    {
                        if (! inserted)
                        {
                            for (int nid : newIds) replaced.push_back (nid);
                            inserted = true;
                        }
                    }
                    else if (std::find (newIds.begin(), newIds.end(), id)
                             != newIds.end())
                        replaced.push_back (id);
                    else if (! inserted && ! newIds.empty())
                    {
                        replaced.push_back (newIds[0]);
                        inserted = true;
                    }
                }
                std::vector<int> dedup;
                for (int id : replaced)
                    if (std::find (dedup.begin(), dedup.end(), id) == dedup.end())
                        dedup.push_back (id);
                def.targetIds = std::move (dedup);
            }
            if (! groupTargets.empty()
                && groupTargets.size() == oldIds.size())
            {
                // ボタン名の行き先サフィックスも追随(v0.64.8監査)
                const juce::String newSuffix = mask == 7 ? juce::String()
                    : juce::String::fromUTF8 ("（")
                          + destinationMaskName (mask)
                          + juce::String::fromUTF8 ("）");
                if (oldSuffix.isNotEmpty() && def.name.endsWith (oldSuffix))
                    def.name = def.name.dropLastCharacters (oldSuffix.length())
                               + newSuffix;
                else if (oldSuffix.isEmpty() && newSuffix.isNotEmpty())
                {
                    juce::String base = fxName;
                    const juce::String prefix = juce::String::fromUTF8 ("標準: ");
                    if (base.startsWith (prefix))
                        base = base.substring (prefix.length());
                    if (def.name == base) def.name = base + newSuffix;
                }
            }
            if (def.eqPresetSlotId > 0
                && std::find (oldIds.begin(), oldIds.end(),
                              def.eqPresetSlotId) != oldIds.end()
                && std::find (newIds.begin(), newIds.end(),
                              def.eqPresetSlotId) == newIds.end()
                && ! newIds.empty())
                def.eqPresetSlotId = newIds[0];
        }
        // 一覧表示を移動先へ合わせ、FXを選択したままにする
        fxChannel = channel;
        spectrumChannel.store (channel);
        fxBusTarget = mask == 7 ? 0
            : ((mask & 1) != 0 ? 1 : (mask & 2) != 0 ? 2 : 3);
        fxBusBox.setSelectedId (fxBusTarget + 1, juce::dontSendNotification);
        chainList.updateContent();
        for (int i = 0; i < (int) fxChain().size(); ++i)
            if (std::find (newIds.begin(), newIds.end(),
                           fxChain()[(size_t) i]->id) != newIds.end())
            { chainList.selectRow (i); break; }
        statusLabel.setText (fxName + juce::String::fromUTF8 (" のかける先: ")
                                 + destinationMaskName (mask)
                                 + (mask == 7
                                        ? juce::String::fromUTF8 ("（共通）")
                                        : juce::String::fromUTF8 (
                                              "（共通FXの後ろ。PADは1ボタンで全部ON/OFF）"))
                                 + (editorWasOpen
                                        ? juce::String::fromUTF8 (
                                              " ※開いていたエディタは閉じました")
                                        : juce::String()),
                             juce::dontSendNotification);
        refreshFxDestToggles();
        refreshQuick();
        saveAutosaveNow();
        return true;
    }

    // 読込後の連携整合(v0.64.8): 手編集XMLや復元失敗で束が崩れたら
    // 連携を解いて単独FXとして扱う(音が消えるより安全側)。
    void sanitizeLinkedFx()
    {
        std::map<int, std::vector<std::tuple<int, int, PluginSlot*>>> groups;
        for (int c = 0; c < maxChannels; ++c)
            for (int target = 0; target < 4; ++target)
                for (auto& slot : chainOf (channels[(size_t) c], target))
                    if (slot->linkId > 0)
                        groups[slot->linkId].push_back ({ c, target, slot.get() });
        for (auto& [linkId, copies] : groups)
        {
            juce::ignoreUnused (linkId);
            bool ok = copies.size() >= 2 && copies.size() <= 3;
            std::set<int> targets;
            for (auto& [c, target, slot] : copies)
            {
                if (c != std::get<0> (copies[0]) || target == 0
                    || ! targets.insert (target).second
                    || slot->kind != std::get<2> (copies[0])->kind)
                    ok = false;
            }
            if (! ok && copies.size() == 1)
            {
                // 片方だけ復元失敗した連携は、保持分が戻った時に
                // 再連携できるようlinkIdを残す(v0.64.8監査)
                auto* slot = std::get<2> (copies[0]);
                const int c = std::get<0> (copies[0]);
                bool hasPreserved = false;
                for (auto& kept : preservedFailedFx)
                    if (kept.channel == c && kept.xml != nullptr
                        && kept.xml->getIntAttribute ("linkId", 0) == slot->linkId)
                        hasPreserved = true;
                if (hasPreserved) { captureLinkSnapshot (*slot); continue; }
            }
            if (! ok)
            {
                for (auto& [c, target, slot] : copies)
                {
                    juce::ignoreUnused (c, target);
                    slot->linkId = 0;
                }
                continue;
            }
            // 食い違ったまま保存されたコピーは先頭(耳→配信→VC順)を
            // 正として揃える(v0.64.8監査)。揃えないと両方とも
            // 「基準通り」で永久に食い違う。
            {
                auto* src = std::get<2> (copies[0]);
                const juce::ScopedLock lock (chainLock);
                juce::MemoryBlock srcState;
                if (src->kind == SlotKind::vst && src->plugin != nullptr)
                    src->plugin->getStateInformation (srcState);
                for (auto& [c, target, slot] : copies)
                {
                    juce::ignoreUnused (c, target);
                    if (slot != src)
                    {
                        for (int i = 0; i < 40; ++i)
                            slot->params[(size_t) i].store (
                                src->params[(size_t) i].load());
                        slot->eqPresets = src->eqPresets;
                        slot->eqPresetIndex = src->eqPresetIndex;
                        slot->momentary.store (src->momentary.load());
                        slot->setBypassed (src->bypassed.load());
                        if (slot->plugin != nullptr && srcState.getSize() > 0)
                            slot->plugin->setStateInformation (
                                srcState.getData(), (int) srcState.getSize());
                    }
                    captureLinkSnapshot (*slot);
                }
            }
        }
    }
    // クイックボタン名の行き先サフィックス。共通は従来通り無し、
    // 部分集合は「（配信+VC）」等を付けて同名FXと区別する(v0.64.8)。
    juce::String slotTargetSuffix (int id)
    {
        const int mask = slotDestinationMask (id);
        if (mask != 0 && mask != 7)
            return juce::String::fromUTF8 ("（") + destinationMaskName (mask)
                   + juce::String::fromUTF8 ("）");
        return {};
    }
    void refreshQuick()
    {
        updateRemoteSnapshot(); // スマホPADへ反映(v0.37)
        repaint (mainQuickBounds);
        stripsContent.repaint(); // メーター追随(v0.38)
        if (padWindow != nullptr && padWindow->isVisible())
            if (auto* c = padWindow->getContentComponent()) c->repaint();
        chainList.repaint();
    }
    // 対象のうち存在する数とONの数を数える（半点灯判定用）
    void quickCounts (const QuickButtonDef& def, int& total, int& onCount)
    {
        total = 0; onCount = 0;
        if (def.eqPresetSlotId > 0) // EQプリセット切替ボタン(v0.64.2)
        {
            if (auto* slot = slotById (def.eqPresetSlotId);
                slot != nullptr && slot->kind == SlotKind::eq)
                for (int i = 0; i < (int) slot->eqPresets.size(); ++i)
                    if (slot->eqPresets[(size_t) i].name == def.eqPresetName)
                    {
                        total = 1;
                        onCount = (slot->eqPresetIndex == i
                                   && ! slot->bypassed.load()) ? 1 : 0;
                    }
            return;
        }
        for (int id : def.targetIds)
            if (auto* slot = slotById (id))
            { ++total; if (! slot->bypassed.load()) ++onCount; }
    }
    bool quickIsMomentary (const QuickButtonDef& def)
    {
        if (def.eqPresetSlotId > 0) return false; // 切替はラッチ扱い(v0.64.2)
        for (int id : def.targetIds)
            if (auto* slot = slotById (id); slot != nullptr && slot->momentary.load())
                return true;
        return false;
    }
    void setQuickTargets (const QuickButtonDef& def, bool on, bool momentaryOnly = false)
    {
        if (def.eqPresetSlotId > 0) return; // 切替ボタンはON/OFF対象ではない(v0.64.2)
        for (int id : def.targetIds)
            if (auto* slot = slotById (id))
                if (! momentaryOnly || slot->momentary.load())
                    slot->setBypassed (! on);
    }
    // 合成でラッチ+アンラッチが混ざった場合(v0.64.7監査): 押下で
    // ラッチ分はトグル、アンラッチ分は押している間だけONにする。
    bool quickHasLatch (const QuickButtonDef& def)
    {
        for (int id : def.targetIds)
            if (auto* slot = slotById (id);
                slot != nullptr && ! slot->momentary.load()) return true;
        return false;
    }
    void toggleQuickLatchTargets (const QuickButtonDef& def)
    {
        int total = 0, onCount = 0;
        for (int id : def.targetIds)
            if (auto* slot = slotById (id); slot != nullptr && ! slot->momentary.load())
            { ++total; if (! slot->bypassed.load()) ++onCount; }
        if (total == 0) return;
        const bool turnOn = onCount != total; // 全部ONならOFF、それ以外は全部ON
        for (int id : def.targetIds)
            if (auto* slot = slotById (id);
                slot != nullptr && ! slot->momentary.load())
                slot->setBypassed (! turnOn);
    }
    // アンラッチの同時押し(v0.38.1): 本体マウス/キー/スマホのうち
    // 誰かがまだ押している間は、別の誰かが離してもOFFにしない。
    // except: 0=マウス 1=キー 2=スマホ（今離した側を除いて判定）
    bool quickHeldByOther (int index, int except) const
    {
        if (except != 0 && pressedQuickIndex == index) return true;
        if (except != 1 && std::find (pressedHotkeyIndices.begin(),
                                      pressedHotkeyIndices.end(), index)
                               != pressedHotkeyIndices.end()) return true;
        if (except != 2 && std::find (remotePressedIndices.begin(),
                                      remotePressedIndices.end(), index)
                               != remotePressedIndices.end()) return true;
        return false;
    }
    void releaseQuickMomentary (int index, int except)
    {
        if (index < 0 || index >= (int) quickButtons.size()) return;
        if (! quickHeldByOther (index, except))
            setQuickTargets (quickButtons[(size_t) index], false, true);
    }
    int quickColumns (bool pad) const { return pad ? juce::jlimit (1, 8, padColumns) : 3; }
    // PADの縦マス数。ボタンがマス数より多い時は縦を自動で増やして全部入れる
    int padEffectiveRows() const
    {
        const int cols = quickColumns (true);
        const int need = ((int) quickButtons.size() + cols - 1) / cols;
        return juce::jmax (juce::jlimit (1, 8, padRows), need);
    }
    juce::Rectangle<int> quickGridBounds (juce::Rectangle<int> bounds, bool pad) const
    { return pad ? bounds : bounds.withTrimmedTop (30); } // 表は見出し分を除く
    int quickVisibleCount() const
    {
        int n = 0;
        for (auto& d : quickButtons) if (! d.empty) ++n;
        return n;
    }
    // indexはPADではマス位置、表では空きを詰めた表示順(v0.64.7監査:
    // PADの穴で表が圧迫されないようにする)
    juce::Rectangle<int> quickButtonRect (juce::Rectangle<int> bounds, int index, bool pad) const
    {
        const auto grid = quickGridBounds (bounds, pad);
        const int cols = quickColumns (pad);
        const int n = juce::jmax (1, pad ? (int) quickButtons.size()
                                         : quickVisibleCount());
        const int rows = pad ? padEffectiveRows() : (n + cols - 1) / cols;
        const int gap = 8;
        const int cw = juce::jmax (4, (grid.getWidth() - gap * (cols + 1)) / cols);
        int ch = juce::jmax (4, (grid.getHeight() - gap * (rows + 1)) / rows); // 多数でも枠内に収める(v0.29.1)
        if (! pad) ch = juce::jmin (ch, 64);
        const int col = index % cols, row = index / cols;
        return { grid.getX() + gap + col * (cw + gap),
                 grid.getY() + gap + row * (ch + gap), cw, ch };
    }
    int quickIndexAt (juce::Point<int> pos, juce::Rectangle<int> bounds, bool pad) const
    {
        int visual = 0;
        for (int i = 0; i < (int) quickButtons.size(); ++i)
        {
            if (quickButtons[(size_t) i].empty) continue;
            const int at = pad ? i : visual++;
            if (quickButtonRect (bounds, at, pad).contains (pos)) return i;
        }
        return -1;
    }
    // PADのマス目位置（空きマス含む）。上下移動で空きマスへ引いても拾えるようにする
    int quickCellAt (juce::Point<int> pos, juce::Rectangle<int> bounds) const
    {
        const auto grid = quickGridBounds (bounds, true);
        if (! grid.contains (pos)) return -1;
        const int cols = quickColumns (true);
        const int rows = padEffectiveRows();
        const int col = juce::jlimit (0, cols - 1, (pos.x - grid.getX()) * cols / juce::jmax (1, grid.getWidth()));
        const int row = juce::jlimit (0, rows - 1, (pos.y - grid.getY()) * rows / juce::jmax (1, grid.getHeight()));
        return row * cols + col;
    }
    void paintQuickButtons (juce::Graphics& g, juce::Rectangle<int> bounds, bool pad)
    {
        if (bounds.isEmpty()) return;
        // 表の見出しはドックの掴み所(quickHandle)が描く(v0.52)
        const auto grid = quickGridBounds (bounds, pad);
        if (pad) // 空きマスを薄く描いて縦横のマス目が見えるようにする
        {
            const int cells = quickColumns (true) * padEffectiveRows();
            for (int i = 0; i < cells; ++i)
            {
                if (i < (int) quickButtons.size() && ! quickButtons[(size_t) i].empty) continue;
                const auto r = quickButtonRect (bounds, i, true);
                g.setColour (ui::panelSoft.withAlpha (0.7f));
                g.fillRoundedRectangle (r.toFloat(), 10.0f);
                const bool dropHover = padEditMode && dragQuickIndex >= 0
                                       && i == dragHoverQuickIndex
                                       && i != dragQuickIndex;
                g.setColour (dropHover ? ui::accent
                                       : ui::borderSoft.withAlpha (0.8f));
                g.drawRoundedRectangle (r.toFloat().reduced (1.0f), 10.0f,
                                        dropHover ? 3.0f : 1.0f);
                if (r.getHeight() >= 36)
                {
                    g.setColour (ui::muted);
                    g.setFont (ui::fontCaption());
                    g.drawText (juce::String::fromUTF8 ("右クリックでアサイン"), r,
                                juce::Justification::centred);
                }
            }
        }
        bool anyReal = false;
        for (auto& d : quickButtons) if (! d.empty) anyReal = true;
        if (! anyReal && ! pad)
        {
            g.setColour (ui::muted);
            g.setFont (ui::fontSmall());
            g.drawText (juce::String::fromUTF8 ("FX+で項目を選んで「表/PADへ出す」を押すと、ここにボタンが出ます"),
                        grid.reduced (8), juce::Justification::centred);
            return;
        }
        int visual = 0;
        for (int i = 0; i < (int) quickButtons.size(); ++i)
        {
            const auto& def = quickButtons[(size_t) i];
            if (def.empty) continue;
            const auto r = quickButtonRect (bounds, pad ? i : visual++, pad);
            int total = 0, onCount = 0;
            quickCounts (def, total, onCount);
            // 点灯色はボタンごとの色（0=初期の青）。消灯は同じ色を暗くして見分けを付ける
            const auto lit = def.colourArgb != 0 ? juce::Colour (def.colourArgb)
                                                 : ui::buttonOn;
            const auto dark = def.colourArgb != 0 ? lit.withMultipliedBrightness (0.32f)
                                                  : ui::button.withMultipliedBrightness (0.72f);
            const bool isOn = total > 0 && onCount == total;
            const bool halfOn = total > 0 && onCount > 0 && onCount < total;
            const auto rf = r.toFloat();
            // 影→グラデーション→上端ハイライト(v0.38)。点灯は明るく、
            // 消灯は沈めて、ON/OFFの差をはっきりさせる。
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (rf.translated (0.0f, 2.0f), 10.0f);
            const auto baseCol = total == 0 ? ui::inset : isOn ? lit : dark;
            juce::ColourGradient qGrad (baseCol.brighter (isOn ? 0.22f : 0.12f),
                                        rf.getX(), rf.getY(),
                                        baseCol.darker (0.18f),
                                        rf.getX(), rf.getBottom(), false);
            g.setGradientFill (qGrad);
            g.fillRoundedRectangle (rf, 10.0f);
            if (halfOn) // グループの一部だけON=左半分だけ点灯
            {
                g.saveState();
                g.reduceClipRegion (r.withWidth (r.getWidth() / 2));
                juce::ColourGradient halfGrad (lit.brighter (0.22f), rf.getX(), rf.getY(),
                                               lit.darker (0.18f), rf.getX(),
                                               rf.getBottom(), false);
                g.setGradientFill (halfGrad);
                g.fillRoundedRectangle (rf, 10.0f);
                g.restoreState();
            }
            g.setColour (juce::Colours::white.withAlpha (isOn ? 0.20f : 0.07f));
            g.fillRoundedRectangle (rf.withHeight (rf.getHeight() * 0.42f)
                                        .reduced (2.0f, 1.5f), 8.0f);
            const bool dragging = pad && padEditMode && i == dragQuickIndex;
            const bool dropHover = pad && padEditMode && dragQuickIndex >= 0
                                   && i == dragHoverQuickIndex && ! dragging;
            const bool mergeChecked = pad && mergeBaseIndex >= 0
                && std::find (mergeSelectedIndices.begin(),
                              mergeSelectedIndices.end(), i)
                       != mergeSelectedIndices.end();
            const bool pressed = i == pressedQuickIndex
                || std::find (remotePressedIndices.begin(),
                              remotePressedIndices.end(), i)
                       != remotePressedIndices.end(); // スマホ押下も表示(v0.38)
            g.setColour (mergeChecked ? ui::green
                         : dropHover ? ui::accent
                         : dragging ? juce::Colours::white
                         : pressed ? ui::yellow
                         : isOn ? lit.brighter (0.5f).withAlpha (0.95f)
                                : lit.withAlpha (0.55f));
            g.drawRoundedRectangle (rf.reduced (1.0f), 10.0f,
                                    (dragging || dropHover || mergeChecked || pressed) ? 3.0f
                                                                       : isOn ? 1.8f : 1.0f);
            const float nameSize = pad ? juce::jlimit (16.0f, 28.0f, r.getHeight() / 3.0f)
                                       : 17.0f; // 表は本文太字段(v0.38)
            g.setColour (juce::Colours::white);
            g.setFont (juce::FontOptions (nameSize, juce::Font::bold));
            g.drawText (def.name, r.withTrimmedBottom (18), juce::Justification::centred);
            juce::String sub;
            if (mergeChecked)
                sub = juce::String::fromUTF8 (i == mergeBaseIndex ? "合成元" : "合成相手");
            else if (dropHover)
                sub = juce::String::fromUTF8 (
                    (def.eqPresetSlotId > 0
                     || (dragQuickIndex >= 0
                         && dragQuickIndex < (int) quickButtons.size()
                         && quickButtons[(size_t) dragQuickIndex].eqPresetSlotId > 0))
                        ? "離すと入れ替え（合成不可）" : "離すと合成／入れ替え");
            else if (dragging) sub = juce::String::fromUTF8 ("ドラッグ中");
            else if (total == 0) sub = juce::String::fromUTF8 ("対象なし（右クリックで編集）");
            else if (def.eqPresetSlotId > 0)
                sub = juce::String::fromUTF8 (isOn ? "EQプリセット（適用中）" : "EQプリセット切替");
            else if (quickIsMomentary (def))
                sub = juce::String::fromUTF8 (quickHasLatch (def)
                    ? "切替＋押している間ON" : "押している間だけON");
            else if (total > 1) sub = juce::String::fromUTF8 ("グループ ×") + juce::String (total)
                                    + (onCount > 0 && onCount < total
                                           ? juce::String::fromUTF8 ("（一部ON）") : juce::String());
            else sub = onCount > 0 ? "ON" : "OFF";
            if (def.hotkey.isNotEmpty()) sub += " [" + def.hotkey + "]"; // v0.36
            g.setFont (ui::fontCaptionBold()); // v0.38
            g.setColour (juce::Colours::white.withAlpha (isOn ? 0.95f : 0.75f));
            g.drawText (sub, r.withTrimmedTop (r.getHeight() - 20), juce::Justification::centred);
            if (mergeChecked) // 右上✅バッジ(v0.64.7)
            {
                const auto badge = juce::Rectangle<float> (
                    rf.getRight() - 30.0f, rf.getY() + 4.0f, 26.0f, 26.0f);
                g.setColour (ui::green);
                g.fillEllipse (badge);
                g.setColour (juce::Colours::white);
                g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
                g.drawText (juce::String::fromUTF8 ("✓"), badge.toNearestInt(),
                            juce::Justification::centred);
            }
        }
    }
    void quickMouseDown (juce::Point<int> pos, juce::Rectangle<int> bounds, bool pad,
                         bool popup, juce::Point<int> screenPos)
    {
        const int index = quickIndexAt (pos, bounds, pad);
        if (pad && mergeBaseIndex >= 0) // 合成相手選択中(v0.64.7)
        {
            if (popup) { cancelMergeSelect(); return; } // 右クリックで中止
            if (index < 0 || index == mergeBaseIndex) return; // 合成元は外せない
            if (quickButtons[(size_t) index].eqPresetSlotId > 0)
            {
                statusLabel.setText (juce::String::fromUTF8 (
                    "EQプリセット切替ボタンは合成できません。別の相手を選んでください"),
                    juce::dontSendNotification);
                return;
            }
            auto it = std::find (mergeSelectedIndices.begin(),
                                 mergeSelectedIndices.end(), index);
            if (it == mergeSelectedIndices.end())
                mergeSelectedIndices.push_back (index);
            else
                mergeSelectedIndices.erase (it);
            refreshQuick();
            if (syncPadUi) syncPadUi(); // 合成ボタンの有効/無効を追随
            return;
        }
        if (index < 0)
        {   // PADの空きマスを右クリック→アサイン先FXを選ぶ
            if (pad && popup)
            {
                const int cell = quickCellAt (pos, bounds);
                if (cell >= 0) showPadAssignMenu (cell, screenPos);
            }
            return;
        }
        if (popup) { showQuickMenu (index, screenPos, pad); return; }
        if (pad && padEditMode)
        {   // 配置編集(v0.64.7): 空きへ離すと移動、ボタンへ重ねて
            // 離すと合成／入れ替えを選ぶ。即入れ替えはしない。
            dragQuickIndex = index; dragHoverQuickIndex = index; return;
        }
        const auto& def = quickButtons[(size_t) index];
        int total = 0, onCount = 0;
        quickCounts (def, total, onCount);
        if (total == 0) return;
        if (def.eqPresetSlotId > 0) // EQプリセット切替(v0.64.2)
        {
            if (auto* slot = slotById (def.eqPresetSlotId))
                applyEqPresetByName (*slot, def.eqPresetName);
            refreshQuick();
            return;
        }
        if (quickIsMomentary (def))
        {
            setQuickTargets (def, true, true); // アンラッチ分は押している間ON
            toggleQuickLatchTargets (def);     // ラッチ分は押下でトグル(v0.64.7)
            pressedQuickIndex = index;
        }
        else
            setQuickTargets (def, ! (onCount == total)); // 全部ONならOFF、それ以外は全部ON
        refreshQuick();
    }
    void quickMouseDrag (juce::Point<int> pos, juce::Rectangle<int> bounds, bool pad)
    {
        if (! pad || ! padEditMode) return;
        if (dragQuickIndex < 0 || dragQuickIndex >= (int) quickButtons.size()) return;
        const int target = quickCellAt (pos, bounds);
        if (target == dragHoverQuickIndex) return;
        dragHoverQuickIndex = target; // 重ね先だけ示し、離すまで動かさない
        refreshQuick();
    }
    // 合成／入れ替えでボタン定義が動く前に、対象2つのアンラッチ押下を
    // 安全に解除する。押下中indexが別ボタンへずれて解除漏れになるのを防ぐ。
    void releaseQuickPairForRearrange (int a, int b)
    {
        // 第三のボタンで押している最中の同じFXはOFFにしない(v0.64.7監査)
        std::vector<int> heldIds;
        auto collectHeld = [this, a, b, &heldIds] (int idx)
        {
            if (idx == a || idx == b || idx < 0
                || idx >= (int) quickButtons.size()) return;
            for (int id : quickButtons[(size_t) idx].targetIds)
                heldIds.push_back (id);
        };
        collectHeld (pressedQuickIndex);
        for (int idx : pressedHotkeyIndices) collectHeld (idx);
        for (int idx : remotePressedIndices) collectHeld (idx);
        for (int idx : { a, b })
            if (idx >= 0 && idx < (int) quickButtons.size()
                && ! quickButtons[(size_t) idx].empty)
                for (int id : quickButtons[(size_t) idx].targetIds)
                    if (std::find (heldIds.begin(), heldIds.end(), id) == heldIds.end())
                        if (auto* slot = slotById (id);
                            slot != nullptr && slot->momentary.load())
                            slot->setBypassed (true);
        if (hotkeyCaptureTarget == 3
            && (hotkeyCaptureQuickIndex == a || hotkeyCaptureQuickIndex == b))
        { hotkeyCaptureTarget = -1; hotkeyCaptureQuickIndex = -1; }
        if (pressedQuickIndex == a || pressedQuickIndex == b)
            pressedQuickIndex = -1;
        auto eraseIdx = [a, b] (std::vector<int>& v)
        { v.erase (std::remove_if (v.begin(), v.end(),
                                   [a, b] (int i) { return i == a || i == b; }),
                   v.end()); };
        eraseIdx (pressedHotkeyIndices);
        eraseIdx (remotePressedIndices);
        // スマホ側の押下時刻も同じindexなので一緒に外す
        for (auto it = remotePressedAtMs.begin(); it != remotePressedAtMs.end();)
            if (it->first == a || it->first == b) it = remotePressedAtMs.erase (it);
            else ++it;
    }
    // PAD合成(v0.64.7): sourcesをtargetへ吸収し、1ボタンで対象FX全部を
    // 同時にON/OFFする。名前・色・ホットキーは合成元(target)を土台にし、
    // ホットキーが無い時だけ相手側の最初のものを引き継ぐ。相手のマスは空き。
    void mergeQuickButtonsMulti (int target, std::vector<int> sources)
    {
        if (target < 0 || target >= (int) quickButtons.size()) return;
        sources.erase (std::remove_if (sources.begin(), sources.end(),
                                       [this, target] (int i)
                                       { return i < 0 || i == target
                                                || i >= (int) quickButtons.size()
                                                || quickButtons[(size_t) i].empty
                                                || quickButtons[(size_t) i].eqPresetSlotId > 0; }),
                       sources.end());
        std::sort (sources.begin(), sources.end());
        sources.erase (std::unique (sources.begin(), sources.end()), sources.end());
        auto& dst = quickButtons[(size_t) target];
        if (sources.empty() || dst.empty || dst.eqPresetSlotId > 0)
        {
            statusLabel.setText (juce::String::fromUTF8 ("合成できる相手がありませんでした"),
                                 juce::dontSendNotification);
            refreshQuick();
            return;
        }
        for (int srcIdx : sources) releaseQuickPairForRearrange (target, srcIdx);
        quickEditWindow.reset(); // indexが指す中身が変わるため閉じる
        juce::String mergedName = dst.name;
        int droppedHotkeys = 0;
        for (int srcIdx : sources)
        {
            auto& src = quickButtons[(size_t) srcIdx];
            for (int id : src.targetIds)
                if (std::find (dst.targetIds.begin(), dst.targetIds.end(), id)
                        == dst.targetIds.end())
                    dst.targetIds.push_back (id);
            mergedName += juce::String::fromUTF8 ("＋") + src.name;
            if (dst.hotkey.isEmpty()) dst.hotkey = src.hotkey;
            else if (src.hotkey.isNotEmpty() && src.hotkey != dst.hotkey)
                ++droppedHotkeys;
        }
        const bool nameTruncated = mergedName.length() > 48;
        if (nameTruncated) mergedName = mergedName.substring (0, 48);
        dst.name = mergedName;
        const auto msg = juce::String::fromUTF8 ("PAD合成しました:「") + dst.name
            + juce::String::fromUTF8 ("」（押すと対象FX ")
            + juce::String ((int) dst.targetIds.size())
            + juce::String::fromUTF8 ("個が同時にON/OFF。分ける時は右クリック→編集で対象を外す）")
            + (droppedHotkeys > 0
                   ? juce::String::fromUTF8 (" ※相手側ホットキーは合成元のものを優先しました")
                   : juce::String())
            + (nameTruncated ? juce::String::fromUTF8 (" ※名前は短縮しました")
                             : juce::String());
        for (int srcIdx : sources)
        { QuickButtonDef hole; hole.empty = true; quickButtons[(size_t) srcIdx] = hole; }
        trimTrailingEmptyQuick();
        statusLabel.setText (msg, juce::dontSendNotification);
        refreshQuick();
        saveAutosaveNow();
    }
    void mergeQuickButtons (int target, int dragged)
    { mergeQuickButtonsMulti (target, { dragged }); }
    // 右クリック合成(v0.64.7): 合成元を決めてPADで相手を✅選択する。
    void beginMergeSelect (int index)
    {
        if (index < 0 || index >= (int) quickButtons.size()
            || quickButtons[(size_t) index].empty
            || quickButtons[(size_t) index].eqPresetSlotId > 0) return;
        padEditMode = false;
        dragQuickIndex = -1; dragHoverQuickIndex = -1;
        quickEditWindow.reset(); // 選択中に定義を変えられないようにする
        mergeBaseIndex = index;
        mergeSelectedIndices = { index };
        statusLabel.setText (juce::String::fromUTF8 ("どれと併せますか？ PADで相手をタップして✅を付け、上部の「合成する」を押してください（右クリックで中止）"),
                             juce::dontSendNotification);
        refreshQuick();
        if (syncPadUi) syncPadUi();
    }
    void cancelMergeSelect()
    {
        if (mergeBaseIndex < 0) { if (syncPadUi) syncPadUi(); return; }
        mergeBaseIndex = -1;
        mergeSelectedIndices.clear();
        statusLabel.setText (juce::String::fromUTF8 ("PAD合成を中止しました"),
                             juce::dontSendNotification);
        refreshQuick();
        if (syncPadUi) syncPadUi();
    }
    void confirmMergeSelect()
    {
        if (mergeBaseIndex < 0) return;
        const int base = mergeBaseIndex;
        std::vector<int> sources;
        for (int i : mergeSelectedIndices) if (i != base) sources.push_back (i);
        mergeBaseIndex = -1;
        mergeSelectedIndices.clear();
        if (syncPadUi) syncPadUi();
        mergeQuickButtonsMulti (base, sources);
    }
    void swapQuickButtons (int a, int b)
    {
        if (a < 0 || b < 0 || a == b
            || a >= (int) quickButtons.size()
            || b >= (int) quickButtons.size()) return;
        releaseQuickPairForRearrange (a, b);
        quickEditWindow.reset();
        std::swap (quickButtons[(size_t) a], quickButtons[(size_t) b]);
        trimTrailingEmptyQuick();
        statusLabel.setText (juce::String::fromUTF8 ("PADの位置を入れ替えました"),
                             juce::dontSendNotification);
        refreshQuick();
        saveAutosaveNow();
    }
    // ボタンへ重ねて離した時の選択(v0.64.7)。キャンセル／メニュー外
    // クリックでは何も変えない。
    void showQuickDropMenu (int target, int dragged, juce::Point<int> screenPos)
    {
        if (target < 0 || dragged < 0 || target == dragged
            || target >= (int) quickButtons.size()
            || dragged >= (int) quickButtons.size()) return;
        const auto& dst = quickButtons[(size_t) target];
        const auto& src = quickButtons[(size_t) dragged];
        const bool canMerge = ! dst.empty && ! src.empty
                              && dst.eqPresetSlotId == 0 && src.eqPresetSlotId == 0;
        juce::PopupMenu menu;
        menu.addSectionHeader (juce::String::fromUTF8 ("「") + src.name
                               + juce::String::fromUTF8 ("」を「") + dst.name
                               + juce::String::fromUTF8 ("」へ重ねました"));
        menu.addItem (1, canMerge
            ? juce::String::fromUTF8 ("合成する（1ボタンで両方のFXを同時ON/OFF）")
            : juce::String::fromUTF8 ("合成できない（EQプリセット切替ボタンを含む）"),
            canMerge);
        menu.addItem (2, juce::String::fromUTF8 ("入れ替え（位置だけ交換）"));
        menu.addItem (3, juce::String::fromUTF8 ("キャンセル"));
        menu.showMenuAsync (juce::PopupMenu::Options()
                                .withTargetScreenArea ({ screenPos.x, screenPos.y, 1, 1 }),
                            [this, target, dragged,
                             dstName = dst.name, srcName = src.name] (int result)
                            {
                                // 表示中に定義が入れ替わっていたら誤操作防止で中止
                                if (target >= (int) quickButtons.size()
                                    || dragged >= (int) quickButtons.size()
                                    || quickButtons[(size_t) target].name != dstName
                                    || quickButtons[(size_t) dragged].name != srcName)
                                    return;
                                if (result == 1) mergeQuickButtons (target, dragged);
                                else if (result == 2) swapQuickButtons (target, dragged);
                            });
    }
    void quickMouseUp (juce::Point<int> pos, juce::Rectangle<int> bounds, bool pad,
                       juce::Point<int> screenPos)
    {
        const int idx = pressedQuickIndex;
        pressedQuickIndex = -1;
        if (idx >= 0) releaseQuickMomentary (idx, 0);
        const int dragged = dragQuickIndex;
        dragQuickIndex = -1;
        dragHoverQuickIndex = -1;
        if (pad && padEditMode && dragged >= 0
            && dragged < (int) quickButtons.size()
            && ! quickButtons[(size_t) dragged].empty)
        {
            const int target = quickCellAt (pos, bounds);
            if (target >= 0 && target != dragged)
            {
                while ((int) quickButtons.size() <= target)
                { QuickButtonDef hole; hole.empty = true; quickButtons.push_back (hole); }
                if (quickButtons[(size_t) target].empty)
                    swapQuickButtons (dragged, target); // 空きマスへ移動
                else
                {
                    refreshQuick(); // ドラッグ表示を消してから選択を出す
                    showQuickDropMenu (target, dragged, screenPos);
                    return;
                }
            }
        }
        trimTrailingEmptyQuick();
        refreshQuick();
    }
    void quickMouseUp()
    {
        const int idx = pressedQuickIndex;
        pressedQuickIndex = -1;
        // スマホ/キーで押している間はOFFにしない(v0.38.1)
        if (idx >= 0) releaseQuickMomentary (idx, 0);
        dragQuickIndex = -1;
        dragHoverQuickIndex = -1;
        trimTrailingEmptyQuick();
        refreshQuick();
    }
    void showQuickMenu (int index, juce::Point<int> screenPos, bool pad = false)
    {
        dragQuickIndex = -1; dragHoverQuickIndex = -1; // 掴んだまま右クリックの残留防止
        if (mergeBaseIndex >= 0) cancelMergeSelect(); // 表側操作で選択中定義を変えない
        juce::PopupMenu menu;
        menu.addItem (1, juce::String::fromUTF8 ("編集（名前・対象・色）"));
        menu.addItem (2, juce::String::fromUTF8 ("削除"));
        {   // ホットキー(v0.36)
            const auto& hk = quickButtons[(size_t) index].hotkey;
            menu.addItem (4, hk.isEmpty()
                ? juce::String::fromUTF8 ("ホットキーを割り当て")
                : juce::String::fromUTF8 ("ホットキーを変更（現在 ") + hk + ")");
            if (hk.isNotEmpty())
                menu.addItem (5, juce::String::fromUTF8 ("ホットキーを解除"));
        }
        if (pad)
        {
            const bool canMerge = quickButtons[(size_t) index].eqPresetSlotId == 0;
            menu.addItem (6, canMerge
                ? juce::String::fromUTF8 ("合成する（相手をPADで選ぶ）")
                : juce::String::fromUTF8 ("合成できない（EQプリセット切替ボタン）"),
                canMerge);
            menu.addItem (3, juce::String::fromUTF8 ("位置変更（ドラッグで移動・重ねて合成）"), true, padEditMode);
        }
        menu.showMenuAsync (juce::PopupMenu::Options()
                                .withTargetScreenArea ({ screenPos.x, screenPos.y, 1, 1 }),
                            [this, index] (int result)
                            {
                                if (index < 0 || index >= (int) quickButtons.size()) return;
                                if (result == 6) beginMergeSelect (index);
                                else if (result == 1) openQuickEdit (index);
                                else if (result == 4)
                                { hotkeyCaptureQuickIndex = index; beginHotkeyCapture (3); }
                                else if (result == 5)
                                { quickButtons[(size_t) index].hotkey.clear(); refreshQuick(); }
                                else if (result == 3)
                                {
                                    padEditMode = ! padEditMode; // 再度クリックでロック
                                    dragQuickIndex = -1; dragHoverQuickIndex = -1;
                                    refreshQuick();
                                }
                                else if (result == 2)
                                {
                                    mergeBaseIndex = -1; mergeSelectedIndices.clear();
                                    releaseQuickPairForRearrange (index, index);
                                    quickEditWindow.reset();
                                    dragQuickIndex = -1; dragHoverQuickIndex = -1;
                                    quickButtons.erase (quickButtons.begin() + index);
                                    auto shiftDown = [index] (int& v)
                                    { if (v > index) --v; };
                                    shiftDown (pressedQuickIndex);
                                    for (int& v : pressedHotkeyIndices) shiftDown (v);
                                    for (int& v : remotePressedIndices) shiftDown (v);
                                    std::map<int, juce::int64> shiftedAt;
                                    for (auto& kv : remotePressedAtMs)
                                        shiftedAt[kv.first > index ? kv.first - 1
                                                                   : kv.first] = kv.second;
                                    remotePressedAtMs = std::move (shiftedAt);
                                    trimTrailingEmptyQuick();
                                    refreshQuick();
                                    if (syncPadUi) syncPadUi();
                                }
                            });
    }
    void trimTrailingEmptyQuick()
    {
        while (! quickButtons.empty() && quickButtons.back().empty)
            quickButtons.pop_back();
    }
    // PAD空きマスへのアサイン。既に単独ボタン化済みのFXはそのボタンをこのマスへ移動する
    void assignQuickToCell (int cell, int slotId)
    {
        auto* slot = slotById (slotId);
        if (slot == nullptr || cell < 0) return;
        const auto groupIds = linkedSlotIds (slotId); // 連携全部で1ボタン(v0.64.8)
        int existing = -1;
        for (int i = 0; i < (int) quickButtons.size(); ++i)
            if (! quickButtons[(size_t) i].empty
                && quickButtons[(size_t) i].eqPresetSlotId == 0
                && quickButtons[(size_t) i].targetIds.size() == groupIds.size()
                && std::all_of (groupIds.begin(), groupIds.end(),
                                [&] (int id) {
                                    return std::find (
                                        quickButtons[(size_t) i].targetIds.begin(),
                                        quickButtons[(size_t) i].targetIds.end(),
                                        id) != quickButtons[(size_t) i].targetIds.end();
                                }))
                existing = i;
        if (existing == cell) return;
        while ((int) quickButtons.size() <= cell)
        { QuickButtonDef hole; hole.empty = true; quickButtons.push_back (hole); }
        if (! quickButtons[(size_t) cell].empty) return; // 念のため: 埋まっていたら何もしない
        if (existing >= 0)
            swapQuickButtons (existing, cell); // 押下中index等の後始末込み
        else
        {
            juce::String name = slot->displayName();
            const juce::String prefix = juce::String::fromUTF8 ("標準: ");
            if (name.startsWith (prefix)) name = name.substring (prefix.length());
            name += slotTargetSuffix (slotId);
            quickButtons[(size_t) cell] = { name, groupIds };
        }
        trimTrailingEmptyQuick();
        statusLabel.setText (juce::String::fromUTF8 ("クイックボタン「")
                                 + quickButtons[(size_t) juce::jmin (cell, (int) quickButtons.size() - 1)].name
                                 + juce::String::fromUTF8 ("」をこのマスにアサインしました（右クリックで編集・削除）"),
                             juce::dontSendNotification);
        refreshQuick();
    }
    void showPadAssignMenu (int cell, juce::Point<int> screenPos)
    {
        juce::PopupMenu menu;
        menu.addSectionHeader (juce::String::fromUTF8 ("このマスにアサイン"));
        for (int c = 0; c < channelCount(); ++c)
        {
            juce::PopupMenu sub;
            bool anyFx = false;
            std::set<int> seenLinks; // 連携コピーは1行だけ出す(v0.64.8)
            for (int target = 0; target < 4; ++target)
            for (auto& slot : chainOf (channels[(size_t) c], target))
            {
                if (slot->linkId > 0 && ! seenLinks.insert (slot->linkId).second)
                    continue;
                anyFx = true;
                const auto groupIds = linkedSlotIds (slot->id);
                bool already = false;
                for (auto& d : quickButtons)
                    if (! d.empty && d.eqPresetSlotId == 0
                        && d.targetIds.size() == groupIds.size()
                        && std::all_of (groupIds.begin(), groupIds.end(),
                                        [&] (int id) {
                                            return std::find (d.targetIds.begin(),
                                                              d.targetIds.end(), id)
                                                   != d.targetIds.end();
                                        }))
                        already = true;
                sub.addItem (slot->id,
                             "[" + (target == 0 ? fxTargetName (0)
                                                : destinationMaskName (
                                                      slotDestinationMask (slot->id)))
                                 + "] " + slot->displayName()
                                 + (already ? juce::String::fromUTF8 ("（ボタン済み→ここへ移動）")
                                            : juce::String()));
            }
            if (! anyFx)
                sub.addItem (0, juce::String::fromUTF8 ("（FXなし）"), false);
            menu.addSubMenu (channels[(size_t) c].nameEditor.getText(), sub);
        }
        menu.showMenuAsync (juce::PopupMenu::Options()
                                .withTargetScreenArea ({ screenPos.x, screenPos.y, 1, 1 }),
                            [this, cell] (int result)
                            { if (result > 0) assignQuickToCell (cell, result); });
    }
    // 表/PADへ出す(v0.64.5): FX+一覧・エフェクト窓のどちらからでも
    // 同じ経路。既に単独ボタンがある時は重複させず、その旨を返す。
    juce::String addQuickForSlot (int slotId)
    {
        auto* slot = slotById (slotId);
        if (slot == nullptr)
            return juce::String::fromUTF8 ("対象のFXが見つかりません");
        const auto groupIds = linkedSlotIds (slotId); // 連携全部で1ボタン(v0.64.8)
        for (auto& d : quickButtons)
            if (! d.empty && d.eqPresetSlotId == 0
                && ! d.targetIds.empty()
                && d.targetIds.size() < groupIds.size()
                && std::all_of (d.targetIds.begin(), d.targetIds.end(),
                                [&] (int id) {
                                    return std::find (groupIds.begin(),
                                                      groupIds.end(), id)
                                           != groupIds.end();
                                }))
            {
                // 一部だけ対象の既存ボタンを全体対象へ広げる(v0.64.8監査)
                d.targetIds = groupIds;
                const auto msg = juce::String::fromUTF8 ("「") + d.name
                    + juce::String::fromUTF8 ("」を全ての行き先対象にしました");
                statusLabel.setText (msg, juce::dontSendNotification);
                refreshQuick();
                saveAutosaveNow();
                return msg;
            }
        for (auto& d : quickButtons)
            if (! d.empty && d.eqPresetSlotId == 0
                && d.targetIds.size() == groupIds.size()
                && std::all_of (groupIds.begin(), groupIds.end(),
                                [&] (int id) {
                                    return std::find (d.targetIds.begin(),
                                                      d.targetIds.end(), id)
                                           != d.targetIds.end();
                                }))
            {
                const auto msg = juce::String::fromUTF8 ("「") + d.name
                    + juce::String::fromUTF8 ("」は既に表/PADに出ています");
                statusLabel.setText (msg, juce::dontSendNotification);
                return msg;
            }
        juce::String name = slot->displayName();
        const juce::String prefix = juce::String::fromUTF8 ("標準: ");
        if (name.startsWith (prefix)) name = name.substring (prefix.length());
        name += slotTargetSuffix (slotId);
        quickButtons.push_back ({ name, groupIds });
        const auto msg = juce::String::fromUTF8 ("クイックボタン「") + name
            + juce::String::fromUTF8 ("」を表/PADへ出しました（右クリックで編集・削除）");
        statusLabel.setText (msg, juce::dontSendNotification);
        refreshQuick();
        saveAutosaveNow();
        return msg;
    }
    void addQuickFromSelected()
    {
        auto* slot = selectedSlot();
        if (slot == nullptr)
        {
            statusLabel.setText (juce::String::fromUTF8 ("表/PADへ出すFXを一覧で選んでください"),
                                 juce::dontSendNotification);
            return;
        }
        addQuickForSlot (slot->id);
    }
    void closeQuickEdit()
    {
        if (quickEditWindow != nullptr) quickEditWindow->setVisible (false);
    }
    void openQuickEdit (int index)
    {
        if (index < 0 || index >= (int) quickButtons.size()) return;
        struct Content : public juce::Component
        {
            MainComponent& owner;
            int index;
            juce::Label nameLabel, hintLabel, colourLabel;
            juce::TextEditor nameEditor;
            juce::ComboBox colourBox;
            std::vector<std::unique_ptr<juce::ToggleButton>> toggles;
            std::vector<std::vector<int>> idGroups; // 連携コピーは1行(v0.64.8)
            juce::TextButton saveButton { juce::String::fromUTF8 ("保存") };
            juce::TextButton cancelButton { juce::String::fromUTF8 ("キャンセル") };
            Content (MainComponent& o, int idx) : owner (o), index (idx)
            {
                nameLabel.setText (juce::String::fromUTF8 ("名前"), juce::dontSendNotification);
                addAndMakeVisible (nameLabel);
                styleSingleLineEditor (nameEditor, ui::fontBodyBold()); // v0.40
                nameEditor.setText (owner.quickButtons[(size_t) index].name, false);
                addAndMakeVisible (nameEditor);
                colourLabel.setText (juce::String::fromUTF8 ("ボタン色"), juce::dontSendNotification);
                addAndMakeVisible (colourLabel);
                {
                    int selectedId = 1;
                    const auto cur = owner.quickButtons[(size_t) index].colourArgb;
                    for (int i = 0; i < (int) (sizeof (quickColourPresets) / sizeof (quickColourPresets[0])); ++i)
                    {
                        colourBox.addItem (juce::String::fromUTF8 (quickColourPresets[i].name), i + 1);
                        if (quickColourPresets[i].argb == cur) selectedId = i + 1;
                    }
                    colourBox.setSelectedId (selectedId, juce::dontSendNotification);
                }
                addAndMakeVisible (colourBox);
                hintLabel.setText (owner.quickButtons[(size_t) index].eqPresetSlotId > 0
                                       ? juce::String::fromUTF8 ("EQプリセット切替ボタンです（対象のEQを外すと通常のON/OFFに戻ります）")
                                       : juce::String::fromUTF8 ("対象FX（複数選ぶとグループON/OFF）"),
                                   juce::dontSendNotification);
                addAndMakeVisible (hintLabel);
                std::set<int> seenLinks;
                for (int c = 0; c < owner.channelCount(); ++c)
                for (int target = 0; target < 4; ++target)
                for (auto& slot : owner.chainOf (owner.channels[(size_t) c], target))
                {
                    if (slot->linkId > 0
                        && ! seenLinks.insert (slot->linkId).second)
                        continue; // 連携コピーは代表1行だけ(v0.64.8)
                    auto t = std::make_unique<juce::ToggleButton> (
                        "[" + owner.channels[(size_t) c].nameEditor.getText()
                        + " / " + (target == 0 ? owner.fxTargetName (0)
                                               : owner.destinationMaskName (
                                                     owner.slotDestinationMask (slot->id)))
                        + "] " + slot->displayName());
                    const auto& targets = owner.quickButtons[(size_t) index].targetIds;
                    const auto groupIds = owner.linkedSlotIds (slot->id);
                    t->setToggleState (
                        std::any_of (groupIds.begin(), groupIds.end(),
                                     [&] (int id) {
                                         return std::find (targets.begin(),
                                                           targets.end(), id)
                                                != targets.end();
                                     }),
                        juce::dontSendNotification);
                    addAndMakeVisible (*t);
                    toggles.push_back (std::move (t));
                    idGroups.push_back (groupIds);
                }
                saveButton.onClick = [this]
                {
                    if (index < 0 || index >= (int) owner.quickButtons.size())
                    { owner.closeQuickEdit(); return; }
                    std::vector<int> chosen;
                    for (size_t i = 0; i < toggles.size(); ++i)
                        if (toggles[i]->getToggleState())
                            for (int id : idGroups[i]) chosen.push_back (id);
                    // 保持中VSTへの仮IDは編集で落とさない(v0.29.1)
                    for (int id : owner.quickButtons[(size_t) index].targetIds)
                        if (id < 0) chosen.push_back (id);
                    if (chosen.empty()
                        && owner.quickButtons[(size_t) index].eqPresetSlotId == 0)
                    {
                        hintLabel.setText (juce::String::fromUTF8 ("対象を1つ以上選んでください"),
                                           juce::dontSendNotification);
                        return;
                    }
                    const auto name = nameEditor.getText().trim();
                    if (name.isNotEmpty()) owner.quickButtons[(size_t) index].name = name;
                    owner.quickButtons[(size_t) index].targetIds = chosen;
                    // EQプリセット切替は対象EQが残っている時だけ維持(v0.64.2)。
                    // EQ自体が消えている場合も通常ボタンへ戻せるようにする。
                    if (owner.quickButtons[(size_t) index].eqPresetSlotId > 0
                        && (owner.slotById (owner.quickButtons[(size_t) index].eqPresetSlotId) == nullptr
                            || std::find (chosen.begin(), chosen.end(),
                                          owner.quickButtons[(size_t) index].eqPresetSlotId)
                                   == chosen.end()))
                    {
                        owner.quickButtons[(size_t) index].eqPresetSlotId = 0;
                        owner.quickButtons[(size_t) index].eqPresetName.clear();
                    }
                    {
                        const int cid = juce::jlimit (1, (int) (sizeof (quickColourPresets)
                                                                 / sizeof (quickColourPresets[0])),
                                                      colourBox.getSelectedId());
                        owner.quickButtons[(size_t) index].colourArgb = quickColourPresets[cid - 1].argb;
                    }
                    owner.refreshQuick();
                    owner.closeQuickEdit();
                };
                cancelButton.onClick = [this] { owner.closeQuickEdit(); };
                addAndMakeVisible (saveButton);
                addAndMakeVisible (cancelButton);
                const int rows = toggles.size() > 8
                    ? (int) ((toggles.size() + 1) / 2) : (int) toggles.size();
                setWantsKeyboardFocus (true); // 編集窓でもホットキー(v0.36.1)
                addKeyListener (&owner);
                setSize (460, 190 + juce::jmax (1, rows) * 30);
            }
            void resized() override
            {
                auto area = getLocalBounds().reduced (12);
                auto r = area.removeFromTop (32);
                nameLabel.setBounds (r.removeFromLeft (60));
                nameEditor.setBounds (r);
                auto cr = area.removeFromTop (32);
                colourLabel.setBounds (cr.removeFromLeft (60));
                colourBox.setBounds (cr.removeFromLeft (180));
                hintLabel.setBounds (area.removeFromTop (26));
                const bool twoCol = toggles.size() > 8;
                const int colW = twoCol ? area.getWidth() / 2 : area.getWidth();
                for (size_t i = 0; i < toggles.size(); ++i)
                {
                    const int col = twoCol ? (int) (i % 2) : 0;
                    const int row = twoCol ? (int) (i / 2) : (int) i;
                    toggles[i]->setBounds (area.getX() + col * colW, area.getY() + row * 30,
                                           colW, 28);
                }
                auto br = area.removeFromBottom (36);
                saveButton.setBounds (br.removeFromLeft (120));
                cancelButton.setBounds (br.removeFromLeft (120));
            }
        };
        struct Win : public juce::DocumentWindow
        {
            Win (MainComponent& o, int idx)
                : DocumentWindow (juce::String::fromUTF8 ("クイックボタン編集") + MainComponent::versionSuffix(),
                                  ui::bg, DocumentWindow::closeButton)
            {
                setUsingNativeTitleBar (true);
                setContentOwned (new Content (o, idx), true);
                centreWithSize (getWidth(), getHeight());
                setVisible (true);
            }
            void closeButtonPressed() override { setVisible (false); }
        };
        quickEditWindow = std::make_unique<Win> (*this, index);
    }
    void setPadAlwaysOnTop (bool on)
    {
        padAlwaysOnTop = on;
        if (padWindow != nullptr) padWindow->setAlwaysOnTop (on);
    }
    void openPadWindow()
    {
        padEditMode = false; // 開いた時はロック状態（押下でON/OFFできる）
        mergeBaseIndex = -1; mergeSelectedIndices.clear(); // 合成選択も持ち越さない
        dragQuickIndex = -1; dragHoverQuickIndex = -1; // ドラッグ残留防止(v0.64.7監査)
        if (padWindow != nullptr) // 開いているPAD窓は作り直さず前に出す（位置・大きさを保持）
        {
            if (syncPadUi) syncPadUi(); // プロファイル切替後の表示ずれ防止(v0.29.1)
            padWindow->setVisible (true); padWindow->toFront (true); return;
        }
        struct PadContent : public juce::Component
        {
            MainComponent& owner;
            juce::Label colLabel, rowLabel;
            juce::ComboBox colBox, rowBox;
            juce::ToggleButton topToggle { juce::String::fromUTF8 ("常に手前") };
            juce::TextButton mergeButton { juce::String::fromUTF8 ("合成する") };
            juce::TextButton mergeCancelButton { juce::String::fromUTF8 ("中止") };
            juce::Label editLabel;
            juce::Rectangle<int> grid;
            explicit PadContent (MainComponent& o) : owner (o)
            {
                colLabel.setText (juce::String::fromUTF8 ("横"), juce::dontSendNotification);
                addAndMakeVisible (colLabel);
                for (int i = 1; i <= 8; ++i) colBox.addItem (juce::String (i) + juce::String::fromUTF8 ("マス"), i);
                colBox.setSelectedId (owner.padColumns, juce::dontSendNotification);
                colBox.onChange = [this]
                {
                    owner.padColumns = juce::jlimit (1, 8, colBox.getSelectedId());
                    repaint();
                };
                addAndMakeVisible (colBox);
                rowLabel.setText (juce::String::fromUTF8 ("縦"), juce::dontSendNotification);
                addAndMakeVisible (rowLabel);
                for (int i = 1; i <= 8; ++i) rowBox.addItem (juce::String (i) + juce::String::fromUTF8 ("マス"), i);
                rowBox.setSelectedId (owner.padRows, juce::dontSendNotification);
                rowBox.onChange = [this]
                {
                    owner.padRows = juce::jlimit (1, 8, rowBox.getSelectedId());
                    repaint();
                };
                addAndMakeVisible (rowBox);
                topToggle.setToggleState (owner.padAlwaysOnTop, juce::dontSendNotification);
                topToggle.onClick = [this] { owner.setPadAlwaysOnTop (topToggle.getToggleState()); };
                addAndMakeVisible (topToggle);
                editLabel.setText (juce::String::fromUTF8 ("右クリック→位置変更で移動・合成"), juce::dontSendNotification);
                addAndMakeVisible (editLabel);
                mergeButton.onClick = [this] { owner.confirmMergeSelect(); };
                addChildComponent (mergeButton); // 合成選択中だけ出す(v0.64.7)
                mergeCancelButton.onClick = [this] { owner.cancelMergeSelect(); };
                addChildComponent (mergeCancelButton);
                owner.syncPadUi = [this]
                {
                    colBox.setSelectedId (owner.padColumns, juce::dontSendNotification);
                    rowBox.setSelectedId (owner.padRows, juce::dontSendNotification);
                    topToggle.setToggleState (owner.padAlwaysOnTop, juce::dontSendNotification);
                    const bool merging = owner.mergeBaseIndex >= 0;
                    // 狭い窓でも合成ボタンと案内が入るよう、選択中は
                    // マス数・常に手前の操作を隠す(v0.64.7)
                    colLabel.setVisible (! merging); colBox.setVisible (! merging);
                    rowLabel.setVisible (! merging); rowBox.setVisible (! merging);
                    topToggle.setVisible (! merging);
                    mergeButton.setVisible (merging);
                    mergeCancelButton.setVisible (merging);
                    mergeButton.setEnabled (merging
                        && owner.mergeSelectedIndices.size() > 1);
                    resized();
                    repaint();
                };
                setInterceptsMouseClicks (true, true);
                setWantsKeyboardFocus (true); // PAD窓でもホットキー(v0.36)
                addKeyListener (&owner);
                setSize (560, 460);
            }
            void resized() override
            {
                auto area = getLocalBounds().reduced (8);
                auto header = area.removeFromTop (36);
                if (! mergeButton.isVisible())
                {
                    colLabel.setBounds (header.removeFromLeft (28));
                    colBox.setBounds (header.removeFromLeft (76));
                    rowLabel.setBounds (header.removeFromLeft (28));
                    rowBox.setBounds (header.removeFromLeft (76));
                    topToggle.setBounds (header.removeFromLeft (100));
                }
                if (mergeButton.isVisible())
                {
                    mergeCancelButton.setBounds (header.removeFromRight (64).reduced (2, 4));
                    mergeButton.setBounds (header.removeFromRight (96).reduced (2, 4));
                }
                editLabel.setBounds (header);
                grid = area;
            }
            void paint (juce::Graphics& g) override
            {
                { juce::ColourGradient padGrad (ui::bg, 0.0f, 0.0f, ui::bgDeep, 0.0f, (float) getHeight(), false); g.setGradientFill (padGrad); g.fillAll(); }
                const bool overflow = owner.padEffectiveRows() > juce::jlimit (1, 8, owner.padRows);
                editLabel.setText (owner.mergeBaseIndex >= 0
                    ? juce::String::fromUTF8 ("どれと併せますか？ 相手をタップで✅")
                    : overflow
                    ? juce::String::fromUTF8 ("ボタンが多いので縦を自動で")
                          + juce::String (owner.padEffectiveRows())
                          + juce::String::fromUTF8 ("マスに拡張中")
                    : owner.padEditMode
                        ? juce::String::fromUTF8 ("位置変更中（ボタンに重ねて離すと合成／入れ替え）")
                        : juce::String::fromUTF8 ("ロック中（右クリック→位置変更で移動・合成）"),
                    juce::dontSendNotification);
                owner.paintQuickButtons (g, grid, true);
            }
            void mouseDown (const juce::MouseEvent& e) override
            {
                owner.quickMouseDown (e.getPosition(), grid, true,
                                      e.mods.isPopupMenu(), e.getScreenPosition());
            }
            void mouseDrag (const juce::MouseEvent& e) override
            { owner.quickMouseDrag (e.getPosition(), grid, true); }
            void mouseUp (const juce::MouseEvent& e) override
            { owner.quickMouseUp (e.getPosition(), grid, true, e.getScreenPosition()); }
        };
        struct PadWindow : public juce::DocumentWindow
        {
            explicit PadWindow (MainComponent& o)
                : DocumentWindow (juce::String::fromUTF8 ("PAD v")
                                      + juce::JUCEApplication::getInstance()->getApplicationVersion(),
                                  ui::bg, DocumentWindow::closeButton)
            {
                setUsingNativeTitleBar (true);
                setContentOwned (new PadContent (o), true);
                setResizable (true, false); // 角を引っ張るとボタンごと伸縮
                setResizeLimits (430, 260, 1600, 1200); // ヘッダが切れない幅(v0.29.1)
                centreWithSize (getWidth(), getHeight());
                setVisible (true);
            }
            void closeButtonPressed() override { setVisible (false); }
        };
        padWindow = std::make_unique<PadWindow> (*this);
        padWindow->setAlwaysOnTop (padAlwaysOnTop);
    }

    juce::String feedLatencyText (int c)
    {
        const int f = feedForChannel[c].load();
        if (f < 0 || f >= maxChannels) return {};
        if (! feeds[(size_t) f].running.load())
            return juce::String::fromUTF8 (" (停止中)");
        const double inSR = feeds[(size_t) f].sampleRate.load();
        if (inSR <= 0.0) return {};
        // 瞬間値だとパケット到着のたびに大きく振れるので平滑化した値を使う(v0.30.1)
        const double ms = smoothedFeedMs[c] > 0.0 ? smoothedFeedMs[c]
                        : feeds[(size_t) f].fifo.getNumReady() * 1000.0 / inSR;
        return juce::String::fromUTF8 (" (溜まり約") + juce::String (ms, 1) + "ms)";
    }
    // 表プレイヤーのキー操作(v0.41)。長押し対応のためタイマーで見る。
    // 文字入力中・スライダー操作中は矢印を奪わない。スペースは
    // ボタンにフォーカスがある時はボタン側に任せる(二重発火防止)。
    void servicePlayerKeys()
    {
        if (! miniPlayerShown || hotkeyCaptureTarget >= 0
            || ! juce::Process::isForegroundProcess())
        { playerKeySpaceDown = false; return; }
        auto* focused = juce::Component::getCurrentlyFocusedComponent();
        const bool textFocus =
            dynamic_cast<juce::TextEditor*> (focused) != nullptr;
        // フォーカスがスライダーの数値欄(Label)等にあると、キー
        // イベントは親スライダーへ伝播して値も動く(v0.51の不具合:
        // 上下で速度と音量が一緒に動いた)。祖先まで見て判定する。
        // ただし再生用スライダー(速度/音程/音量)は上下を自前で
        // 止めているので、音量だけ効かせるためここでは奪わない。
        bool arrowFocus = false;
        for (auto* c = focused; c != nullptr; c = c->getParentComponent())
        {
            if (dynamic_cast<juce::TextEditor*> (c) != nullptr
                || dynamic_cast<juce::ComboBox*> (c) != nullptr
                || dynamic_cast<juce::ListBox*> (c) != nullptr)
            { arrowFocus = true; break; }
            if (auto* sl = dynamic_cast<juce::Slider*> (c))
            {
                const auto id = sl->getComponentID();
                arrowFocus = id != "playerSpeed" && id != "playerPitch"
                          && id != "playerGain";
                break;
            }
        }
        const bool spaceDown = juce::KeyPress (juce::KeyPress::spaceKey).isCurrentlyDown();
        if (spaceDown && ! playerKeySpaceDown && ! textFocus
            && dynamic_cast<juce::Button*> (focused) == nullptr)
        {
            if (playerPlaying.load()) playerPause(); else playerPlay();
        }
        playerKeySpaceDown = spaceDown;
        if (arrowFocus)
        {
            for (auto& t : playerKeyArrowSince) t = 0;
            return;
        }
        const juce::KeyPress keys[4] = { juce::KeyPress (juce::KeyPress::leftKey),
                                         juce::KeyPress (juce::KeyPress::rightKey),
                                         juce::KeyPress (juce::KeyPress::upKey),
                                         juce::KeyPress (juce::KeyPress::downKey) };
        const auto now = juce::Time::getMillisecondCounter();
        for (int i = 0; i < 4; ++i)
        {
            if (! keys[i].isCurrentlyDown())
            { playerKeyArrowSince[i] = 0; continue; }
            if (playerKeyArrowSince[i] == 0)
            { playerKeyArrowSince[i] = now; playerKeyArrowLast[i] = 0; }
            const bool first = playerKeyArrowLast[i] == 0;
            if (! first && (now - playerKeyArrowSince[i] < 400
                            || now - playerKeyArrowLast[i] < 80))
                continue;
            playerKeyArrowLast[i] = now;
            if (i == 0)      playerSeekSec (playerPositionSec() - 0.5);
            else if (i == 1) playerSeekSec (playerPositionSec() + 0.5);
            else
            {
                const float g = juce::jlimit (0.0f, 1.5f,
                    playerGain.load() + (i == 2 ? 0.01f : -0.01f));
                playerGain.store (g);
                soloStatusLabel.setText (
                    juce::String::fromUTF8 ("再生音量 ")
                        + juce::String (juce::roundToInt (g * 100.0f)),
                    juce::dontSendNotification);
                updateRemoteSnapshot();
            }
        }
    }
    void timerCallback() override
    {
        syncLinkedFx(); // 行き先パターン連携コピーの設定同期(v0.64.8)
        refreshFxDestToggles(); // 選択FXにチェックを追随(v0.64.8)
        {   // VCバス→APO送信の状態表示(v0.61)
            const char* apoTexts[] = {
                "APO送信: OFF",
                "APO送信: APO待ち（Discord等のマイク使用を開始）",
                "APO送信: 送信中（相手にはVCバスの音）",
                "APO送信: 音声待ち（止まると実マイクに戻ります）",
                "APO送信: 別送信側が送信中のため待機",
                "APO送信: エラー（状態を確認してください）",
                "APO送信: Windows以外では使えません" };
            const int apoSt = juce::jlimit (0, 6, apoVcSender.getStatus());
            const auto apoText = juce::String::fromUTF8 (apoTexts[apoSt]);
            if (apoStatusLabel.getText() != apoText)
                apoStatusLabel.setText (apoText, juce::dontSendNotification);
        }
        {   // 配信バス→OBS直結の状態表示(v0.63)
            const char* obsTexts[] = {
                "OBS送信: OFF",
                "OBS送信: 準備中",
                "OBS送信: 送信中（OBS側ソースのメーターで受信確認）",
                "OBS送信: 音声待ち（止まるとOBSは無音）",
                "OBS送信: 別送信側が送信中のため待機",
                "OBS送信: エラー（状態を確認してください）",
                "OBS送信: Windows以外では使えません" };
            const int obsSt = juce::jlimit (0, 6, obsStreamSender.getStatus());
            const auto obsText = juce::String::fromUTF8 (obsTexts[obsSt]);
            if (obsStatusLabel.getText() != obsText)
                obsStatusLabel.setText (obsText, juce::dontSendNotification);
        }
        {   // 再生APO吸収の状態表示(v0.64.10)
            juce::String text;
            if (! renderCapture.isRunning())
                text = juce::String::fromUTF8 (
                    "吸収状態: 未使用（ch入力で「APO吸収」を選ぶと受信開始）");
            else if (renderCapture.getStatus() == RenderApoCapture::statusReceiving)
                text = juce::String::fromUTF8 ("吸収状態: 受信中（対象デバイス ")
                       + juce::String ((int) renderCapture.writerRate())
                       + juce::String::fromUTF8 ("Hz → 48000Hz）");
            else if (renderCapture.getStatus() == RenderApoCapture::statusConflict)
                text = juce::String::fromUTF8 ("吸収状態: 別TVVSMが受信中のため待機");
            else if (renderCapture.getStatus() == RenderApoCapture::statusUnsupported)
                text = juce::String::fromUTF8 ("吸収状態: Windows以外では使えません");
            else
                text = juce::String::fromUTF8 (
                    "吸収状態: APO待ち（導入→PC再起動→ゲーム出力先を対象デバイスへ。"
                    "鳴らない場合はMANUALのログ確認へ）");
            if (renderCaptureStatusLabel.getText() != text)
                renderCaptureStatusLabel.setText (text, juce::dontSendNotification);
            if (renderOwnerChannel >= 0 && renderOwnerChannel < channelCount()
                && renderCapture.isRunning())
            {
                juce::String inputText;
                if (renderCapture.getStatus() == RenderApoCapture::statusReceiving)
                    inputText = juce::String::fromUTF8 ("APO吸収: 受信中 ")
                                + juce::String ((int) renderCapture.writerRate())
                                + juce::String::fromUTF8 ("Hz→48000Hz");
                else if (renderCapture.getStatus() == RenderApoCapture::statusConflict)
                    inputText = juce::String::fromUTF8 ("APO吸収: 別TVVSMが受信中のため待機");
                else
                    inputText = juce::String::fromUTF8 (
                        "APO吸収: APO待ち（導入→PC再起動→ゲーム出力先を対象デバイスへ）");
                if (inputStatus[renderOwnerChannel] != inputText)
                    inputStatus[renderOwnerChannel] = inputText;
            }
        }
        servicePlayerKeys(); // スペース/矢印(v0.41)
        // マウスを離したのにmouseUpが届かなかった場合(Alt+Tab等)の
        // アンラッチ残り防止(v0.38.1)。PAD窓経由の押下も拾う。
        if ((pressedQuickIndex >= 0 || momentarySlotId >= 0 || dragQuickIndex >= 0)
            && ! juce::ModifierKeys::getCurrentModifiersRealtime()
                    .isLeftButtonDown())
        {
            if (dragQuickIndex >= 0 && pressedQuickIndex < 0)
            { dragQuickIndex = -1; dragHoverQuickIndex = -1; refreshQuick(); }
            if (pressedQuickIndex >= 0) quickMouseUp();
            if (auto* slot = slotById (momentarySlotId);
                slot != nullptr && slot->momentary.load())
            { setLinkedBypassed (momentarySlotId, true); chainList.repaint(); }
            momentarySlotId = -1;
        }
        if (playerEnded.exchange (false)) playerHandleEnded(); // 曲終了→次へ(v0.39)
        {   // 下部ミニプレイヤー(v0.40)
            bool hasFileCh = false;
            for (int c = 0; c < channelCount(); ++c)
                if (channels[(size_t) c].fileInput.load()) hasFileCh = true;
            if (hasFileCh != miniPlayerShown)
            {
                miniPlayerShown = hasFileCh;
                for (auto* comp : std::initializer_list<juce::Component*> {
                         &miniTitleLabel, &miniPosLabel, &miniPrevButton,
                         &miniPlayButton, &miniStopButton, &miniNextButton,
                         &miniAButton, &miniBButton, &miniShuffleButton,
                         &miniRepeatButton, &miniOpenButton, &miniSeekBar })
                    comp->setVisible (hasFileCh);
                resized();
                repaint();
            }
            if (miniPlayerShown)
            {
                // 長い曲名はスクロールを繰り返して全文が見えるようにする
                juce::String title = playerLoadedName.isNotEmpty()
                    ? playerLoadedName
                    : juce::String::fromUTF8 ("（曲が選ばれていません。ここへ曲をドラッグ＆ドロップでも追加できます）");
                const int widthChars = juce::jmax (10, miniTitleLabel.getWidth() / 20); // v0.50 拡大分
                if ((int) title.length() > widthChars)
                {
                    const auto padded = title + "   ///   ";
                    const int shift = (miniMarqueeTick / 4)
                                      % (int) padded.length();
                    title = (padded.substring (shift) + padded)
                                .substring (0, widthChars);
                }
                ++miniMarqueeTick;
                if (miniTitleLabel.getText() != title)
                    miniTitleLabel.setText (title, juce::dontSendNotification);
                miniPosLabel.setText (playerTimeText (playerPositionSec())
                                          + " / " + playerTimeText (playerDurationSec()),
                                      juce::dontSendNotification);
                miniPlayButton.setKind (playerPlaying.load()
                    ? PlayerIconButton::Kind::pause
                    : PlayerIconButton::Kind::play);
                {   // 再生バーとA/B・シャッフル・リピート表示(v0.41)
                    const double dur = playerDurationSec();
                    const double pos = playerPositionSec();
                    miniSeekBar.setState (dur > 0.0 ? pos / dur : 0.0,
                        dur > 0.0 && playerLoopA.load() >= 0.0
                            ? playerLoopA.load() / dur : -1.0,
                        dur > 0.0 && playerLoopB.load() >= 0.0
                            ? playerLoopB.load() / dur : -1.0);
                    auto lit = [] (juce::TextButton& b, bool on, juce::Colour c)
                    { b.setColour (juce::TextButton::buttonColourId,
                                   on ? c.darker (0.25f) : ui::button); };
                    lit (miniAButton, playerLoopA.load() >= 0.0, ui::amber);
                    lit (miniBButton, playerLoopB.load() >= 0.0, ui::amber);
                    lit (miniShuffleButton, playerShuffle.load(), ui::accent);
                    const int repMode = playerRepeat.load();
                    lit (miniRepeatButton, repMode != 0, ui::accent);
                    miniRepeatButton.setKind (repMode == 1
                        ? PlayerIconButton::Kind::repeatOne
                        : PlayerIconButton::Kind::repeat); // 1曲/全曲・オフ
                }
            }
        }
        {   // 表のデバイス要約を追随させる(v0.41)
            for (int c = 0; c < channelCount(); ++c)
            {
                auto& ch = channels[(size_t) c];
                const juce::String summary = "ch" + juce::String (c + 1) + ": "
                    + (ch.fileInput.load()
                    ? juce::String::fromUTF8 ("プレイリスト再生")
                    : (ch.desiredName.isEmpty()
                           ? juce::String::fromUTF8 ("メインと同じ")
                           : ch.desiredName)
                          + " / " + ch.inputBox.getText());
                if (ch.deviceSummaryLabel.getText() != summary)
                {
                    ch.deviceSummaryLabel.setText (summary,
                                                   juce::dontSendNotification);
                    ch.deviceSummaryLabel.setTooltip (
                        summary + juce::String::fromUTF8 (
                            "（変更は設定の「入力」タブから）"));
                }
            }
        }
        serviceHotkeys(); // アンラッチ解除・リピート抑止の掃除(v0.36.1)
        pollGlobalHotkeys(); // 全体ホットキー(v0.37、既定OFF)
        if (remoteRunning.load() && (++remoteTick % 8) == 0)
            updateRemoteSnapshot(); // スマホPAD表示の追随(v0.37)
        // スマホのアンラッチ生存確認(v0.38): 生存信号が2秒途絶えたら
        // 離したものとしてOFFへ戻す(通信断・画面ロックで鳴りっぱなし防止)
        if (! remotePressedIndices.empty())
        {
            const auto nowMs = juce::Time::getMillisecondCounter();
            bool changed = false;
            for (int i = (int) remotePressedIndices.size() - 1; i >= 0; --i)
            {
                const int idx = remotePressedIndices[(size_t) i];
                const auto it = remotePressedAtMs.find (idx);
                if (it == remotePressedAtMs.end() || nowMs - it->second > 2000)
                {
                    remotePressedAtMs.erase (idx);
                    remotePressedIndices.erase (remotePressedIndices.begin() + i);
                    // 本体側で押している間はOFFにしない(v0.38.1)
                    releaseQuickMomentary (idx, 2);
                    changed = true;
                }
            }
            if (changed) refreshQuick();
        }
        updateScanProgress(); // 非同期スキャンの進捗(v0.36)
        // 自動保存(v0.28.1): 5秒ごとはVST状態blobを取らない安い変更検知だけ。
        // 変化があった時・終了時・約60秒ごとの定期だけ全保存する。
        // VST窓内のパラメータ変更は最大約60秒遅れて保存される（許容仕様）。
        if (! loadingState)
        {
            ++ticksSinceFullSave;
            if (++autosaveCounter >= 75) // 約5秒ごと（15Hzタイマー）
            {
                autosaveCounter = 0;
                const auto cheap = createStateXml (false, false)->toString();
                if (cheap != lastCheapSignature || ticksSinceFullSave >= 15 * 60)
                    saveAutosaveNow();
            }
        }
        repaint (mainQuickBounds);
        if (padWindow != nullptr && padWindow->isVisible())
            if (auto* c = padWindow->getContentComponent()) c->repaint();
        auto* device = deviceManager.getCurrentAudioDevice();
        if (device == nullptr)
        {
            infoLabel.setText (juce::String::fromUTF8 ("デバイス未選択"), juce::dontSendNotification);
            menuLatencySummary = juce::String::fromUTF8 ("遅延 全体 --ms / ズレ --ms");
            menuLatencySummaryColour = ui::muted;
            // メーターが点灯したまま凍らないよう落として再描画(v0.29.1)
            for (int c = 0; c < channelCount(); ++c)
            {
                channels[(size_t) c].meterPeak.store (
                    channels[(size_t) c].meterPeak.load() * 0.7f);
                stripsContent.repaint (channels[(size_t) c].bounds); // v0.38 中身座標
            }
            return;
        }
        const double sr = device->getCurrentSampleRate();
        const int inLat  = device->getInputLatencyInSamples();
        const int outLat = device->getOutputLatencyInSamples();
        const int nCh = channelCount();
        int plugLatCh[maxChannels] = {};   // 表示用: 共通+バス専用の最大
        int commonLatCh[maxChannels] = {}; // 同期計算用: 共通だけ
        // chainの変更はUIスレッドだけなので、タイマー(UI)ではロック不要。
        // ロックすると音声側がFXを飛ばしてバチッの原因になる。
        // バス専用FXの遅延はそのバスだけ遅れるため、表示は一番遅い
        // 行き先で出し、同期の推定には含めない(v0.64.5。耳だけ重いFXを
        // 挿しても配信/VC側の同期がずれないようにする)。
        for (int c = 0; c < nCh; ++c)
        {
            for (auto& slot : channels[(size_t) c].chain)
                if (! slot->bypassed.load())
                    commonLatCh[c] += slot->latencySamples();
            int busMax = 0;
            for (int b = 0; b < 3; ++b)
            {
                int busLat = 0;
                for (auto& slot : channels[(size_t) c].busChains[(size_t) b])
                    if (! slot->bypassed.load())
                        busLat += slot->latencySamples();
                busMax = juce::jmax (busMax, busLat);
            }
            plugLatCh[c] = commonLatCh[c] + busMax;
        }
        const double inMs  = sr > 0 ? inLat  * 1000.0 / sr : 0.0;
        const double outMs = sr > 0 ? outLat * 1000.0 / sr : 0.0;
        // 合計遅延の警告(v0.28): チャンネルごとに 入力+出力+FX。
        // 別デバイス入力のchはメイン入力遅延を二重に数えず、溜まり分だけを
        // 入力分として数える(v0.28.1。別デバイス自体の入力遅延は申告が取れない分
        // 含まれない)。10ms超で黄色、20ms超で赤。全バスM中のchは色判定から
        // 外す(v0.64.6。どれか1バスでも出ていれば警告対象)。
        double totalMs[maxChannels] = {};
        {
            for (int c = 0; c < nCh; ++c)
            {
                const int f = feedForChannel[c].load();
                const bool external = f >= 0 && f < maxChannels;
                double feedMs = 0.0;
                if (external && feeds[(size_t) f].running.load()
                    && feeds[(size_t) f].sampleRate.load() > 0.0)
                {
                    double instant = feeds[(size_t) f].fifo.getNumReady() * 1000.0
                                         / feeds[(size_t) f].sampleRate.load();
                    // APO吸収(v0.64.10): 共有リング側の溜まりも合算する
                    // (音は共有リング→フィードの順に溜まるため)。
                    if (f == renderOwnerChannel && renderCapture.isRunning())
                        instant += (double) renderCapture.backlogFrames()
                                   * 1000.0 / 48000.0;
                    // パケット単位で届くため瞬間値は振れる。表示と警告色が
                    // ちらつかないよう平滑化する(v0.30.1)。
                    smoothedFeedMs[c] = smoothedFeedMs[c] <= 0.0 ? instant
                                        : smoothedFeedMs[c] * 0.85 + instant * 0.15;
                    feedMs = smoothedFeedMs[c];
                }
                else
                    smoothedFeedMs[c] = 0.0;
                totalMs[c] = (external ? feedMs
                              : channels[(size_t) c].fileInput.load() ? 0.0 : inMs) + outMs // 曲入力は入力遅延なし(v0.39)
                           + (sr > 0 ? plugLatCh[c] * 1000.0 / sr : 0.0);
                // 同期計算用の推定遅延(v0.32)。出力分は全ch共通なので差では消える。
                // バス専用FX分は含めない(v0.64.5)。
                channels[(size_t) c].estLatencyMs.store ((float) (totalMs[c]
                    - (sr > 0 ? (plugLatCh[c] - commonLatCh[c]) * 1000.0 / sr : 0.0)));
                // v0.33: 表示合計には音声同期で意図的に遅らせた量も含める
                // (推定値には含めない。含めると自動同期が発散する)。
                totalMs[c] += channels[(size_t) c].syncAppliedMs.load();
            }
            // メニューバー右端表示(v0.59 たみ指定): 全体遅延と
            // ズレている分の遅延だけ。全体=最大、ズレ=最大-最小。
            // 全バスMでないchで計算し、全ch全バスMなら全chで計算する
            // (v0.64.6)。
            // 色は従来通り10ms超で黄色、20ms超で赤(全バスM中は警告色にしない)。
            double worst = -1.0, best = 1e9;
            for (int c = 0; c < nCh; ++c)
                if (! channels[(size_t) c].allBusMuted())
                {
                    worst = juce::jmax (worst, totalMs[c]);
                    best = juce::jmin (best, totalMs[c]);
                }
            const bool anyAudible = worst >= 0.0;
            if (! anyAudible)
                for (int c = 0; c < nCh; ++c)
                {
                    worst = juce::jmax (worst, totalMs[c]);
                    best = juce::jmin (best, totalMs[c]);
                }
            const double spread = nCh > 1 ? juce::jmax (0.0, worst - best) : 0.0;
            menuLatencySummary = (anyAudible && worst > 10.0
                                      ? juce::String::fromUTF8 ("⚠ ") : juce::String())
                               + juce::String::fromUTF8 ("遅延 全体 ")
                               + juce::String (worst, 1)
                               + juce::String::fromUTF8 ("ms / ズレ ")
                               + juce::String (spread, 1) + "ms";
            menuLatencySummaryColour = ! anyAudible ? ui::muted
                                     : worst > 20.0 ? ui::red
                                     : worst > 10.0 ? ui::yellow
                                                    : ui::muted;
        }
        {
            juce::String fxText, totalText, inputText;
            for (int c = 0; c < nCh; ++c)
            {
                fxText += " ch" + juce::String (c + 1) + " "
                        + juce::String (sr > 0 ? plugLatCh[c] * 1000.0 / sr : 0.0, 2) + "ms";
                totalText += " ch" + juce::String (c + 1) + " "
                           + juce::String (totalMs[c], 2) + "ms";
                inputText += (c == 0 ? juce::String ("\n") : juce::String (" / "))
                           + "ch" + juce::String (c + 1) + ": " + inputStatus[c]
                           + feedLatencyText (c);
            }
            infoLabel.setText (device->getTypeName() + " / " + device->getName()
                               + "  " + juce::String (sr, 0) + "Hz  buffer "
                               + juce::String (device->getCurrentBufferSizeSamples())
                               + juce::String::fromUTF8 ("\n入力遅延 ") + juce::String (inLat)
                               + " samples (" + juce::String (inMs, 2)
                               + juce::String::fromUTF8 ("ms) / 出力遅延 ")
                               + juce::String (outLat) + " samples ("
                               + juce::String (outMs, 2)
                               + juce::String::fromUTF8 ("ms) / FX遅延") + fxText
                               + juce::String::fromUTF8 (" / 合計") + totalText
                               + inputText,
                               juce::dontSendNotification);
        }
        // 遅延内訳・バッファ提案(v0.30): 設定窓に表示。どこで遅れているか分かる形。
        {
            juce::String detail = juce::String::fromUTF8 ("遅延内訳（申告値ベース。実際は数ms多い場合あり）\n");
            for (int c = 0; c < nCh; ++c)
            {
                const int f = feedForChannel[c].load();
                const bool external = f >= 0 && f < maxChannels;
                const double feedMs = external ? smoothedFeedMs[c] : 0.0;
                const double fxMs = sr > 0 ? plugLatCh[c] * 1000.0 / sr : 0.0;
                const double inPart = external ? feedMs : inMs;
                // v0.33.1: 合計には同期分が入っているので内訳にも出す
                // (出さないと足し算が合わず、最大要因もずれる)
                const double syncMs = channels[(size_t) c].syncAppliedMs.load();
                const char* biggest = syncMs >= inPart && syncMs >= fxMs && syncMs >= outMs
                    ? "音声同期（意図的な遅らせ）"
                    : inPart >= fxMs && inPart >= outMs
                    ? (external ? "入力の溜まり" : "入力")
                    : fxMs >= outMs ? "FX" : "出力";
                detail += "ch" + juce::String (c + 1) + ": "
                        + (external ? juce::String::fromUTF8 ("溜まり ") : juce::String::fromUTF8 ("入力 "))
                        + juce::String (inPart, 1) + "ms + FX " + juce::String (fxMs, 1)
                        + juce::String::fromUTF8 ("ms + 出力 ") + juce::String (outMs, 1)
                        + (syncMs > 0.05
                               ? juce::String::fromUTF8 ("ms + 同期 ") + juce::String (syncMs, 1)
                               : juce::String())
                        + juce::String::fromUTF8 ("ms = 往復目安 ") + juce::String (totalMs[c], 1)
                        + juce::String::fromUTF8 ("ms（最大要因: ")
                        + juce::String::fromUTF8 (biggest)
                        + (external ? juce::String::fromUTF8 (
                                     channels[(size_t) c].desiredType == renderApoTypeName()
                                         ? "／APO吸収経路（共有リング+溜まり）"
                                         : "／別デバイス経路")
                                    : juce::String::fromUTF8 ("／メイン直接・溜まりなし"))
                        + juce::String::fromUTF8 ("）\n");
            }
            // 遅延が大きい場合の案内(v0.32): どの経路が遅いかと推奨対処
            for (int c = 0; c < nCh; ++c)
            {
                if (channels[(size_t) c].allBusMuted() || totalMs[c] <= 10.0) continue;
                const int f = feedForChannel[c].load();
                const bool external = f >= 0 && f < maxChannels;
                const double feedMs = external ? smoothedFeedMs[c] : 0.0;
                const double fxMs = sr > 0 ? plugLatCh[c] * 1000.0 / sr : 0.0;
                const double inPart = external ? feedMs : inMs;
                const double syncMs = channels[(size_t) c].syncAppliedMs.load(); // v0.33.1
                juce::String advice;
                if (syncMs >= inPart && syncMs >= fxMs && syncMs >= outMs)
                    advice = juce::String::fromUTF8 ("音声同期で意図的に遅らせています（主軸に合わせるため）→ 速くするには主軸側の遅延を下げるか、同期をOFFにしてください");
                else if (inPart >= fxMs && inPart >= outMs)
                    advice = external
                        ? juce::String::fromUTF8 ("入力の溜まりが主因 → 「別デバイス溜まり」を下げるか、メイン入出力と同じデバイスに寄せると速くなります")
                        : juce::String::fromUTF8 ("入力が主因 → 「推奨: ASIO最速」かバッファ最小化を試してください");
                else if (fxMs >= outMs)
                    advice = juce::String::fromUTF8 ("FXが主因 → 重いプラグインをバイパスするか、トークバック取り出しを「FX前」にすると耳返しは速くなります");
                else
                    advice = juce::String::fromUTF8 ("出力が主因 → ASIO出力＋最小バッファが効きます");
                detail += (totalMs[c] > 20.0 ? juce::String::fromUTF8 ("⚠ ch")
                                             : juce::String::fromUTF8 ("注意 ch"))
                        + juce::String (c + 1) + juce::String::fromUTF8 (" は往復約")
                        + juce::String (totalMs[c], 1) + "ms: " + advice + "\n";
            }
            {
                double lo = 1e9, hi = -1.0;
                for (int c = 0; c < nCh; ++c)
                    if (! channels[(size_t) c].allBusMuted())
                    { lo = juce::jmin (lo, totalMs[c]); hi = juce::jmax (hi, totalMs[c]); }
                if (hi - lo > 5.0)
                    detail += juce::String::fromUTF8 ("チャンネル間の遅延差が約")
                            + juce::String (hi - lo, 1)
                            + juce::String::fromUTF8 ("msあります。音声同期（主軸=一番遅い経路）で揃えられます。\n");
            }
            detail += juce::String::fromUTF8 (
                "目安: 歌唱モニターは往復10ms以下が目標、20ms超は遅れを感じやすい。\n"
                "別デバイス経路はその機器自体の入力遅延を含まないため、実際は少し多い。");
            if (latencyDetailLabel.getText() != detail)
                latencyDetailLabel.setText (detail, juce::dontSendNotification);

            const auto sizes = device->getAvailableBufferSizes();
            int minSize = 0, maxSize = 0;
            juce::String sizeList;
            for (int b : sizes)
            {
                if (b <= 0) continue;
                if (minSize == 0 || b < minSize) minSize = b;
                maxSize = juce::jmax (maxSize, b);
                sizeList += (sizeList.isEmpty() ? "" : " / ") + juce::String (b);
            }
            if (sizes.size() > 8) // 選択肢が多い時は一覧で溢れさせない(v0.30.1)
                sizeList = juce::String (minSize) + juce::String::fromUTF8 ("〜")
                         + juce::String (maxSize) + juce::String::fromUTF8 ("（")
                         + juce::String (sizes.size()) + juce::String::fromUTF8 ("段階）");
            const int curBuf = device->getCurrentBufferSizeSamples();
            juce::String advice = juce::String::fromUTF8 ("バッファ: 現在 ")
                + juce::String (curBuf) + " samples ("
                + juce::String (sr > 0 ? curBuf * 1000.0 / sr : 0.0, 1) + "ms)";
            if (minSize > 0)
                advice += juce::String::fromUTF8 (" / 最小 ") + juce::String (minSize)
                        + juce::String::fromUTF8 (" / 選択肢: ") + sizeList
                        + (curBuf > minSize
                               ? juce::String::fromUTF8 ("\n→ 下のボタンで最小にできます（バチバチしたら戻してください）")
                               : juce::String::fromUTF8 ("\n→ 既に最小です"));
            if (bufferAdviceLabel.getText() != advice)
                bufferAdviceLabel.setText (advice, juce::dontSendNotification);
        }
        // ダッキング反応表示(v0.27.1): 検出レベルと現在何dB下げているか
        {
            const float red = duckReductionDb.load();
            const int duckSrc = juce::jlimit (0, nCh - 1, duckSource.load());
            bool anySoloNow = false;
            for (int c = 0; c < nCh; ++c)
                if (channels[(size_t) c].solo.load()) anySoloNow = true;
            const bool duckSrcInaudibleBySolo =
                anySoloNow && ! channels[(size_t) duckSrc].solo.load();
            duckStatusLabel.setText (
                juce::String::fromUTF8 ("検出 ") + juce::String (duckDetectDb.load(), 1) + "dB"
                + (duckEnabled.load()
                       ? (red > 0.1f ? juce::String::fromUTF8 (" / -") + juce::String (red, 1)
                                            + juce::String::fromUTF8 ("dB下げ中")
                                      : juce::String::fromUTF8 (" / 待機"))
                       : juce::String::fromUTF8 (" / OFF"))
                + (duckEnabled.load() && nCh < 2
                       ? juce::String::fromUTF8 ("（1chでは無効）") : juce::String())
                + (duckEnabled.load() && duckDetectSuppressed.load()
                       ? juce::String::fromUTF8 ("（BEEP検出停止）") : juce::String())
                + (duckEnabled.load() && duckSrcInaudibleBySolo
                       ? juce::String::fromUTF8 ("（SOLOで主軸は無音）") : juce::String()),
                juce::dontSendNotification);
            duckStatusLabel.setColour (juce::Label::textColourId,
                duckEnabled.load() && red > 0.1f ? ui::amber
                                                 : ui::muted);
        }
        // 音声同期の適用量表示(v0.32)
        {
            const int mode = juce::jlimit (0, 2, syncMode.load());
            const int master = juce::jlimit (0, nCh - 1, syncMaster.load());
            juce::String text = mode == 0 ? juce::String::fromUTF8 ("同期OFF")
                : (mode == 1 ? juce::String::fromUTF8 ("手動") : juce::String::fromUTF8 ("自動"))
                  + juce::String::fromUTF8 (" 主軸ch") + juce::String (master + 1)
                  + juce::String::fromUTF8 (" 遅らせ量:");
            if (mode != 0)
                for (int c = 0; c < nCh; ++c)
                    text += " ch" + juce::String (c + 1) + " "
                          + juce::String (channels[(size_t) c].syncAppliedMs.load(), 1) + "ms";
            if (syncStatusLabel.getText() != text)
                syncStatusLabel.setText (text, juce::dontSendNotification);
            syncStatusLabel.setColour (juce::Label::textColourId,
                                       mode == 0 ? ui::muted : ui::accent);
            for (int c = 0; c < nCh; ++c)
            {
                auto& ch = channels[(size_t) c];
                const juce::String info = juce::String::fromUTF8 ("基準 ")
                    + juce::String (ch.syncBaseMs.load(), 1)
                    + juce::String::fromUTF8 ("ms＋微調整 ")
                    + juce::String (ch.syncTrimMs.load(), 1)
                    + juce::String::fromUTF8 ("ms＝適用 ")
                    + juce::String (ch.syncAppliedMs.load(), 1) + "ms";
                if (ch.syncInfoLabel.getText() != info)
                    ch.syncInfoLabel.setText (info, juce::dontSendNotification);
            }
        }
        // v0.33.1: 開く前はサイズ0でもisShowing()がtrueになるためサイズも見る
        if (chainList.isShowing() && chainList.getWidth() > 0) chainList.repaint(); // v0.33
        for (int c = 0; c < nCh; ++c)
            stripsContent.repaint (channels[(size_t) c].meterBounds.expanded (84, 26)
                         .getIntersection (channels[(size_t) c].bounds)); // v0.38
    }


    struct Biquad { float b0=1,b1=0,b2=0,a1=0,a2=0; };
    struct BiquadState { float x1=0,x2=0,y1=0,y2=0; };
    static float processBiquad (const Biquad& c, BiquadState& st, float x)
    {
        const float y = c.b0 * x + c.b1 * st.x1 + c.b2 * st.x2 - c.a1 * st.y1 - c.a2 * st.y2;
        st.x2 = st.x1; st.x1 = x; st.y2 = st.y1; st.y1 = y;
        return y;
    }
    void updateCoeffs (double sr)
    {
        auto make = [sr] (double freq, double gainDb, double q, int type) // 0=peak 1=lowcut 2=highcut
        {
            const double w = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.45, freq) / sr;
            const double alpha = std::sin (w) / (2.0 * q);
            const double cw = std::cos (w);
            const double A = std::pow (10.0, gainDb / 40.0);
            double b0,b1,b2,a0,a1,a2;
            if (type == 1)      { b0=(1+cw)/2; b1=-(1+cw); b2=(1+cw)/2; a0=1+alpha; a1=-2*cw; a2=1-alpha; }
            else if (type == 2) { b0=(1-cw)/2; b1=(1-cw);  b2=(1-cw)/2; a0=1+alpha; a1=-2*cw; a2=1-alpha; }
            else { b0=1+alpha*A; b1=-2*cw; b2=1-alpha*A; a0=1+alpha/A; a1=-2*cw; a2=1-alpha/A; }
            return Biquad { (float)(b0/a0), (float)(b1/a0), (float)(b2/a0), (float)(a1/a0), (float)(a2/a0) };
        };
        coeffs[0] = make (lcSlider.getValue(), 0, 0.707, 1);
        const double freqs[8] = { 62,125,250,500,1000,2000,4000,8000 };
        for (int i = 0; i < 8; ++i)
            coeffs[(size_t) i + 1] = make (freqs[i], eqSliders[(size_t) i].getValue(), 1.0, 0);
        coeffs[9] = make (hcSlider.getValue(), 0, 0.707, 2);
    }

    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;
    juce::Array<juce::PluginDescription> descriptions;
    static constexpr int maxChannels = 8; // チャンネル上限(v0.29)
    std::array<ChannelStrip, maxChannels> channels;
    std::atomic<int> numChannels { 2 }; // 現在のチャンネル数（音声スレッドも読む）
    IconButton addChannelButton { IconButton::Kind::plus };
    // ストリップのスクロール(v0.38): 2段組みをやめ、ストリップの大きさを
    // 保ったまま横表示=横スクロール/縦表示=縦スクロールにする。
    // 表の部品はこの中身コンポーネントへ移し、はみ出しはViewportで切る。
    struct StripsContent : public juce::Component
    {
        std::function<void (juce::Graphics&)> paintFn;
        std::function<void (juce::Point<int>)> mouseDownFn;
        std::function<bool (const juce::MouseWheelDetails&)> wheelFn;
        void paint (juce::Graphics& g) override { if (paintFn) paintFn (g); }
        void mouseDown (const juce::MouseEvent& e) override
        { if (mouseDownFn) mouseDownFn (e.getPosition()); }
        void mouseWheelMove (const juce::MouseEvent&,
                             const juce::MouseWheelDetails& w) override
        { if (wheelFn) wheelFn (w); }
    };
    StripsContent stripsContent;
    juce::Viewport stripsViewport;
    int fxChannel = 0;          // FX+窓・FX一覧の対象（UIスレッド）
    int fxBusTarget = 0;        // FX+一覧の対象チェーン: 0=共通 1=耳だけ 2=配信だけ 3=VCだけ(v0.64.5)
    std::atomic<int> spectrumChannel { 0 }; // 音声スレッドが読むスペアナ対象
    bool verticalLayout = false; // false=横表示（左右並び） true=縦表示（上下並び）
    juce::AudioBuffer<float> inBuf, mixBuf;
    // 出力分け(v0.34): 耳/配信/VCのバスミックス
    juce::AudioBuffer<float> earBuf, streamBuf, vcBuf;
    juce::AudioBuffer<float> monitorSpecBuf; // v0.53 モニタースペアナ用モノラル化
    // 共用デバイス行きバスの合算用(v0.36.1)。バスごとにリングへ追記すると
    // 時系列に連結されてしまうため、フィードごとに合算して1回だけ書く。
    std::array<juce::AudioBuffer<float>, 3> feedSumBufs;
    struct OutputBus
    {
        juce::Label label;
        juce::ComboBox box;
        juce::Slider gainSlider;
        juce::Label statusLabel;
        std::atomic<float> gain { 1.0f };
        std::atomic<int> mode { 0 }; // 0=未割当 1=メインと同じ 2=別デバイス
        std::atomic<bool> onMain { false }; // mode=2だがメインと同一でメインへ寄せ中(v0.34.1)
        juce::String desiredType, desiredName; // 別デバイス選択の意図(UIスレッド)
        OutputFeed feed;
        std::unique_ptr<juce::AudioIODevice> device;
    };
    std::array<OutputBus, 3> outputBuses; // 0=耳 1=配信 2=VC
    std::vector<InputChoice> outputChoices; // 出力デバイス一覧(UIスレッド)
    juce::String busStatusText[3]; // UIスレッド
    std::atomic<int> feedForBus[3] { -1, -1, -1 }; // 共用先バス(音声スレッドが読む)
    float lastBusGain[3] = { 1.0f, 1.0f, 1.0f }; // 音声スレッド専用
    IconButton tutorialButton { IconButton::Kind::help }; // 使い方
    // ===== モニター画面/ドック(v0.52) =====
    // 上部エリアは切り替え式モニター: 0=スペアナ 1=FX 2=基本設定。
    // 項目が増えたらタブを足す形。最小化(タブだけ残す)と×(完全に
    // 消す→表示メニューのチェックで再表示)ができる。モニターは
    // チャンネル列の上/下へ、クイックボタンは左/右へドラッグ移動。
    int monitorMode = 2;          // 既定は基本設定(従来の上部と同じ中身)
    bool monitorVisible = true;
    bool monitorMinimised = false;
    bool monitorBelowChannels = false;
    bool quickVisible = true;
    bool quickOnLeft = false;
    bool deviceInfoVisible = true; // メニューバー遅延表示(v0.59 表示メニュー)
    juce::String menuLatencySummary {
        juce::String::fromUTF8 ("遅延 全体 --ms / ズレ --ms") };
    juce::Colour menuLatencySummaryColour { ui::muted };
    int uiTheme = 0; // 色テーマ(v0.57): 0=現状 1=黄緑 2=オレンジ 3=桜ピンク
    std::array<juce::TextButton, 3> monitorTabButtons {
        juce::TextButton { juce::String::fromUTF8 ("スペアナ") },
        juce::TextButton { juce::String::fromUTF8 ("FX") },
        juce::TextButton { juce::String::fromUTF8 ("基本設定") } };
    IconButton monitorMinButton { IconButton::Kind::minus };
    IconButton monitorCloseButton { IconButton::Kind::close };
    DockHandle monitorHandle;
    juce::Label monitorTitleLabel; // スペアナ/FXの対象ch表示
    SpectrumComponent monitorSpectrum; // FX+窓用spectrumとは別(奪い合わない)
    DockHandle quickHandle;
    IconButton quickCloseButton { IconButton::Kind::close };
    juce::Rectangle<int> monitorBounds; // 描画用(カード枠)
    // フェーダーレイヤー(v0.35): デジミキ式。0=耳 1=配(配信) 2=VC。
    // 表フェーダーは選択中バスの送り量を表示・操作し、各バスの値は
    // それぞれ保存される(切替で前の値が並ぶ)。既定は従来通り配信。
    std::atomic<int> faderLayer { 1 };
    juce::Label faderLayerLabel;
    // レイヤー名(v0.58.1 たみ指定): アイコン化せず文字表示にし、
    // 名前は右クリックで自分で決められる(既定は耳/配/VC)。
    std::array<juce::String, 3> faderLayerNames {
        juce::String::fromUTF8 ("耳"), juce::String::fromUTF8 ("配"),
        juce::String::fromUTF8 ("VC") };
    std::array<LayerNameButton, 3> faderLayerButtons {
        LayerNameButton { IconButton::Kind::ear },
        LayerNameButton { IconButton::Kind::stream },
        LayerNameButton { IconButton::Kind::vc } };
    juce::Rectangle<int> faderRailBounds; // v0.37 左レールの描画範囲
    juce::Rectangle<int> faderLayerLabelBounds; // v0.59.3 見出し描画範囲
    juce::Label busGuideLabel; // v0.37 出力分けの仮想候補案内
    std::unique_ptr<juce::DocumentWindow> tutorialWindow;
    bool tutorialSeen = false;
    std::array<juce::AudioBuffer<float>, maxChannels> chanBufs;
    // トークバック取り出し用(v0.32): FX前/候補/空間系変化分/作業用
    std::array<juce::AudioBuffer<float>, maxChannels> preBufs, tbBufs, wetBufs, tmpBufs;
    // バス別FX用コピー(v0.64.5): [ch][0=耳 1=配信 2=VC]。音声スレッド専用
    std::array<std::array<juce::AudioBuffer<float>, 3>, maxChannels> busChanBufs;
    std::array<juce::AudioBuffer<float>, maxChannels> extBufs;
    juce::MidiBuffer midiScratch; // 音声スレッド専用(v0.33)
    int lastTapForChannel[maxChannels] = { 1,1,1,1,1,1,1,1 }; // 音声スレッド専用
    std::array<InputFeed, maxChannels> feeds;
    std::array<std::unique_ptr<juce::AudioIODevice>, maxChannels> externalDevices;
    std::array<AppAudioCapture, maxChannels> appCaptures; // アプリ音声(v0.30)
    RenderApoCapture renderCapture; // 再生APO吸収(v0.64.10)。吸収は1つだけ
    int renderOwnerChannel = -1;    // フィードを持つch(UIスレッド専用)
    std::vector<InputChoice> inputChoices;
    int selectedChoice[maxChannels] = { -1, -1, -1, -1, -1, -1, -1, -1 }; // UIスレッド専用
    juce::String openedIdentity[maxChannels]; // 実際に開いている入力(v0.30.1。UIスレッド専用)
    double smoothedFeedMs[maxChannels] = {}; // 溜まり量の平滑化表示用(v0.30.1)
    std::atomic<int> feedForChannel[maxChannels] { -1, -1, -1, -1, -1, -1, -1, -1 }; // 音声スレッドが読む
    juce::String inputStatus[maxChannels] {
        juce::String::fromUTF8 ("メイン入力"), juce::String::fromUTF8 ("メイン入力"),
        juce::String::fromUTF8 ("メイン入力"), juce::String::fromUTF8 ("メイン入力"),
        juce::String::fromUTF8 ("メイン入力"), juce::String::fromUTF8 ("メイン入力"),
        juce::String::fromUTF8 ("メイン入力"), juce::String::fromUTF8 ("メイン入力") };
    bool applyingInput = false;
    bool suppressInputRescue = false; // 並べ替え中は共用chの救済開き直しを止める(v0.64.5監査)
    bool applyingAsioFast = false; // ASIO切替途中の再列挙防止(v0.31)
    bool populatingDevices = false; // メイン変更→再列挙の再入防止(v0.28.1)
    juce::CriticalSection chainLock;
    double currentSampleRate = 0.0;
    int currentBlockSize = 0;

    // Active channelsは上段で入出力別々に選ぶため、下段は詳細設定のみ(v0.64.4)
    juce::AudioDeviceSelectorComponent selector { deviceManager, 0, 0, 0, 0, false, false, false, false };
    // 最初の設定(v0.64.3): 入力/出力別々ドロップダウン
    juce::Label initialDeviceTitleLabel, initialInputLabel, initialOutputLabel;
    juce::ComboBox initialInputTypeBox, initialInputDeviceBox;
    juce::ComboBox initialOutputTypeBox, initialOutputDeviceBox;
    juce::Label initialInputChannelLabel, initialOutputChannelLabel;
    juce::ComboBox initialInputChannelLBox, initialInputChannelRBox;
    juce::ComboBox initialOutputChannelLBox, initialOutputChannelRBox;
    std::atomic<int> initialInputChannelL { 0 }, initialInputChannelR { 1 };
    std::atomic<int> initialOutputChannelL { 0 }, initialOutputChannelR { 1 };
    // メイン音声スレッド用(UIで判定してatomicへ写す。文字列競合回避)
    std::atomic<bool> mainInputUsesPair { true }, mainOutputUsesPair { true };
    juce::Label initialDeviceStatusLabel;
    std::vector<InputChoice> initialInputChoices, initialOutputChoices;
    juce::String pendingInitialInputType, pendingInitialInputName;
    juce::String pendingInitialOutputType, pendingInitialOutputName;
    juce::String initialDeviceStatusOverride;
    juce::String preservedMainDeviceType, preservedMainInputName, preservedMainOutputName;
    double preservedMainSampleRate = 0.0;
    juce::BigInteger preservedMainInputChannels, preservedMainOutputChannels;
    bool preservedMainUseDefaultInput = true, preservedMainUseDefaultOutput = true;
    int preservedMainBufferSize = 0;
    bool refreshingInitialDeviceBoxes = false;
    bool applyingInitialDevices = false;
    juce::Slider gainSlider;
    juce::Label infoLabel;
    juce::TextButton scanButton { juce::String::fromUTF8 ("VST3をスキャン") };
    juce::ComboBox pluginBox;
    juce::ComboBox categoryBox;
    IconButton addButton { IconButton::Kind::plus }; // 選択FXを追加
    IconButton editorButton { IconButton::Kind::openWindow }; // FX窓を開く
    IconButton bypassButton { IconButton::Kind::power }; // バイパス切替
    IconButton upButton { IconButton::Kind::up };
    IconButton downButton { IconButton::Kind::down };
    IconButton removeButton { IconButton::Kind::trash }; // 選択曲を削除
    juce::Label statusLabel;
    SpectrumComponent spectrum;
    juce::TextButton layoutButton { juce::String::fromUTF8 ("横表示（クリックで縦）") };
    IconButton padButton { IconButton::Kind::grid }; // PAD窓
    juce::TextButton rescanButton { juce::String::fromUTF8 ("プラグイン再スキャン") };
    IconButton mainSettingsButton { IconButton::Kind::gear }; // 設定窓(歯車 v0.58)
    juce::Label bufferAdviceLabel, latencyDetailLabel; // 設定窓の中身(v0.30)
    juce::TextButton minBufferButton { juce::String::fromUTF8 ("最小バッファにする") };
    juce::TextButton asioFastButton { juce::String::fromUTF8 ("推奨: ASIO最速（メイン入出力）") };
    juce::Label feedTargetLabel;
    juce::Slider feedTargetSlider;
    std::atomic<float> feedTargetFactor { 1.0f }; // 別デバイス溜まり目標(v0.31)
    juce::ToggleButton mixMonitorToggle { juce::String::fromUTF8 ("ミックスを耳で聞く") };
    std::atomic<bool> mixMonitor { false }; // OFF=耳はトークバックのみ(v0.31)
    // DIRECT押下時の耳音量(v0.60): OFF(初期)=耳フェーダーの量のまま、
    // ON=押した時に耳フェーダーを1.00へ書き換える
    juce::ToggleButton directAutoUnityToggle {
        juce::String::fromUTF8 ("DIRECT時に耳フェーダーを1.00にする") };
    std::atomic<bool> directAutoUnity { false };
    // VCバス→APO送信(v0.61): 既定OFF、設定「出力分け」タブ
    juce::ToggleButton apoVcToggle {
        juce::String::fromUTF8 ("VCバスをAPOへ送る（Discord／ゲームVC）") };
    juce::Label apoStatusLabel;
    SharedBusSender apoVcSender { SharedBusSender::Config {
        0x4C504153u, // 'LPAS' (ApoShared.hと同一)
        L"Global\\LatencyProbeApoProbeSharedV1",
        L"Local\\LatencyProbeApoProbeSenderV1", true } };
    // 配信バス→OBS直結(v0.63): 既定OFF、設定「出力分け」タブ
    juce::ToggleButton obsStreamToggle {
        juce::String::fromUTF8 ("配信バスをOBSへ送る") };
    juce::Label obsStatusLabel;
    SharedBusSender obsStreamSender { SharedBusSender::Config {
        obsShared::kMagic, obsShared::kMappingName, obsShared::kMutexName,
        false } };
    juce::Label obsInstallTitleLabel;
    juce::Label obsInstallStatusLabel, obsInstallNoteLabel;
    juce::TextButton obsInstallButton {
        juce::String::fromUTF8 ("OBSプラグインを導入") };
    juce::TextButton obsRemoveButton {
        juce::String::fromUTF8 ("取り外す") };
    juce::TextButton obsInstallRefreshButton {
        juce::String::fromUTF8 ("状態を再確認") };
    // APO自動導入(v0.62): 設定「出力分け」タブ下部
    juce::Label apoInstallTitleLabel, apoMicLabel;
    juce::Label apoInstallStatusLabel, apoInstallNoteLabel;
    juce::ComboBox apoMicBox;
    juce::TextButton apoInstallButton {
        juce::String::fromUTF8 ("APOを導入") };
    juce::TextButton apoUninstallButton {
        juce::String::fromUTF8 ("元に戻す") };
    juce::TextButton apoInstallRefreshButton {
        juce::String::fromUTF8 ("状態を再確認") };
    std::vector<std::wstring> apoMicGuids; // コンボ項目id-1が添字
    apoInstall::State apoInstallStateCache;
    bool apoInstallBusy = false;
    // 再生APO吸収の導入(v0.64.10): 設定「出力分け」タブ下部
    juce::Label renderApoInstallTitleLabel, renderApoDeviceLabel;
    juce::Label renderApoInstallStatusLabel, renderApoInstallNoteLabel;
    juce::Label renderCaptureStatusLabel;
    juce::ComboBox renderApoDeviceBox;
    juce::TextButton renderApoInstallButton {
        juce::String::fromUTF8 ("再生APOを導入") };
    juce::TextButton renderApoUninstallButton {
        juce::String::fromUTF8 ("元に戻す") };
    juce::TextButton renderApoInstallRefreshButton {
        juce::String::fromUTF8 ("状態を再確認") };
    std::vector<std::wstring> renderApoDeviceGuids;
    renderApoInstall::State renderApoInstallStateCache;
    bool renderApoInstallBusy = false;
    bool obsInstallBusy = false; // v0.63.1 OBS導入/取り外しの二重実行防止
    std::shared_ptr<std::atomic<bool>> apoInstallAlive {
        std::make_shared<std::atomic<bool>> (true) };
    std::unique_ptr<juce::DocumentWindow> mainSettingsWindow;
    juce::ToggleButton autoStartToggle { juce::String::fromUTF8 ("自動起動") };
    juce::Label soloStatusLabel;
    juce::Label profileLabel;
    juce::ComboBox profileBox;
    juce::TextEditor profileNameEditor;
    IconButton profileSaveButton { IconButton::Kind::save }; // プロファイル保存
    IconButton profileLoadButton { IconButton::Kind::swap }; // プロファイル切替
    IconButton profileDeleteButton { IconButton::Kind::trash }; // プロファイル削除
    juce::ToggleButton duckToggle { juce::String::fromUTF8 ("ダッキング") };
    juce::Label duckSourceLabel, duckTargetLabel, duckThresholdLabel;
    juce::ComboBox duckSourceBox, duckTargetBox;
    juce::Label duckAmountLabel, duckSpeedLabel, duckStatusLabel;
    juce::Slider duckThresholdSlider, duckAmountSlider, duckSpeedSlider;
    std::atomic<bool> duckEnabled { false };
    std::atomic<int> duckSource { 0 }, duckTarget { 1 }; // 主軸→下げる側
    std::atomic<float> duckThresholdDb { -36.0f };
    std::atomic<float> duckAmountDb { 12.0f }, duckSpeed { 5.0f };
    std::atomic<float> duckDetectDb { -60.0f }, duckReductionDb { 0.0f }; // 表示用
    std::atomic<bool> duckDetectSuppressed { false }; // BEEP中は検出停止の表示用(v0.28.1)
    float duckEnv = 0.0f, duckGainState = 1.0f, duckTargetGain = 1.0f; // 音声スレッド専用
    // 音声同期(v0.32): 0=OFF 1=手動 2=自動。主軸へ各chを寄せる
    juce::Label syncLabel, syncMasterLabel, syncStatusLabel;
    juce::ComboBox syncModeBox, syncMasterBox;
    IconButton syncAllButton { IconButton::Kind::sync }; // 同期(レール下部)
    std::atomic<int> syncMode { 0 }, syncMaster { 0 };
    std::array<std::unique_ptr<juce::DocumentWindow>, maxChannels> settingsWindows;
    juce::String currentProfileName;
    bool loadingState = false;
    std::atomic<bool> loadMuteGate { false }; // 設定読込中は出力を止める(v0.29.1)
    int autosaveCounter = 0;
    int ticksSinceFullSave = 0; // 約60秒ごとの定期全保存用(v0.28.1)
    juce::String lastAutosavedText;
    juce::String lastCheapSignature; // VST状態blobなしの変更検知用(v0.28.1)
    // 復元できなかったVSTの保存データ保持(v0.28.1)。自動保存に元の位置で戻す。
    struct PreservedFailedFx
    {
        int channel = 0;
        int bus = 0; // 0=共通 1=耳だけ 2=配信だけ 3=VCだけ(v0.64.5)
        int position = 0;
        std::unique_ptr<juce::XmlElement> xml;
    };
    std::vector<PreservedFailedFx> preservedFailedFx;
    IconButton quickAddButton { IconButton::Kind::gridPlus }; // 選択を表へ
    juce::Label fxBusLabel;   // バス別FX切替(v0.64.5)
    juce::ComboBox fxBusBox;  // 共通/耳だけ/配信だけ/VCだけ(一覧の表示先)
    juce::Label fxDestLabel;  // 選択FXの行き先パターン(v0.64.8)
    std::array<juce::ToggleButton, 3> fxDestToggles; // 耳/配信/VC(複数可)
    juce::Label earFxStatusLabel; // 耳返しがFX後かどうか(v0.64.9)
    juce::TextButton earFxFixButton { juce::String::fromUTF8 ("耳でFXを聞く") };
    int linkSyncTick = 0;     // 連携VST状態の同期を間引く用(v0.64.8)
    juce::TextButton templateButton { juce::String::fromUTF8 ("声用テンプレート") }; // v0.36
    // 非同期スキャン(v0.36)
    std::thread scanThread;
    std::atomic<bool> scanRunning { false }, scanCancel { false };
    std::shared_ptr<std::atomic<bool>> scanAlive { std::make_shared<std::atomic<bool>> (true) };
    std::atomic<int> scanProgressCount { 0 };
    juce::CriticalSection scanNameLock;
    juce::String scanCurrentName;
    // ホットキー(v0.36): 既定は選択中chへの M/S/D
    juce::String muteHotkey { "M" }, soloHotkey { "S" }, directHotkey { "D" };
    int hotkeyCaptureTarget = -1;    // -1=なし 0=M 1=SOLO 2=DIRECT 3=クイック
    int hotkeyCaptureQuickIndex = -1;
    juce::int64 hotkeyCaptureStartMs = 0; // 割り当て待ちの期限切れ用(v0.36.1)
    std::vector<int> pressedHotkeyIndices; // キーで押しているアンラッチ（複数同時押し可 v0.36.1）
    std::vector<juce::String> hotkeyDownDescs; // 押下中キー（オートリピート抑止 v0.36.1）
    bool globalHotkeys = false; // 全体ホットキー(v0.37) 既定OFF
    std::vector<juce::String> globalDownDescs; // 全体監視の押下中キー
    // スマホPAD(v0.37)
    std::thread remoteThread;
    std::atomic<bool> remoteRunning { false };
    std::unique_ptr<juce::StreamingSocket> remoteListener;
    juce::String remoteToken;
    int remotePort = 0;
    int remoteTick = 0;
    juce::CriticalSection remoteLock;
    std::vector<RemoteButton> remoteSnapshot;
    std::vector<RemoteChannel> remoteChannels; // フェーダータブ用(v0.39)
    RemotePlayer remotePlayer;                 // 再生タブ用(v0.39)
    std::vector<int> remotePressedIndices; // スマホで押しているアンラッチ
    std::map<int, juce::int64> remotePressedAtMs; // 押下の生存確認(v0.38)
    std::unique_ptr<juce::DocumentWindow> remotePadWindow; // QR/URL窓(v0.38)
    juce::String remoteUrl; // QR・コピー対象のURL(v0.38)
    juce::String remoteUrlText; // 全URL一覧（QR窓の再表示用 v0.38.1）
    std::unique_ptr<juce::FileChooser> fileChooser; // 設定ファイル(v0.37)
    // 音声ファイル再生(v0.39): 曲はメモリへ読み込んで音声スレッドで
    // 線形補間リサンプリング再生する。速度はピッチも連動する最小構成。
    juce::AudioFormatManager playerFormats;
    std::vector<juce::File> playlist; // UIスレッド専用
    int playlistIndex = -1;           // UIスレッド専用
    bool playlistDeleteConfirmSkip = false; // Delete確認を次回から出さない(v0.50)
    juce::CriticalSection playerLock; // バッファ差し替え vs 音声スレッド
    juce::AudioBuffer<float> playerBuffer;
    double playerFileRate = 48000.0;
    juce::String playerLoadedName;    // UIスレッド専用
    juce::String playerStatus;        // UIスレッド専用
    std::atomic<double> playerPos { 0.0 };      // ファイル側サンプル位置
    std::atomic<bool> playerPlaying { false };
    std::atomic<float> playerSpeed { 1.0f };    // 0.25〜2.0(ピッチ維持 v0.40)
    std::atomic<int> playerPitch { 0 };         // 半音 -12〜+12(v0.40)
    // ピッチ維持/半音変更用のOLA状態(音声スレッド専用 v0.40)
    static constexpr int olaSize = 32768; // v0.45 低域の長い粒用に拡大
    std::array<std::array<float, olaSize>, 2> olaBuf {};
    std::array<float, olaSize> olaWinBuf {}; // 窓和正規化用(v0.43)
    // 低域専用ストリーム(v0.45): バスが入ると音が揺れる対策。
    // 低域(約180Hz以下)だけ長い粒(約128ms)で別にWSOLAし、高域側の
    // 従来粒と足す。低域の周期(55Hzで約18ms)に対して粒が短いと、
    // 粒ごとの位相の合い方がばらついて振幅がうねるため。
    std::array<std::array<float, olaSize>, 2> olaLowBuf {};
    std::array<float, olaSize> olaLowWinBuf {};
    juce::int64 olaLowNextGrain = 0;
    double olaLowSourcePos = 0.0;
    double olaLowPrevGrainPos = -1.0;
    int olaLowPrevGrain = 0, olaLowPrevHop = 0;
    bool olaLowEndedPending = false;
    juce::int64 olaLowEndPos = 0;
    // 粒ごとの低域抽出用スクラッチ(音声スレッド専用)
    static constexpr int olaLowScratchSize = 65536;
    std::array<std::array<float, olaLowScratchSize>, 2> olaLowScratch {};
    std::array<std::array<float, olaLowScratchSize>, 2> olaHighScratch {};
    // 帯域抽出のチャンクキャッシュ(v0.48)。以前は粒ごとに
    // プリロール4096+粒分をフィルタし直していたため、速度変更時に
    // 音声スレッドの負荷が粒の置き場で跳ねて音がバグる一因だった。
    // 32768サンプル分をまとめて抽出し、範囲内の粒で使い回す。
    int olaHighScratchStart = 0, olaHighScratchCount = 0;
    int olaLowScratchStart = 0, olaLowScratchCount = 0;
    int olaBandCacheLen = -1, olaBandCacheRepeat = -1;
    double olaBandCacheA = -2.0, olaBandCacheB = -2.0;
    double olaBandCacheRate = 0.0;
    // 窓テーブル(v0.48)。粒のサンプルごとにcos+powを計算していた
    // のを、粒サイズが変わった時だけ作る表に置き換える(値は同じ)。
    static constexpr int olaWinTableSize = 12288;
    std::array<float, olaWinTableSize> olaWinTable {};
    int olaWinTableGrain = 0;
    bool olaWinTableMild = false;
    std::array<float, olaWinTableSize> olaLowWinTable {};
    int olaLowWinTableGrain = 0;
    // 波形合わせ探索用(v0.48)。候補ごとに補間読みを繰り返さず、
    // 候補位置の格子を1回だけ読んで相関を取る。
    std::array<std::array<float, 8192>, 2> olaSearchBase {};
    std::array<std::array<float, 1024>, 2> olaSearchTarget {};
    std::array<float, 1024> olaSearchKw {};
    // 高域粒の開始位置/実位置の履歴(v0.45.1)。低域粒が同じ
    // 波形合わせのずれ量を共有するために使う(音声スレッド専用)
    static constexpr int olaHistSize = 512;
    std::array<juce::int64, olaHistSize> olaHistStart {};
    std::array<double, olaHistSize> olaHistPos {};
    int olaHistCount = 0;
    bool olaSplitMode = false; // 低域分割中か(軽度域のみ v0.45.1)
    juce::int64 olaReadPos = 0;      // 出力側の読み位置(絶対サンプル)
    juce::int64 olaNextGrain = 0;    // 次の粒を置く出力位置
    double olaSourcePos = 0.0;       // 次の粒の基準位置(ファイル側サンプル)
    double olaPrevGrainPos = -1.0;   // 前の粒を実際に取った位置(v0.42)
    int olaPrevGrain = 0, olaPrevHop = 0; // 前の粒の長さ/送り(v0.43.1。粒サイズが変わる境界で波形合わせと末尾判定に使う)
    // 遅くした時の籠り/音量低下の補正用ハイシェルフ状態(v0.42)
    float olaShelfDb = 0.0f, olaMakeup = 1.0f;
    float olaShelfX1[2] {}, olaShelfX2[2] {}, olaShelfY1[2] {}, olaShelfY2[2] {};
    bool olaActive = false;
    bool olaEndedPending = false; // 曲末尾の粒を出し切ってから終了(v0.42.1)
    juce::int64 olaEndPos = 0;    // 末尾の粒が終わる出力位置
    std::atomic<bool> olaResetPending { false };
    // Rubber Band状態(音声スレッド専用 v0.49)。WSOLA調整では
    // 加速と#♭のバリバリが残ったため方式変更。GPLv3選択・
    // FFTはKissFFT(CMakeLists参照)。
    std::unique_ptr<RubberBand::RubberBandStretcher> rbStretcher;
    double rbSr = 0.0;
    double rbInPos = 0.0;       // 次に投入するファイル側サンプル位置
    bool rbActive = false;
    bool rbFinalFed = false;    // 曲末尾を投入済み(出し切り待ち)
    double rbTimeRatio = 0.0, rbPitchScale = 0.0;
    std::array<std::array<float, 4096>, 2> rbInBuf {};
    std::array<std::array<float, 8192>, 2> rbOutBuf {};
    // 表の下部ミニプレイヤー(v0.40): 音声ファイルchがある時だけ出す
    juce::Label miniTitleLabel, miniPosLabel;
    PlayerIconButton miniPrevButton { PlayerIconButton::Kind::prev };
    PlayerIconButton miniPlayButton { PlayerIconButton::Kind::play };
    PlayerIconButton miniStopButton { PlayerIconButton::Kind::stop };
    PlayerIconButton miniNextButton { PlayerIconButton::Kind::next };
    juce::TextButton miniAButton { "A" }, miniBButton { "B" };
    PlayerIconButton miniShuffleButton { PlayerIconButton::Kind::shuffle };
    PlayerIconButton miniRepeatButton { PlayerIconButton::Kind::repeat };
    PlaylistOpenButton miniOpenButton; // v0.51 CDのみ
    SeekBar miniSeekBar; // 表下部の再生バー(v0.41)
    bool miniPlayerShown = false;
    int miniMarqueeTick = 0;
    // 表プレイヤーのキー操作(v0.41): スペース=再生/一時停止、
    // 左右=0.5秒送り/戻し、上下=音量±0.01。長押しはタイマーで繰り返す。
    bool playerKeySpaceDown = false;
    juce::int64 playerKeyArrowSince[4] = {};
    juce::int64 playerKeyArrowLast[4] = {};
    std::unique_ptr<juce::Component> playlistPanel; // 右ドロワー(v0.41)
    bool playlistDrawerShown = false;
    // ドロワーは表内を圧迫せず、窓を広げて右外側に生やす(v0.42)。
    // 実際に広げた分と寄せた位置を覚え、閉じる時にその分だけ戻す
    // (v0.42.1: 最大化中や画面に収まらない時は広げ切らず、ドロワーが
    // 画面右へはみ出して見えなくなるのを防ぐ)。
    static constexpr int playlistDrawerWidth = 360; // v0.45 アイコン中心でスマートに
    int playlistDrawerWidenedBy = 0; // 開く時に実際に広げた幅
    int playlistDrawerPreOpenX = 0;  // 開く前の窓X(左へ寄せた時だけ使う)
    int playlistDrawerShiftedX = 0;  // 左へ寄せた後の窓X
    std::atomic<float> playerGain { 0.7f };     // 初期は控えめ（爆音防止）
    std::atomic<double> playerLoopA { -1.0 };   // 秒。-1=未設定
    std::atomic<double> playerLoopB { -1.0 };
    std::atomic<int> playerRepeat { 0 };        // 0=なし 1=1曲 2=全曲
    std::atomic<bool> playerShuffle { false };
    std::atomic<bool> playerEnded { false };    // 音声→UIの曲終了通知
    juce::AudioBuffer<float> fileBuf;           // 音声スレッド専用
    std::unique_ptr<juce::FileChooser> playlistChooser;
    std::unique_ptr<juce::DocumentWindow> fxWindow;
    std::unique_ptr<juce::DocumentWindow> padWindow;
    std::function<void()> syncPadUi; // PAD窓の表示を設定へ合わせる(v0.29.1)
    std::unique_ptr<juce::DocumentWindow> quickEditWindow;
    std::vector<QuickButtonDef> quickButtons;
    int nextSlotId = 1;
    int nextLinkId = 1; // 行き先パターン連携コピーの束ID(v0.64.8)
    juce::Rectangle<int> mainQuickBounds;
    int padColumns = 3;
    int padRows = 2;
    bool padAlwaysOnTop = false;
    bool padEditMode = false;
    int pressedQuickIndex = -1; // アンラッチで押しているクイックボタン
    int dragQuickIndex = -1;    // PAD配置編集中に掴んでいるボタン
    int dragHoverQuickIndex = -1; // ドラッグ中に重ねているマス(v0.64.7)
    int mergeBaseIndex = -1;      // 右クリック合成の合成元(v0.64.7、-1=選択中でない)
    std::vector<int> mergeSelectedIndices; // ✅選択中（合成元含む）
    juce::Slider gateSlider, compSlider, ratioSlider, limiterSlider, lcSlider, hcSlider;
    juce::Label gateLabel, compLabel, ratioLabel, limiterLabel, lcLabel, hcLabel;
    std::array<juce::Slider, 8> eqSliders;
    std::array<juce::Label, 8> eqLabels;
    std::array<Biquad, 10> coeffs;
    std::array<std::array<BiquadState, 10>, 2> biquadState;
    float env = 0.0f, compEnv = 0.0f;
    int dragRow = -1;
    int momentarySlotId = -1; // アンラッチで押しているスロットID
    juce::ListBox chainList;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

class LatencyProbeApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "TVVSM"; }
    const juce::String getApplicationVersion() override { return kAppVersion; }
    void initialise (const juce::String&) override
    {
        // APO自動導入の昇格子(v0.62): GUIを開かず導入/復元だけして
        // 終了する(通常起動では引数が合わず素通りする)。
        int helperExitCode = 0;
        if (apoInstall::handleHelperCommandLine (helperExitCode)
            || renderApoInstall::handleHelperCommandLine (helperExitCode)
            || obsInstall::handleHelperCommandLine (helperExitCode))
            std::_Exit (helperExitCode);
        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel); // UIテーマ(v0.29)
        // タイトルにバージョンを出す（古いexeを起動していないか一目で分かるように）
        mainWindow.reset (new MainWindow (getApplicationName() + " v" + getApplicationVersion()));
    }
    void shutdown() override
    {
        mainWindow = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

private:
    class MainWindow : public juce::DocumentWindow,
                       private juce::Timer
    {
    public:
        explicit MainWindow (juce::String name)
            : DocumentWindow (name, ui::bg, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            comp = new MainComponent();
            setContentOwned (comp, true);
            setMenuBar (comp->menuModel(), 36); // ウィンドウのメニューバー(v0.52)
            // メニューバー右端の遅延表示(v0.59): 全体/ズレだけを
            // メニューバーの上に重ねて出す。
            menuLatencyLabel.setJustificationType (juce::Justification::centredRight);
            menuLatencyLabel.setFont (ui::fontSmallBold());
            // 右端の空き部分なので、ツールチップ用にマウスを受ける
            menuLatencyLabel.setTooltip (juce::String::fromUTF8 (
                "全体遅延（最大）とズレ（最大-最小）。詳細は設定「遅延」タブ"));
            addAndMakeVisible (menuLatencyLabel);
            setResizable (true, false);
            setResizeLimits (1100, 680, 100000, 100000); // v0.35 // 部品が消えるほど縮めない(v0.30)
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
            startTimer (250);
            timerCallback();
        }
        void resized() override
        {
            DocumentWindow::resized();
            // ネイティブタイトルバー時はメニューバーが上端36px。
            // メニュー項目(左側)と重ならない右端に置く。
            menuLatencyLabel.setBounds (getWidth() - 336, 0, 320, 36);
            menuLatencyLabel.toFront (false);
        }
        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
    private:
        void timerCallback() override
        {
            if (comp == nullptr) return;
            menuLatencyLabel.setVisible (comp->menuLatencyVisible());
            if (menuLatencyLabel.getText() != comp->menuLatencyText())
                menuLatencyLabel.setText (comp->menuLatencyText(),
                                          juce::dontSendNotification);
            menuLatencyLabel.setColour (juce::Label::textColourId,
                                        comp->menuLatencyColour());
        }
        MainComponent* comp = nullptr; // 所有はDocumentWindow側
        juce::Label menuLatencyLabel;
        // アイコン説明(v0.60.1 たみ指定): 同じアイコンの上でマウスを
        // 0.5秒静止させると説明文が出る。以前はツールチップの文字を
        // 各部品へ付けていたが、表示する窓自体が無く出ていなかった。
        // 親なし(デスクトップ)で1つだけ置き、設定/FX等の別窓でも効く。
        juce::TooltipWindow tooltipWindow { nullptr, 500 };
    };

    MixerLookAndFeel lookAndFeel; // mainWindowより先に宣言(後から破棄される順にする)
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION (LatencyProbeApplication)
