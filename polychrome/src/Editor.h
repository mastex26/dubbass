// Y2K "liquid chrome in translucent plastic" window, drawn entirely in vector.
#pragma once

namespace ui {
using juce::Colour;
const Colour kInk(0xff1b2a3a), kLcd(0xff0c2b3a), kLcdOn(0xff8ffbe8), kAccent(0xff2aa9e0);
constexpr int kW = 1100, kH = 720;

inline void chrome(juce::Graphics& g, juce::Rectangle<float> r, float corner) {
    juce::ColourGradient c(Colour(0xfff7fbff), r.getX(), r.getY(), Colour(0xffc3d0dd), r.getX(), r.getBottom(), false);
    c.addColour(0.45, Colour(0xffaabacb)); c.addColour(0.55, Colour(0xffe9f1f8));
    g.setGradientFill(c); g.fillRoundedRectangle(r, corner);
    g.setColour(Colour(0x99405870)); g.drawRoundedRectangle(r, corner, 1.0f);
}
inline void plastic(juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title) {
    g.setGradientFill({Colour(0x66ffffff), r.getX(), r.getY(), Colour(0x22a8d4ee), r.getX(), r.getBottom(), false});
    g.fillRoundedRectangle(r, 16);
    g.setColour(Colour(0xaaffffff)); g.drawRoundedRectangle(r.reduced(1), 15, 1.5f);
    g.setColour(Colour(0x55476a86)); g.drawRoundedRectangle(r, 16, 1.0f);
    g.setColour(kInk.withAlpha(0.8f)); g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    g.drawText(title, r.reduced(12, 5).removeFromTop(16), juce::Justification::centredLeft);
}

struct Look : juce::LookAndFeel_V4 {
    Look() {
        setColour(juce::TextButton::textColourOffId, kInk); setColour(juce::TextButton::textColourOnId, kInk);
        setColour(juce::ComboBox::textColourId, kInk); setColour(juce::ComboBox::arrowColourId, kInk); setColour(juce::Label::textColourId, kInk);
        setColour(juce::PopupMenu::backgroundColourId, Colour(0xffdfe9f3)); setColour(juce::PopupMenu::textColourId, kInk);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, kAccent); setColour(juce::ToggleButton::textColourId, kInk);
        setColour(juce::TextEditor::backgroundColourId, Colour(0xfff4f9fd)); setColour(juce::TextEditor::textColourId, kInk);
        setColour(juce::CaretComponent::caretColourId, kInk); setColour(juce::ListBox::backgroundColourId, Colour(0x00000000));
        setColour(juce::BubbleComponent::backgroundColourId, kLcd); setColour(juce::TooltipWindow::textColourId, kLcdOn);
        setColour(juce::AlertWindow::backgroundColourId, Colour(0xffdfe9f3)); setColour(juce::AlertWindow::textColourId, kInk);
    }
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override {
        const auto area = juce::Rectangle<int>(x, y, w, h).toFloat();
        const float r = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f - 3;
        const auto c = area.getCentre(); const float a = a0 + pos * (a1 - a0), arc = r - 1.5f;
        juce::Path track, lit;
        track.addCentredArc(c.x, c.y, arc, arc, 0, a0, a1, true); lit.addCentredArc(c.x, c.y, arc, arc, 0, a0, a, true);
        g.setColour(Colour(0x33203c55)); g.strokePath(track, juce::PathStrokeType(3.5f));
        g.setColour(kAccent); g.strokePath(lit, juce::PathStrokeType(3.5f));
        const float k = r - 6;
        g.setColour(Colour(0x44102030)); g.fillEllipse(c.x - k, c.y - k + 3, k * 2, k * 2);
        juce::ColourGradient face(Colour(0xffffffff), c.x - k * 0.5f, c.y - k * 0.8f, Colour(0xff7d93a8), c.x + k * 0.6f, c.y + k, true);
        face.addColour(0.55, Colour(0xffc8d6e3));
        g.setGradientFill(face); g.fillEllipse(c.x - k, c.y - k, k * 2, k * 2);
        g.setColour(Colour(0x88324a60)); g.drawEllipse(c.x - k, c.y - k, k * 2, k * 2, 1);
        g.setColour(kInk); g.drawLine({c.getPointOnCircumference(k * 0.35f, a), c.getPointOnCircumference(k * 0.9f, a)}, 2.6f);
    }
    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const Colour&, bool over, bool down) override {
        const auto r = b.getLocalBounds().toFloat().reduced(1);
        chrome(g, r, juce::jmin(9.0f, r.getHeight() * 0.45f));
        if (b.getToggleState()) { g.setColour(kAccent.withAlpha(0.45f)); g.fillRoundedRectangle(r, 8); }
        if (over || down) { g.setColour(Colour(down ? 0x33204060 : 0x44ffffff)); g.fillRoundedRectangle(r, 8); }
    }
    void drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override {
        chrome(g, {1.0f, 1.0f, w - 2.0f, h - 2.0f}, 8);
        juce::Path p; p.addTriangle(w - 17.0f, h * 0.42f, w - 9.0f, h * 0.42f, w - 13.0f, h * 0.62f);
        g.setColour(kInk); g.fillPath(p);
    }
    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool, bool) override {
        const float h = 18, y = (b.getHeight() - h) * 0.5f; const bool on = b.getToggleState();
        const juce::Rectangle<float> t(2, y, 36, h);
        g.setColour(on ? kAccent : Colour(0xff8fa2b5)); g.fillRoundedRectangle(t, h / 2);
        chrome(g, {on ? t.getRight() - h : t.getX(), y, h, h}, h / 2);
        g.setColour(kInk); g.setFont(12.5f); g.drawText(b.getButtonText(), 44, 0, b.getWidth() - 44, b.getHeight(), juce::Justification::centredLeft);
    }
};

struct Knob : juce::Component {
    juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::String title;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link;
    void attach(PolyProcessor& p, int index, juce::Component* popupParent) {
        title = u8s(pc::params()[size_t(index)].name);
        addAndMakeVisible(slider);
        link = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.state, pc::params()[size_t(index)].id, slider);
        slider.setDoubleClickReturnValue(true, pc::params()[size_t(index)].def);
        slider.setVelocityModeParameters(0.35, 1, 0.0, true, juce::ModifierKeys::Flags(juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::shiftModifier | juce::ModifierKeys::commandModifier));
        slider.setPopupDisplayEnabled(true, false, popupParent);
    }
    void resized() override { slider.setBounds(getLocalBounds().withTrimmedBottom(16)); }
    void paint(juce::Graphics& g) override {
        g.setColour(kInk); g.setFont(12.0f);
        g.drawFittedText(title, getLocalBounds().removeFromBottom(16), juce::Justification::centred, 1);
    }
};

// Static casing with the electronics showing through; rendered once into an image.
struct Body : juce::Component {
    void paint(juce::Graphics& g) override {
        const auto all = getLocalBounds().toFloat();
        g.setGradientFill({Colour(0xffd9e6f2), 0, 0, Colour(0xff8aa6c1), all.getWidth() * 0.3f, all.getHeight(), false}); g.fillAll();
        juce::Random r(2000);
        for (int i = 0; i < 90; ++i) {                                  // circuit traces
            float x = r.nextInt(kW), y = 40.0f + r.nextInt(kH - 40); juce::Path p; p.startNewSubPath(x, y);
            for (int s = 0; s < 3; ++s) { const float d = 20.0f + r.nextInt(70); if (s & 1) y += r.nextBool() ? d : -d; else x += r.nextBool() ? d : -d; p.lineTo(x, y); }
            g.setColour(Colour(i % 3 ? 0x33287a78 : 0x33b08a3a)); g.strokePath(p, juce::PathStrokeType(2.0f)); g.fillEllipse(x - 3, y - 3, 6, 6);
        }
        for (int i = 0; i < 16; ++i) {                                  // chips
            const juce::Rectangle<float> c(float(r.nextInt(kW - 70)), 50.0f + r.nextInt(kH - 100), 36.0f + r.nextInt(34), 22.0f + r.nextInt(18));
            g.setColour(Colour(0x40142434)); g.fillRoundedRectangle(c, 3);
            g.setColour(Colour(0x55d8dfe6)); for (float x = c.getX() + 4; x < c.getRight() - 3; x += 7) { g.fillRect(x, c.getY() - 5, 3.0f, 5.0f); g.fillRect(x, c.getBottom(), 3.0f, 5.0f); }
        }
        g.setColour(Colour(0x40e8f6ff)); g.fillRect(all);               // the plastic tint
        juce::Path gloss; gloss.startNewSubPath(0, 34); gloss.lineTo(kW, 34); gloss.lineTo(kW, 90); gloss.cubicTo(700, 40, 400, 220, 0, 250); gloss.closeSubPath();
        g.setColour(Colour(0x2cffffff)); g.fillPath(gloss);
        chrome(g, {0, 0, float(kW), 34}, 0);
        chrome(g, {216, 44, 578, 160}, 20);                             // LCD bezel
        plastic(g, {14, 214, 340, 232}, u8s("СЛОЙ 1 · ЖИДКАЯ ВОЛНА"));
        plastic(g, {14, 454, 340, 118}, u8s("СЛОЙ 2 · СТЕКЛО И МЕТАЛЛ"));
        plastic(g, {362, 214, 376, 358}, u8s("КАПЛЯ РТУТИ"));
        plastic(g, {746, 214, 340, 358}, u8s("МАКРОСЫ"));
        plastic(g, {14, 580, 150, 128}, u8s("РЕЖИМ"));
        plastic(g, {172, 580, 250, 128}, u8s("АРПЕДЖИАТОР / ГЕЙТ"));
        plastic(g, {430, 580, 170, 128}, u8s("ХАРАКТЕР"));
        plastic(g, {608, 580, 478, 128}, u8s("ГЛЯНЦЕВАЯ ЦЕПЬ"));
        for (int i = 0; i < 2; ++i) {                                   // screws and speaker holes
            const float x = i ? 940.0f : 60.0f;
            g.setColour(Colour(0x66203040)); for (int a = 0; a < 9; ++a) for (int b = 0; b < 8; ++b) g.fillEllipse(x + a * 12.0f, 76.0f + b * 12.0f, 5, 5);
        }
    }
};

struct Screen : juce::Component {
    PolyProcessor& proc; std::function<void()> onClick;
    juce::dsp::FFT fft { 11 }; std::array<float, 4096> data {}; std::array<float, 56> bars {};
    explicit Screen(PolyProcessor& p) : proc(p) { setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void mouseDown(const juce::MouseEvent&) override { if (onClick) onClick(); }
    void update() {
        data.fill(0);
        const int start = proc.scopePos.load();
        for (int i = 0; i < 2048; ++i) data[size_t(i)] = proc.scope[size_t((start + i) & 2047)].load() * float(0.5 - 0.5 * std::cos(2 * pc::kPi * i / 2048));
        fft.performFrequencyOnlyForwardTransform(data.data());
        for (int b = 0; b < 56; ++b) {
            const int lo = int(std::pow(2.0, 1 + b * 8.6 / 56)), hi = juce::jmax(lo + 1, int(std::pow(2.0, 1 + (b + 1) * 8.6 / 56)));
            float m = 0; for (int i = lo; i < hi && i < 1024; ++i) m = juce::jmax(m, data[size_t(i)]);
            const float v = juce::jlimit(0.0f, 1.0f, (juce::Decibels::gainToDecibels(m / 512.0f, -90.0f) + 72) / 72);
            bars[size_t(b)] = juce::jmax(v, bars[size_t(b)] * 0.82f);
        }
        repaint();
    }
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat();
        g.setColour(kLcd); g.fillRoundedRectangle(r, 8);
        g.setColour(kLcdOn); g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 18.0f, juce::Font::bold)));
        g.drawText(proc.presetName, 12, 6, getWidth() - 150, 22, juce::Justification::centredLeft);
        g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain)));
        g.drawText(proc.category.toUpperCase() + "  VOICES " + juce::String(proc.voices.load()), getWidth() - 200, 8, 188, 18, juce::Justification::centredRight);
        const float w = (r.getWidth() - 24) / 56, floor = r.getBottom() - 10, height = r.getHeight() - 44;
        for (int b = 0; b < 56; ++b) for (int s = 0; s < 14; ++s) {      // pixel blocks
            g.setColour(kLcdOn.withAlpha(s < int(bars[size_t(b)] * 14 + 0.5f) || s == 0 ? 0.95f : 0.09f));
            g.fillRect(12 + b * w, floor - (s + 1) * height / 14, w - 2, height / 14 - 1.5f);
        }
    }
};

// X/Y pad with the mercury drop. Dragging moves the two morph parameters.
struct Pad : juce::Component {
    PolyProcessor& proc; juce::RangedAudioParameter* px; juce::RangedAudioParameter* py; float x = 0.35f, y = 0.35f, phase = 0;
    explicit Pad(PolyProcessor& p) : proc(p), px(p.state.getParameter("x")), py(p.state.getParameter("y")) { setMouseCursor(juce::MouseCursor::CrosshairCursor); }
    void set(const juce::MouseEvent& e) {
        px->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, e.position.x / getWidth()));
        py->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, 1 - e.position.y / getHeight()));
    }
    void mouseDown(const juce::MouseEvent& e) override { px->beginChangeGesture(); py->beginChangeGesture(); set(e); }
    void mouseDrag(const juce::MouseEvent& e) override { set(e); }
    void mouseUp(const juce::MouseEvent&) override { px->endChangeGesture(); py->endChangeGesture(); }
    void mouseDoubleClick(const juce::MouseEvent&) override { px->setValueNotifyingHost(px->getDefaultValue()); py->setValueNotifyingHost(py->getDefaultValue()); }
    void update() {
        const bool live = proc.voices.load() > 0 || *proc.state.getRawParameterValue("drift") > 0.5f;
        const float tx = live ? proc.shownX.load() : px->getValue(), ty = live ? proc.shownY.load() : py->getValue();
        x += (tx - x) * 0.4f; y += (ty - y) * 0.4f; phase += 0.09f; repaint();
    }
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat();
        g.setGradientFill({Colour(0xff17344a), 0, 0, Colour(0xff4f7a99), r.getRight(), r.getBottom(), false}); g.fillRoundedRectangle(r, 14);
        g.setColour(Colour(0x22ffffff));
        for (int i = 1; i < 8; ++i) { g.drawVerticalLine(int(r.getWidth() * i / 8), 6, r.getBottom() - 6); g.drawHorizontalLine(int(r.getHeight() * i / 8), 6, r.getRight() - 6); }
        g.setColour(Colour(0xbbdff4ff)); g.setFont(12.0f);
        g.drawText(u8s("мягкий пластик"), getLocalBounds().reduced(8), juce::Justification::centredLeft);
        g.drawText(u8s("звонкий металл"), getLocalBounds().reduced(8), juce::Justification::centredRight);
        g.drawText(u8s("широко и далеко"), getLocalBounds().reduced(8), juce::Justification::centredTop);
        g.drawText(u8s("сухо и близко"), getLocalBounds().reduced(8), juce::Justification::centredBottom);
        const juce::Point<float> c(30 + x * (r.getWidth() - 60), 30 + (1 - y) * (r.getHeight() - 60));
        juce::Path drop;
        for (int i = 0; i <= 48; ++i) {
            const float a = i * float(2 * pc::kPi) / 48, rad = 24 * (1 + 0.06f * std::sin(3 * a + phase * 2) + 0.04f * std::sin(5 * a - phase * 3));
            const juce::Point<float> p(c.x + std::cos(a) * rad, c.y + std::sin(a) * rad);
            if (i == 0) drop.startNewSubPath(p); else drop.lineTo(p);
        }
        g.setColour(Colour(0x66000000)); g.fillPath(drop, juce::AffineTransform::translation(4, 7));
        juce::ColourGradient m(Colour(0xffffffff), c.x - 9, c.y - 12, Colour(0xff41566b), c.x + 14, c.y + 22, true);
        m.addColour(0.45, Colour(0xffb9cad9)); m.addColour(0.75, Colour(0xff6d86a0));
        g.setGradientFill(m); g.fillPath(drop);
        g.setColour(Colour(0xddffffff)); g.fillEllipse(c.x - 13, c.y - 15, 11, 8);
    }
};

// Serum-style preset browser laid over the instrument.
struct Browser : juce::Component, juce::ListBoxModel {
    PolyProcessor& proc;
    std::vector<PresetEntry> all, shown;
    juce::TextEditor search; juce::ListBox list { {}, this };
    juce::TextButton folder, close; juce::ToggleButton audition;
    juce::OwnedArray<juce::TextButton> tabs; juce::String tab;
    std::unique_ptr<juce::FileChooser> chooser; std::function<void()> onClose;
    explicit Browser(PolyProcessor& p) : proc(p) {
        addAndMakeVisible(search); search.setTextToShowWhenEmpty(u8s("Поиск пресета..."), Colour(0xff6a7f93)); search.onTextChange = [this] { filter(); };
        addAndMakeVisible(list); list.setRowHeight(28);
        addAndMakeVisible(folder); folder.setButtonText(u8s("Папка..."));
        folder.onClick = [this] {
            chooser = std::make_unique<juce::FileChooser>(u8s("Корневая папка пресетов"), proc.root());
            juce::Component::SafePointer<Browser> safe(this);
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe](const juce::FileChooser& c) {
                if (safe != nullptr && c.getResult().isDirectory()) { safe->proc.setRoot(c.getResult()); safe->proc.ensureFactory(); safe->refresh(); }
            });
        };
        addAndMakeVisible(close); close.setButtonText(u8s("Закрыть")); close.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible(audition); audition.setButtonText("Audition"); audition.setToggleState(true, juce::dontSendNotification);
        juce::StringArray names { u8s("Все"), u8s("★ Избранное") };
        for (auto* c : pc::categories()) names.add(c);
        for (auto& n : names) {
            auto* b = tabs.add(new juce::TextButton(n)); addAndMakeVisible(b);
            b->setRadioGroupId(7); b->setClickingTogglesState(true);
            b->onClick = [this, b] { if (b->getToggleState()) { tab = b->getButtonText(); filter(); } };
        }
        tabs[0]->setToggleState(true, juce::dontSendNotification); tab = names[0];
    }
    void refresh() { all = proc.scan(); filter(); }
    void filter() {
        shown.clear();
        const auto q = search.getText().trim();
        for (auto& e : all) {
            if (q.isNotEmpty() && !e.name.containsIgnoreCase(q)) continue;
            if (tab == tabs[1]->getButtonText() ? !proc.isFavourite(e) : tab != tabs[0]->getButtonText() && e.category != tab) continue;
            shown.push_back(e);
        }
        list.updateContent(); list.repaint(); repaint();
    }
    int getNumRows() override { return int(shown.size()); }
    void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool) override {
        if (row < 0 || row >= int(shown.size())) return;
        const auto& e = shown[size_t(row)];
        const bool current = e.name == proc.presetName && e.category == proc.category;
        g.setColour(current ? kAccent.withAlpha(0.4f) : Colour(row & 1 ? 0x22ffffff : 0x44ffffff)); g.fillRoundedRectangle(2, 1, w - 4.0f, h - 2.0f, 6);
        g.setColour(proc.isFavourite(e) ? Colour(0xffd08a00) : Colour(0xff7b8fa3)); g.setFont(18.0f);
        g.drawText(u8s(proc.isFavourite(e) ? "★" : "☆"), 10, 0, 24, h, juce::Justification::centred);
        g.setColour(kInk); g.setFont(14.0f); g.drawText(e.name, 44, 0, w - 160, h, juce::Justification::centredLeft);
        g.setColour(Colour(0xff55697d)); g.setFont(12.0f); g.drawText(e.category, w - 110, 0, 100, h, juce::Justification::centredRight);
    }
    void listBoxItemClicked(int row, const juce::MouseEvent& m) override {
        if (row < 0 || row >= int(shown.size())) return;
        const auto e = shown[size_t(row)];
        if (m.x < 40) { proc.toggleFavourite(e); filter(); return; }
        if (proc.load(e) && audition.getToggleState()) proc.auditionRequest = e.category == "Basses" ? 36 : 60;
        list.repaint();
    }
    void paint(juce::Graphics& g) override {
        g.setColour(Colour(0xf2cddcea)); g.fillRoundedRectangle(getLocalBounds().toFloat(), 18);
        g.setColour(Colour(0xaa3d5872)); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 18, 1.5f);
        g.setColour(kInk); g.setFont(12.0f);
        g.drawText(proc.root().getFullPathName(), 20, getHeight() - 30, getWidth() - 40, 20, juce::Justification::centredLeft);
        if (shown.empty()) g.drawText(u8s("Здесь пока пусто"), list.getBounds(), juce::Justification::centred);
    }
    void resized() override {
        search.setBounds(200, 18, 420, 30); audition.setBounds(640, 18, 120, 30);
        folder.setBounds(getWidth() - 230, 18, 100, 30); close.setBounds(getWidth() - 120, 18, 100, 30);
        for (int i = 0; i < tabs.size(); ++i) tabs[i]->setBounds(20, 62 + i * 38, 160, 32);
        list.setBounds(200, 60, getWidth() - 220, getHeight() - 100);
    }
};

struct About : juce::Component {
    juce::HyperlinkButton link; juce::TextButton close { "OK" };
    About() {
        addAndMakeVisible(close); close.onClick = [this] { setVisible(false); };
        if (juce::String(kAuthorLink).isNotEmpty()) { addAndMakeVisible(link); link.setButtonText(kAuthorLink); link.setURL(juce::URL(kAuthorLink)); }
    }
    void paint(juce::Graphics& g) override {
        chrome(g, getLocalBounds().toFloat(), 16);
        g.setColour(kInk); g.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
        g.drawText("MSX PolyChrome 2000", 0, 20, getWidth(), 30, juce::Justification::centred);
        g.setFont(14.0f);
        g.drawText(u8s("Mastex · версия 0.1.0"), 0, 54, getWidth(), 20, juce::Justification::centred);
    }
    void resized() override { link.setBounds(20, 82, getWidth() - 40, 24); close.setBounds(getWidth() / 2 - 40, getHeight() - 44, 80, 28); }
};

// Everything is laid out once at 1100x720; the editor scales this component.
struct Panel : juce::Component {
    PolyProcessor& proc;
    Body body; Screen screen; Pad pad; Browser browser; About about;
    juce::OwnedArray<Knob> knobs; juce::OwnedArray<juce::TextButton> buttons;
    juce::ComboBox arpMode, arpRate, fxType, zoom;
    juce::ToggleButton drift, retro, mono;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeLink, rateLink, fxLink;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> driftLink, retroLink, monoLink;
    std::unique_ptr<juce::AlertWindow> dialog;
    juce::TextButton* a = nullptr; juce::TextButton* b = nullptr; juce::TextButton* hq = nullptr; juce::TextButton* title = nullptr;

    explicit Panel(PolyProcessor& p) : proc(p), screen(p), pad(p), browser(p) {
        setSize(kW, kH);
        addAndMakeVisible(body); body.setBounds(getLocalBounds()); body.setBufferedToImage(true);
        addAndMakeVisible(screen); screen.setBounds(226, 54, 558, 140); screen.onClick = [this] { openBrowser(true); };
        addAndMakeVisible(pad); pad.setBounds(374, 240, 352, 292);

        const int layer1[] = {pc::Wave, pc::Unison, pc::Detune, pc::Spread, pc::OscLevel};
        for (int i = 0; i < 5; ++i) knob(layer1[i], 24 + (i % 3) * 108, 240 + (i / 3) * 100, 102, 94);
        const int layer2[] = {pc::ResoLevel, pc::AirLevel, pc::Laser};
        for (int i = 0; i < 3; ++i) knob(layer2[i], 24 + i * 108, 478, 102, 88);
        const int macros[] = {pc::Punch, pc::Tail, pc::Crystal};
        for (int i = 0; i < 3; ++i) knob(macros[i], 856, 236 + i * 110, 120, 106);
        knob(pc::Glide, 50, 640, 76, 64); knob(pc::Gate, 336, 620, 76, 76);
        const int fx[] = {pc::Chorus, pc::Delay, pc::Reverberation, pc::Maximizer, pc::Volume};
        for (int i = 0; i < 5; ++i) knob(fx[i], 614 + i * 94, 606, 90, 92);

        combo(arpMode, modeLink, pc::ArpMode, 184, 612); combo(arpRate, rateLink, pc::ArpRate, 184, 654);
        combo(fxType, fxLink, pc::FxType, 442, 656);
        toggle(drift, driftLink, "drift", u8s("Авто-дрейф"), {490, 538, 130, 28});
        toggle(retro, retroLink, "retro", "Retro Bit", {444, 612, 140, 30});
        toggle(mono, monoLink, "mono", "Mono Legato", {26, 606, 132, 28});

        button("MSX", {6, 4, 52, 26}, [this] { about.setVisible(true); about.toFront(false); });
        button("<", {392, 4, 34, 26}, [this] { proc.stepPreset(-1); });
        title = button({}, {430, 4, 240, 26}, [this] { openBrowser(!browser.isVisible()); });
        button(">", {674, 4, 34, 26}, [this] { proc.stepPreset(1); });
        button("Save", {712, 4, 56, 26}, [this] { askSave(); });
        button("Undo", {808, 4, 50, 26}, [this] { proc.undo.undo(); });
        button("Redo", {860, 4, 50, 26}, [this] { proc.undo.redo(); });
        a = button("A", {914, 4, 30, 26}, [this] { proc.compare(0); });
        b = button("B", {946, 4, 30, 26}, [this] { proc.compare(1); });
        hq = button("HQ", {980, 4, 38, 26}, [this] { proc.setHighQuality(!proc.highQuality()); });
        addAndMakeVisible(zoom); zoom.setBounds(1022, 4, 72, 26); zoom.addItemList({"100%", "125%", "150%"}, 1); zoom.setTextWhenNothingSelected("Zoom");
        // hardware keys beside the screen
        button("<", {804, 58, 56, 40}, [this] { proc.stepPreset(-1); });
        button(">", {866, 58, 56, 40}, [this] { proc.stepPreset(1); });
        button("SAVE", {804, 106, 118, 36}, [this] { askSave(); });
        button("BROWSE", {804, 150, 118, 36}, [this] { openBrowser(!browser.isVisible()); });

        addChildComponent(browser); browser.setBounds(14, 214, kW - 28, kH - 226); browser.onClose = [this] { openBrowser(false); };
        addChildComponent(about); about.setBounds(kW / 2 - 170, 230, 340, 170);
        tick();
    }
    void knob(int index, int x, int y, int w, int h) { auto* k = knobs.add(new Knob()); addAndMakeVisible(k); k->setBounds(x, y, w, h); k->attach(proc, index, this); }
    juce::TextButton* button(const juce::String& text, juce::Rectangle<int> r, std::function<void()> action) {
        auto* btn = buttons.add(new juce::TextButton(text)); addAndMakeVisible(btn); btn->setBounds(r); btn->onClick = std::move(action); return btn;
    }
    void combo(juce::ComboBox& c, std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& link, int index, int x, int y) {
        addAndMakeVisible(c); c.setBounds(x, y, index == pc::FxType ? 146 : 146, 32);
        c.addItemList(juce::StringArray::fromTokens(u8s(pc::params()[size_t(index)].choices), "|", ""), 1);
        link = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(proc.state, pc::params()[size_t(index)].id, c);
    }
    void toggle(juce::ToggleButton& t, std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>& link, const char* id, const juce::String& text, juce::Rectangle<int> r) {
        addAndMakeVisible(t); t.setButtonText(text); t.setBounds(r);
        link = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.state, id, t);
    }
    void openBrowser(bool open) { if (open) { browser.refresh(); browser.toFront(false); } browser.setVisible(open); }
    void askSave() {
        dialog = std::make_unique<juce::AlertWindow>(u8s("Сохранить пресет"), juce::String(), juce::MessageBoxIconType::NoIcon);
        dialog->addTextEditor("name", proc.presetName, u8s("Название"));
        juce::StringArray cats; for (auto* c : pc::categories()) cats.add(c);
        dialog->addComboBox("cat", cats, u8s("Категория")); dialog->getComboBoxComponent("cat")->setText(proc.category);
        dialog->addButton(u8s("Сохранить"), 1, juce::KeyPress(juce::KeyPress::returnKey));
        dialog->addButton(u8s("Отмена"), 0, juce::KeyPress(juce::KeyPress::escapeKey));
        dialog->setLookAndFeel(&getLookAndFeel());
        addAndMakeVisible(*dialog); dialog->setCentrePosition(kW / 2, kH / 2);
        dialog->enterModalState(true, juce::ModalCallbackFunction::create([safe = SafePointer<Panel>(this)](int result) {
            if (safe == nullptr || safe->dialog == nullptr) return;
            if (result == 1) {
                safe->proc.save(safe->dialog->getTextEditorContents("name"), safe->dialog->getComboBoxComponent("cat")->getText());
                if (safe->browser.isVisible()) safe->browser.refresh();
            }
            safe->dialog->setVisible(false);
        }), false);
    }
    void tick() {
        if (!juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) proc.undo.beginNewTransaction();
        screen.update(); pad.update();
        title->setButtonText(proc.presetName);
        a->setToggleState(proc.activeSlot == 0, juce::dontSendNotification); b->setToggleState(proc.activeSlot == 1, juce::dontSendNotification);
        hq->setToggleState(proc.highQuality(), juce::dontSendNotification);
    }
    void paintOverChildren(juce::Graphics& g) override {
        g.setColour(kInk); g.setFont(juce::Font(juce::FontOptions(17.0f, juce::Font::bold | juce::Font::italic)));
        g.drawText("PolyChrome 2000", 66, 4, 200, 26, juce::Justification::centredLeft);
    }
};
}

class PolyEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit PolyEditor(PolyProcessor& p) : AudioProcessorEditor(p) {
        setLookAndFeel(&look);
        p.ensureFactory();
        panel = std::make_unique<ui::Panel>(p);
        addAndMakeVisible(*panel);
        panel->zoom.onChange = [this] { const float s = 0.75f + 0.25f * panel->zoom.getSelectedId(); setSize(int(ui::kW * s), int(ui::kH * s)); };
        setResizable(true, true);
        setResizeLimits(ui::kW * 3 / 4, ui::kH * 3 / 4, ui::kW * 2, ui::kH * 2);
        getConstrainer()->setFixedAspectRatio(double(ui::kW) / ui::kH);
        setSize(ui::kW, ui::kH);
        startTimerHz(30);
    }
    ~PolyEditor() override { stopTimer(); panel.reset(); setLookAndFeel(nullptr); }
    void resized() override { if (panel) panel->setTransform(juce::AffineTransform::scale(getWidth() / float(ui::kW), getHeight() / float(ui::kH))); }
    void showBrowser() { panel->openBrowser(true); }
private:
    void timerCallback() override { panel->tick(); }
    ui::Look look;
    std::unique_ptr<ui::Panel> panel;
};
