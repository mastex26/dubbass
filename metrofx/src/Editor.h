// The metro map window.
namespace ui {
const juce::uint32 kColours[9] = {0xffe42518, 0xff2db34a, 0xffffc61a, 0xfff07e24, 0xff8e479c, 0xff19c1f3, 0xff945b2c, 0xff0072ba, 0xff55c2c3};
const char* const kLineNames[9] = {"Красная · сатурация", "Зелёная · фильтры", "Жёлтая · динамика", "Оранжевая · питч и гранулы",
    "Фиолетовая · модуляция", "Голубая · стерео и лоу-фай", "Кольцевая · дилей", "Синяя · реверберация", "БКЛ · мастер"};
const float kLaneY[8] = {90, 180, 270, 360, 450, 540, 680, 830};
constexpr float kInX = 110, kStartX = 220, kEndX = 1100, kMasterX = 1360;

inline juce::Point<float> stationPos(int k) {
    const int line = stations()[size_t(k)].line;
    if (line == Master) return {kMasterX, 225.0f + 190.0f * float(k - 27)};
    if (line == Brown) { static const float x[6] = {430, 620, 810, 810, 620, 430}; const int i = k - 18; return {x[i], i < 3 ? 602.0f : 758.0f}; }
    int index = 0; for (int i = 0; i < k; ++i) index += stations()[size_t(i)].line == line;
    return {420.0f + 250.0f * float(index), kLaneY[line]};
}
inline juce::Path transferPath(int a, int b) {
    const float ya = kLaneY[a], yb = kLaneY[b], gy = b == Brown ? 668.0f + float(a) * 3.0f : b == Blue ? 800.0f - float(a) * 1.5f : yb - 34.0f - float(a) * 2.5f, d = gy > ya ? 1.0f : -1.0f, x = kEndX + 22 + float(a) * 9;
    juce::Path p;
    p.startNewSubPath(kEndX, ya); p.lineTo(x, ya + d * (x - kEndX)); p.lineTo(x, gy - d * 16); p.lineTo(x - 16, gy);
    p.lineTo(kStartX + std::abs(yb - gy), gy); p.lineTo(kStartX, yb);
    return p;
}

class Map : public juce::Component, private juce::Timer {
public:
    MetroProcessor& proc;
    std::function<void(int)> onSelect;
    int selected = 0;
    explicit Map(MetroProcessor& p) : proc(p) { startTimerHz(30); }

    void flyTo(int k) { select(k); target = stationPos(k); targetZoom = 1.9f; flying = true; }
    void showAll() { target = {780, 462}; targetZoom = fitZoom(); flying = true; }
    void resized() override { centre = {780, 462}; zoom = fitZoom(); }
    void select(int k) { selected = k; if (onSelect) onSelect(k); repaint(); }

    void paint(juce::Graphics& g) override {
        const bool night = proc.night;
        const juce::Colour paper(night ? 0xff12141a : 0xfff6f4ee), ink(night ? 0xffe9ebf2 : 0xff1c1d22);
        g.fillAll(paper);
        g.addTransform(view());
        const Settings s = proc.settings();
        auto audible = [&](int line) { return !s.solo || ((s.solo >> line) & 1); };
        const juce::PathStrokeType thick(11.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        auto stroke = [&](const juce::Path& path, juce::Colour c, float alpha, float width = 11.0f) { g.setColour(c.withAlpha(alpha)); g.strokePath(path, juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); };
        // master line (BKL) and the way out
        juce::Path master; master.startNewSubPath(kMasterX, 60); master.lineTo(kMasterX, 740); master.lineTo(kMasterX + 90, 830);
        stroke(master, juce::Colour(kColours[Master]), 1.0f, 15);
        for (int a = 0; a < kLines; ++a) {
            const juce::Colour c(kColours[a]); const float y = kLaneY[a];
            const bool input = (s.inputs >> a) & 1;
            bool onward = false; for (int b = a + 1; b < kLines; ++b) onward = onward || s.linked(a, b);
            const float alpha = audible(a) ? 1.0f : 0.25f;
            juce::Path in; in.startNewSubPath(kInX, y); in.lineTo(kStartX, y); stroke(in, c, input ? alpha : 0.25f);
            juce::Path body;
            if (a == Brown) {
                body.startNewSubPath(kStartX, y); body.lineTo(302, y); body.lineTo(380, 602); body.lineTo(860, 602); body.lineTo(938, y); body.lineTo(kEndX, y);
                body.startNewSubPath(302, y); body.lineTo(380, 758); body.lineTo(860, 758); body.lineTo(938, y);
            } else { body.startNewSubPath(kStartX, y); body.lineTo(kEndX, y); }
            stroke(body, c, alpha);
            juce::Path out; out.startNewSubPath(kEndX, y); out.lineTo(kMasterX, y); stroke(out, c, onward ? 0.14f : alpha);
            // terminals
            dot(g, {kInX, y}, 17, input ? c : paper, c);
            g.setColour(input ? juce::Colours::white : ink); g.setFont(juce::FontOptions(14.0f, juce::Font::bold)); g.drawText("IN", int(kInX) - 17, int(y) - 9, 34, 18, juce::Justification::centred);
            dot(g, {kStartX, y}, 9, paper, ink); dot(g, {kEndX, y}, 11, paper, ink);
            if ((s.solo >> a) & 1) { g.setColour(c); g.drawText("SOLO", 20, int(y) - 9, 60, 18, juce::Justification::centredRight); }
        }
        for (int a = 0; a < kLines; ++a) for (int b = 0; b < kLines; ++b) if (s.linked(a, b)) {
            auto path = transferPath(a, b); const juce::Colour c(kColours[a]);
            if (b <= a) { juce::Path dashed; const float dashes[] = {14.0f, 9.0f}; juce::PathStrokeType(6.0f).createDashedStroke(dashed, path, dashes, 2); g.setColour(c); g.fillPath(dashed); }
            else stroke(path, c, 0.9f, 6);
        }
        if (linkFrom >= 0) { juce::Path p; p.startNewSubPath(kEndX, kLaneY[linkFrom]); p.lineTo(mouse); stroke(p, juce::Colour(kColours[linkFrom]), 0.8f, 4); }

        for (int k = 0; k < kStations; ++k) {
            const auto& info = stations()[size_t(k)]; const auto at = stationPos(k); const juce::Colour c(kColours[info.line]);
            const bool on = s.on[size_t(k)], alarm = proc.alarm[size_t(k)];
            const float radius = 19.0f + 9.0f * s.value[size_t(k)][0];
            g.setColour((alarm ? juce::Colours::red : c).withAlpha(on ? 0.9f : 0.25f)); g.drawEllipse(at.x - radius, at.y - radius, radius * 2, radius * 2, 2.5f);
            if (on) { g.setColour(c.withAlpha(0.18f)); g.fillEllipse(at.x - radius, at.y - radius, radius * 2, radius * 2); }
            dot(g, at, 13, on ? paper : juce::Colour(night ? 0xff3a3d46 : 0xffb9b7b0), alarm ? juce::Colours::red : on ? c : ink.withAlpha(0.4f));
            if (on) { g.setColour(c); g.fillEllipse(at.x - 5, at.y - 5, 10, 10); }
            if (k == selected) { g.setColour(ink); g.drawEllipse(at.x - radius - 5, at.y - radius - 5, radius * 2 + 10, radius * 2 + 10, 1.5f); }
            const juce::String name = alarm ? U("ЗАКРЫТО НА РЕМОНТ") : U(info.name);
            const juce::Font font(juce::FontOptions(17.0f, juce::Font::bold)); g.setFont(font);
            const float w = juce::GlyphArrangement::getStringWidth(font, name) + 10;
            juce::Rectangle<float> label(at.x - w / 2, at.y + radius + 2, w, 20);
            if (info.line == Brown && k >= 21) label.setY(at.y - radius - 22);   // ring names sit inside the ring
            if (info.line == Master) label.setPosition(at.x + radius + 6, at.y - 10);
            g.setColour(paper.withAlpha(0.85f)); g.fillRoundedRectangle(label, 4);
            g.setColour(alarm ? juce::Colours::red : ink.withAlpha(on ? 1.0f : 0.55f)); g.drawText(name, label, juce::Justification::centred);
        }
        const juce::Point<float> exit(kMasterX + 90, 830);
        dot(g, exit, 26, paper, juce::Colour(kColours[Master]));
        g.setColour(ink); g.setFont(juce::FontOptions(17.0f, juce::Font::bold)); g.drawText("OUT", int(exit.x) - 26, int(exit.y) - 10, 52, 20, juce::Justification::centred);
        g.drawText("WET " + juce::String(juce::roundToInt(s.dryWet * 100)) + "%", int(exit.x) - 50, int(exit.y) + 32, 100, 20, juce::Justification::centred);
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override {
        const auto at = toMap(e.position); const float step = w.isReversed ? -w.deltaY : w.deltaY;
        if (const int k = stationAt(at); k >= 0) { nudge(valueId(k, 0), step * 0.25f); select(k); return; }
        if (at.getDistanceFrom({kMasterX + 90, 830}) < 34) { nudge("dryWet", step * 0.25f); return; }
        flying = false; zoom = juce::jlimit(fitZoom() * 0.8f, 4.0f, zoom * std::pow(1.6f, step));
        centre += at - toMap(e.position);                // keep the point under the cursor
        repaint();
    }
    void mouseDown(const juce::MouseEvent& e) override {
        const auto at = toMap(e.position); mouse = at; linkFrom = -1; panning = false; flying = false;
        if (e.mods.isPopupMenu()) { if (const int line = lineAt(at); line >= 0) proc.solo = proc.solo ^ (1u << line); repaint(); return; }
        if (const int k = stationAt(at); k >= 0) { proc.set(onId(k), proc.settings().on[size_t(k)] ? 0.0f : 1.0f); select(k); return; }
        for (int a = 0; a < kLines; ++a) {
            if (at.getDistanceFrom({kInX, kLaneY[a]}) < 22) { proc.set(inId(a), (proc.settings().inputs >> a) & 1 ? 0.0f : 1.0f); repaint(); return; }
            if (at.getDistanceFrom({kEndX, kLaneY[a]}) < 18) { linkFrom = a; return; }
        }
        for (int a = 0; a < kLines; ++a) for (int b = 0; b < kLines; ++b) if (proc.settings().linked(a, b)) {
            const auto path = transferPath(a, b); juce::Point<float> near; path.getNearestPoint(at, near);
            if (near.getDistanceFrom(at) < 7) { proc.transfers = proc.transfers & ~(uint64_t(1) << (a * 8 + b)); repaint(); return; }
        }
        panning = true; panStart = centre;
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (panning) centre = panStart - juce::Point<float>(float(e.getDistanceFromDragStartX()), float(e.getDistanceFromDragStartY())) / zoom;
        mouse = toMap(e.position); repaint();
    }
    void mouseUp(const juce::MouseEvent& e) override {
        const auto at = toMap(e.position);
        if (linkFrom >= 0) for (int b = 0; b < kLines; ++b) if (at.getDistanceFrom({kStartX, kLaneY[b]}) < 30) proc.transfers = proc.transfers ^ (uint64_t(1) << (linkFrom * 8 + b));
        linkFrom = -1; panning = false; repaint();
    }

private:
    float fitZoom() const { return juce::jmin(float(getWidth()) / 1520.0f, float(getHeight()) / 890.0f); }
    juce::AffineTransform view() const { return juce::AffineTransform::translation(-centre.x, -centre.y).scaled(zoom).translated(getWidth() / 2.0f, getHeight() / 2.0f); }
    juce::Point<float> toMap(juce::Point<float> p) const { return p.transformedBy(view().inverted()); }
    static void dot(juce::Graphics& g, juce::Point<float> p, float r, juce::Colour fill, juce::Colour ring) {
        g.setColour(fill); g.fillEllipse(p.x - r, p.y - r, r * 2, r * 2); g.setColour(ring); g.drawEllipse(p.x - r, p.y - r, r * 2, r * 2, 4);
    }
    int stationAt(juce::Point<float> p) const { for (int k = 0; k < kStations; ++k) if (stationPos(k).getDistanceFrom(p) < 24) return k; return -1; }
    int lineAt(juce::Point<float> p) const {
        if (const int k = stationAt(p); k >= 0 && stations()[size_t(k)].line != Master) return stations()[size_t(k)].line;
        if (p.x < kInX - 30 || p.x > kEndX + 20) return -1;
        if (p.y > 590 && p.y < 770) return Brown;
        for (int a = 0; a < kLines; ++a) if (std::abs(p.y - kLaneY[a]) < 16) return a;
        return -1;
    }
    void nudge(const juce::String& id, float by) { auto* p = proc.state.getParameter(id); p->beginChangeGesture(); p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, p->getValue() + by)); p->endChangeGesture(); repaint(); }
    void timerCallback() override {
        if (flying) { centre += (target - centre) * 0.18f; zoom += (targetZoom - zoom) * 0.18f; if (centre.getDistanceFrom(target) < 1 && std::abs(zoom - targetZoom) < 0.005f) flying = false; }
        repaint();
    }
    juce::Point<float> centre{780, 462}, target, panStart, mouse; float zoom = 0.7f, targetZoom = 1; bool flying = false, panning = false; int linkFrom = -1;
};

struct Look : juce::LookAndFeel_V4 {
    void theme(bool night) {
        const juce::Colour paper(night ? 0xff1c1f27 : 0xffffffff), ink(night ? 0xffe9ebf2 : 0xff1c1d22), edge(night ? 0xff3b404c : 0xffc9c6bd);
        setColour(juce::TextButton::buttonColourId, paper); setColour(juce::TextButton::textColourOffId, ink); setColour(juce::TextButton::textColourOnId, juce::Colours::white); setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff0072ba));
        setColour(juce::ComboBox::backgroundColourId, paper); setColour(juce::ComboBox::textColourId, ink); setColour(juce::ComboBox::outlineColourId, edge); setColour(juce::ComboBox::arrowColourId, ink);
        setColour(juce::TextEditor::backgroundColourId, paper); setColour(juce::TextEditor::textColourId, ink); setColour(juce::TextEditor::outlineColourId, edge); setColour(juce::CaretComponent::caretColourId, ink);
        setColour(juce::PopupMenu::backgroundColourId, paper); setColour(juce::PopupMenu::textColourId, ink); setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff0072ba));
        setColour(juce::Label::textColourId, ink); setColour(juce::Slider::textBoxTextColourId, ink); setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour(juce::Slider::backgroundColourId, edge); setColour(juce::Slider::thumbColourId, ink);
    }
};
}

class MetroEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit MetroEditor(MetroProcessor& p) : AudioProcessorEditor(p), proc(p), map(p) {
        look.theme(p.night); setLookAndFeel(&look);
        addAndMakeVisible(map);
        int id = 1; for (const auto& r : routes()) routeBox.addItem(U(r.name), id++);
        routeBox.setTextWhenNothingSelected(U("Маршруты"));
        routeBox.onChange = [this] { if (routeBox.getSelectedId() > 0) proc.loadRoute(routeBox.getSelectedId() - 1); };
        search.setTextToShowWhenEmpty(U("Поиск станции..."), juce::Colours::grey);
        search.onTextChange = [this] {
            const auto text = search.getText().trim().toLowerCase(); if (text.length() < 2) return;
            for (int k = 0; k < kStations; ++k) if (U(stations()[size_t(k)].name).toLowerCase().contains(text)) { map.flyTo(k); break; }
        };
        random.setButtonText(U("Поехать наугад")); random.onClick = [this] { proc.randomTrip(); routeBox.setSelectedId(0, juce::dontSendNotification); };
        theme.onClick = [this] { proc.night = !proc.night.load(); applyTheme(); };
        all.setButtonText(U("Вся схема")); all.onClick = [this] { map.showAll(); };
        save.setButtonText(U("Сохранить")); save.onClick = [this] { choose(true); };
        load.setButtonText(U("Загрузить")); load.onClick = [this] { choose(false); };
        power.onClick = [this] { proc.set(onId(map.selected), proc.settings().on[size_t(map.selected)] ? 0.0f : 1.0f); };
        for (auto* c : std::initializer_list<juce::Component*>{&routeBox, &search, &random, &theme, &all, &save, &load, &power, &title, &line}) addAndMakeVisible(c);
        for (int i = 0; i < 5; ++i) { sliders[i].setSliderStyle(juce::Slider::LinearHorizontal); sliders[i].setTextBoxStyle(juce::Slider::TextBoxRight, false, 52, 20); addAndMakeVisible(sliders[i]); addAndMakeVisible(labels[i]); labels[i].setFont(juce::FontOptions(13.0f, juce::Font::bold)); }
        labels[3].setText("DRY / WET", juce::dontSendNotification); labels[4].setText(U("ПЕТЛИ"), juce::dontSendNotification);
        links[3] = std::make_unique<Apvts::SliderAttachment>(p.state, "dryWet", sliders[3]);
        links[4] = std::make_unique<Apvts::SliderAttachment>(p.state, "feedback", sliders[4]);
        for (int i = 3; i < 5; ++i) sliders[i].setColour(juce::Slider::trackColourId, juce::Colour(ui::kColours[Master]));
        percent(sliders[3]); percent(sliders[4]);
        title.setFont(juce::FontOptions(20.0f, juce::Font::bold)); line.setFont(juce::FontOptions(13.0f));
        map.onSelect = [this](int k) { show(k); };
        setResizable(true, true); setResizeLimits(900, 620, 1900, 1300);
        setSize(1180, 800);
        show(0); applyTheme(); startTimerHz(10);
    }
    ~MetroEditor() override { setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override {
        const bool night = proc.night;
        g.fillAll(juce::Colour(night ? 0xff1c1f27 : 0xffffffff));
        g.setColour(juce::Colour(ui::kColours[0])); g.fillRoundedRectangle(14, 10, 34, 34, 17);
        g.setColour(juce::Colours::white); g.setFont(juce::FontOptions(22.0f, juce::Font::bold)); g.drawText("FX", 14, 10, 34, 34, juce::Justification::centred);
        g.setColour(juce::Colour(night ? 0xffe9ebf2 : 0xff1c1d22)); g.drawText("MetroFX", 56, 10, 120, 34, juce::Justification::centredLeft);
        g.setColour(juce::Colour(ui::kColours[stations()[size_t(map.selected)].line])); g.fillRect(0, getHeight() - 140, getWidth(), 7);   // the car stripe
    }
    void resized() override {
        const int w = getWidth(), h = getHeight();
        routeBox.setBounds(180, 12, 190, 30); random.setBounds(378, 12, 140, 30); save.setBounds(526, 12, 100, 30); load.setBounds(632, 12, 100, 30);
        all.setBounds(w - 420, 12, 100, 30); search.setBounds(w - 312, 12, 210, 30); theme.setBounds(w - 94, 12, 80, 30);
        map.setBounds(0, 54, w, h - 194);
        const int top = h - 124;
        title.setBounds(14, top, 240, 26); line.setBounds(14, top + 28, 240, 20); power.setBounds(18, top + 58, 140, 32);
        const int mid = 268, right = w - 320;
        for (int i = 0; i < 3; ++i) { labels[i].setBounds(mid, top + i * 36, 100, 28); sliders[i].setBounds(mid + 100, top + i * 36, right - mid - 130, 28); }
        for (int i = 3; i < 5; ++i) { labels[i].setBounds(right, top + (i - 3) * 44 + 8, 80, 28); sliders[i].setBounds(right + 80, top + (i - 3) * 44 + 8, 226, 28); }
    }
private:
    static void percent(juce::Slider& s) { s.textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v * 100)) + "%"; }; s.updateText(); }
    void show(int k) {
        const auto& info = stations()[size_t(k)];
        title.setText(U(info.name), juce::dontSendNotification); line.setText(U(ui::kLineNames[info.line]), juce::dontSendNotification);
        for (int i = 0; i < 3; ++i) {
            links[i].reset();
            links[i] = std::make_unique<Apvts::SliderAttachment>(proc.state, valueId(k, i), sliders[i]);
            percent(sliders[i]); sliders[i].setColour(juce::Slider::trackColourId, juce::Colour(ui::kColours[info.line]));
            labels[i].setText(info.params[i], juce::dontSendNotification);
        }
        timerCallback(); repaint();
    }
    void applyTheme() {
        look.theme(proc.night); theme.setButtonText(proc.night ? U("День") : U("Ночь"));
        search.applyColourToAllText(juce::Colour(proc.night ? 0xffe9ebf2 : 0xff1c1d22));
        sendLookAndFeelChange(); repaint();
    }
    void timerCallback() override {
        const bool on = proc.settings().on[size_t(map.selected)];
        power.setButtonText(on ? U("Станция открыта") : U("Проезжаем мимо")); power.setToggleState(on, juce::dontSendNotification);
    }
    void choose(bool saving) {
        chooser = std::make_unique<juce::FileChooser>(U(saving ? "Сохранить маршрут" : "Загрузить маршрут"), juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.xml");
        const int flags = juce::FileBrowserComponent::canSelectFiles | (saving ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting : juce::FileBrowserComponent::openMode);
        chooser->launchAsync(flags, [this, saving](const juce::FileChooser& fc) {
            const auto file = fc.getResult(); if (file == juce::File()) return;
            bool ok = false;
            if (saving) { if (const auto x = proc.toXml()) ok = x->writeTo(file.withFileExtension("xml")); }
            else if (const auto x = juce::XmlDocument::parse(file)) { ok = proc.fromXml(*x); if (ok) applyTheme(); }
            if (!ok) juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "MetroFX", U(saving ? "Не удалось сохранить файл" : "Это не маршрут MetroFX"));
            else routeBox.setSelectedId(0, juce::dontSendNotification);
        });
    }

    MetroProcessor& proc;
    ui::Look look;
    ui::Map map;
    juce::ComboBox routeBox;
    juce::TextEditor search;
    juce::TextButton random, theme, all, save, load, power;
    juce::Label title, line, labels[5];
    juce::Slider sliders[5];
    std::unique_ptr<Apvts::SliderAttachment> links[5];
    std::unique_ptr<juce::FileChooser> chooser;
};
