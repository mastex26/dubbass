// Mastex bundle window: top bar, preset browser, About, knobs. Plugins supply the page under the bar.
#pragma once
#include "Shell.h"

namespace msx {
struct Theme { juce::Colour back, panel, text, accent; };

struct Look : juce::LookAndFeel_V4 {
    Theme t;
    explicit Look(Theme theme) : t(theme) {
        for (int id : {int(juce::TextButton::textColourOffId), int(juce::TextButton::textColourOnId), int(juce::ComboBox::textColourId), int(juce::ComboBox::arrowColourId),
                       int(juce::Label::textColourId), int(juce::PopupMenu::textColourId), int(juce::ToggleButton::textColourId), int(juce::TextEditor::textColourId),
                       int(juce::AlertWindow::textColourId), int(juce::CaretComponent::caretColourId), int(juce::BubbleComponent::outlineColourId), int(juce::TooltipWindow::textColourId)})
            setColour(id, t.text);
        setColour(juce::PopupMenu::backgroundColourId, t.panel); setColour(juce::AlertWindow::backgroundColourId, t.panel);
        setColour(juce::TextEditor::backgroundColourId, t.back); setColour(juce::ComboBox::backgroundColourId, t.panel);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, t.accent.withAlpha(0.5f)); setColour(juce::ListBox::backgroundColourId, juce::Colour(0));
        setColour(juce::BubbleComponent::backgroundColourId, t.panel);
    }
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override {
        const auto area = juce::Rectangle<int>(x, y, w, h).toFloat();
        const float r = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f - 4; const auto c = area.getCentre(); const float a = a0 + pos * (a1 - a0);
        const auto colour = s.findColour(juce::Slider::rotarySliderFillColourId);
        juce::Path track, lit;
        track.addCentredArc(c.x, c.y, r, r, 0, a0, a1, true); lit.addCentredArc(c.x, c.y, r, r, 0, a0, a, true);
        g.setColour(t.text.withAlpha(0.12f)); g.strokePath(track, juce::PathStrokeType(3));
        g.setColour(colour.withAlpha(0.25f)); g.strokePath(lit, juce::PathStrokeType(8));
        g.setColour(colour); g.strokePath(lit, juce::PathStrokeType(3));
        g.setColour(t.panel.brighter(0.15f).withAlpha(0.85f)); g.fillEllipse(c.x - r + 6, c.y - r + 6, (r - 6) * 2, (r - 6) * 2);
        g.setColour(t.text); g.drawLine({c.getPointOnCircumference((r - 6) * 0.3f, a), c.getPointOnCircumference(r - 8, a)}, 2.2f);
    }
    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override {
        const auto r = b.getLocalBounds().toFloat().reduced(1);
        g.setColour(b.getToggleState() ? t.accent.withAlpha(0.45f) : t.panel.withAlpha(0.85f)); g.fillRoundedRectangle(r, 6);
        g.setColour(t.text.withAlpha(down ? 0.6f : over ? 0.4f : 0.18f)); g.drawRoundedRectangle(r, 6, 1);
    }
};

struct Knob : juce::Component {
    juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::String title;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link;
    Knob(Processor& p, int index, juce::Component* popupParent) {
        const auto& info = p.spec.params[size_t(index)];
        title = u8(info.name); addAndMakeVisible(slider);
        link = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.state, info.id, slider);
        slider.setDoubleClickReturnValue(true, info.def);
        slider.setVelocityModeParameters(0.35, 1, 0.0, true, juce::ModifierKeys::Flags(juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::shiftModifier | juce::ModifierKeys::commandModifier));
        slider.setPopupDisplayEnabled(true, false, popupParent);
    }
    void resized() override { slider.setBounds(getLocalBounds().withTrimmedBottom(16)); }
    void paint(juce::Graphics& g) override {
        g.setColour(findColour(juce::Label::textColourId)); g.setFont(12.0f);
        g.drawFittedText(title, getLocalBounds().removeFromBottom(16), juce::Justification::centred, 1);
    }
};

struct Browser : juce::Component, juce::ListBoxModel {
    Processor& proc; Theme t;
    std::vector<Entry> all, shown;
    juce::TextEditor search; juce::ListBox list { {}, this };
    juce::TextButton folder, close; juce::ToggleButton audition { "Audition" };
    juce::OwnedArray<juce::TextButton> tabs; juce::String tab;
    std::unique_ptr<juce::FileChooser> chooser; std::function<void()> onClose;
    Browser(Processor& p, Theme theme) : proc(p), t(theme) {
        addAndMakeVisible(search); search.setTextToShowWhenEmpty(u8("Поиск пресета..."), t.text.withAlpha(0.5f)); search.onTextChange = [this] { filter(); };
        addAndMakeVisible(list); list.setRowHeight(28);
        addAndMakeVisible(folder); folder.setButtonText(u8("Папка..."));
        folder.onClick = [this] {
            chooser = std::make_unique<juce::FileChooser>(u8("Корневая папка пресетов"), proc.root());
            juce::Component::SafePointer<Browser> safe(this);
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe](const juce::FileChooser& c) {
                if (safe != nullptr && c.getResult().isDirectory()) { safe->proc.setRoot(c.getResult()); safe->proc.ensureFactory(); safe->refresh(); }
            });
        };
        addAndMakeVisible(close); close.setButtonText(u8("Закрыть")); close.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible(audition); audition.setToggleState(true, juce::dontSendNotification);
        juce::StringArray names { u8("Все"), u8("★ Избранное") };
        for (auto* c : proc.spec.categories) names.add(u8(c));
        for (auto& n : names) {
            auto* b = tabs.add(new juce::TextButton(n)); addAndMakeVisible(b);
            b->setRadioGroupId(7); b->setClickingTogglesState(true);
            b->onClick = [this, b] { if (b->getToggleState()) { tab = b->getButtonText(); filter(); } };
        }
        tabs[0]->setToggleState(true, juce::dontSendNotification); tab = names[0];
    }
    void refresh() { all = proc.scan(); filter(); }
    void filter() {
        shown.clear(); const auto q = search.getText().trim(); const auto favs = proc.favourites();
        for (auto& e : all) {
            if (q.isNotEmpty() && !e.name.containsIgnoreCase(q)) continue;
            if (tab == tabs[1]->getButtonText() ? !favs.contains(e.category + "/" + e.name) : tab != tabs[0]->getButtonText() && e.category != tab) continue;
            shown.push_back(e);
        }
        list.updateContent(); list.repaint(); repaint();
    }
    int getNumRows() override { return int(shown.size()); }
    void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool) override {
        if (row < 0 || row >= int(shown.size())) return;
        const auto& e = shown[size_t(row)];
        const bool fav = proc.favourites().contains(e.category + "/" + e.name);
        g.setColour(e.name == proc.presetName && e.category == proc.category ? t.accent.withAlpha(0.35f) : t.text.withAlpha(row & 1 ? 0.03f : 0.07f));
        g.fillRoundedRectangle(2, 1, w - 4.0f, h - 2.0f, 6);
        g.setColour(fav ? juce::Colour(0xffffc83d) : t.text.withAlpha(0.4f)); g.setFont(18.0f); g.drawText(u8(fav ? "★" : "☆"), 10, 0, 24, h, juce::Justification::centred);
        g.setColour(t.text); g.setFont(14.0f); g.drawText(e.name, 44, 0, w - 160, h, juce::Justification::centredLeft);
        g.setColour(t.text.withAlpha(0.6f)); g.setFont(12.0f); g.drawText(e.category, w - 110, 0, 100, h, juce::Justification::centredRight);
    }
    void listBoxItemClicked(int row, const juce::MouseEvent& m) override {
        if (row < 0 || row >= int(shown.size())) return;
        const auto e = shown[size_t(row)];
        if (m.x < 40) { proc.toggleFavourite(e); filter(); return; }
        if (proc.load(e) && audition.getToggleState()) proc.audition(e);
        list.repaint();
    }
    void paint(juce::Graphics& g) override {
        g.setColour(t.panel.withAlpha(0.97f)); g.fillRoundedRectangle(getLocalBounds().toFloat(), 14);
        g.setColour(t.accent.withAlpha(0.5f)); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 14, 1);
        g.setColour(t.text.withAlpha(0.6f)); g.setFont(12.0f);
        g.drawText(proc.root().getFullPathName(), 20, getHeight() - 28, getWidth() - 40, 20, juce::Justification::centredLeft);
        if (shown.empty()) g.drawText(u8("Здесь пока пусто"), list.getBounds(), juce::Justification::centred);
    }
    void resized() override {
        search.setBounds(200, 18, 420, 30); audition.setBounds(640, 18, 120, 30);
        folder.setBounds(getWidth() - 230, 18, 100, 30); close.setBounds(getWidth() - 120, 18, 100, 30);
        for (int i = 0; i < tabs.size(); ++i) tabs[i]->setBounds(20, 62 + i * 38, 160, 32);
        list.setBounds(200, 60, getWidth() - 220, getHeight() - 96);
    }
};

struct About : juce::Component {
    Theme t; juce::String title; juce::HyperlinkButton link; juce::TextButton close { "OK" };
    About(juce::String name, Theme theme) : t(theme), title(std::move(name)) {
        addAndMakeVisible(close); close.onClick = [this] { setVisible(false); };
        if (juce::String(kAuthorLink).isNotEmpty()) { addAndMakeVisible(link); link.setButtonText(kAuthorLink); link.setURL(juce::URL(kAuthorLink)); }
    }
    void paint(juce::Graphics& g) override {
        g.setColour(t.panel); g.fillRoundedRectangle(getLocalBounds().toFloat(), 14);
        g.setColour(t.accent); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 14, 1);
        g.setColour(t.text); g.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold))); g.drawText(title, 0, 20, getWidth(), 30, juce::Justification::centred);
        g.setFont(14.0f); g.drawText(u8("Mastex · версия 0.1.0"), 0, 54, getWidth(), 20, juce::Justification::centred);
    }
    void resized() override { link.setBounds(20, 82, getWidth() - 40, 24); close.setBounds(getWidth() / 2 - 40, getHeight() - 44, 80, 28); }
};

// The page is designed at W x H; the bar, browser and About sit on top and everything scales together.
struct Page : juce::Component {
    Processor& proc; Theme theme;
    juce::OwnedArray<Knob> knobs; juce::OwnedArray<juce::TextButton> buttons; juce::OwnedArray<juce::ComboBox> combos; juce::OwnedArray<juce::ToggleButton> toggles;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboLinks;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ButtonAttachment> toggleLinks;
    juce::ComboBox zoom; Browser browser; About about;
    std::unique_ptr<juce::AlertWindow> dialog;
    juce::TextButton* a = nullptr; juce::TextButton* b = nullptr; juce::TextButton* hq = nullptr; juce::TextButton* title = nullptr;

    Page(Processor& p, Theme t, int w, int h) : proc(p), theme(t), browser(p, t), about(juce::String("MSX ") + p.spec.name, t) {
        setSize(w, h);
        const int c = w / 2;
        button("MSX", {6, 3, 52, 26}, [this] { about.setVisible(true); about.toFront(false); });
        button("<", {c - 158, 3, 34, 26}, [this] { proc.stepPreset(-1); });
        title = button({}, {c - 120, 3, 240, 26}, [this] { openBrowser(!browser.isVisible()); });
        button(">", {c + 124, 3, 34, 26}, [this] { proc.stepPreset(1); });
        button("Save", {c + 162, 3, 56, 26}, [this] { askSave(); });
        button("Undo", {w - 292, 3, 50, 26}, [this] { proc.undo.undo(); });
        button("Redo", {w - 240, 3, 50, 26}, [this] { proc.undo.redo(); });
        a = button("A", {w - 186, 3, 30, 26}, [this] { proc.compare(0); });
        b = button("B", {w - 154, 3, 30, 26}, [this] { proc.compare(1); });
        hq = button("HQ", {w - 120, 3, 38, 26}, [this] { proc.setHighQuality(!proc.highQuality()); });
        addAndMakeVisible(zoom); zoom.setBounds(w - 78, 3, 72, 26); zoom.addItemList({"100%", "125%", "150%"}, 1); zoom.setTextWhenNothingSelected("Zoom");
        addChildComponent(browser); browser.setBounds(14, 44, w - 28, h - 58); browser.onClose = [this] { openBrowser(false); };
        addChildComponent(about); about.setBounds(c - 170, h / 2 - 90, 340, 170);
    }
    juce::TextButton* button(const juce::String& text, juce::Rectangle<int> r, std::function<void()> action) {
        auto* x = buttons.add(new juce::TextButton(text)); addAndMakeVisible(x); x->setBounds(r); x->onClick = std::move(action); return x;
    }
    // knob, drop-down or switch according to the parameter
    void control(int index, juce::Rectangle<int> r, juce::Colour colour) {
        const auto& info = proc.spec.params[size_t(index)];
        if (info.choices == nullptr) {
            auto* k = knobs.add(new Knob(proc, index, this)); addAndMakeVisible(k); k->setBounds(r);
            k->slider.setColour(juce::Slider::rotarySliderFillColourId, colour);
        } else if (juce::String(info.choices) == "Off|On") {
            auto* x = toggles.add(new juce::ToggleButton(u8(info.name))); addAndMakeVisible(x); x->setBounds(r); x->setColour(juce::ToggleButton::tickColourId, colour);
            toggleLinks.add(new juce::AudioProcessorValueTreeState::ButtonAttachment(proc.state, info.id, *x));
        } else {
            auto* x = combos.add(new juce::ComboBox()); addAndMakeVisible(x); x->setBounds(r);
            x->addItemList(juce::StringArray::fromTokens(u8(info.choices), "|", ""), 1); x->setTooltip(u8(info.name));
            comboLinks.add(new juce::AudioProcessorValueTreeState::ComboBoxAttachment(proc.state, info.id, *x));
        }
    }
    void openBrowser(bool open) { if (open) { browser.refresh(); browser.toFront(false); } browser.setVisible(open); }
    void askSave() {
        dialog = std::make_unique<juce::AlertWindow>(u8("Сохранить пресет"), juce::String(), juce::MessageBoxIconType::NoIcon);
        dialog->addTextEditor("name", proc.presetName, u8("Название"));
        juce::StringArray cats; for (auto* c : proc.spec.categories) cats.add(u8(c));
        dialog->addComboBox("cat", cats, u8("Категория")); dialog->getComboBoxComponent("cat")->setText(proc.category);
        dialog->addButton(u8("Сохранить"), 1, juce::KeyPress(juce::KeyPress::returnKey));
        dialog->addButton(u8("Отмена"), 0, juce::KeyPress(juce::KeyPress::escapeKey));
        dialog->setLookAndFeel(&getLookAndFeel());
        addAndMakeVisible(*dialog); dialog->setCentrePosition(getWidth() / 2, getHeight() / 2);
        juce::Component::SafePointer<Page> safe(this);
        dialog->enterModalState(true, juce::ModalCallbackFunction::create([safe](int result) {
            if (safe == nullptr || safe->dialog == nullptr) return;
            if (result == 1) {
                safe->proc.save(safe->dialog->getTextEditorContents("name"), safe->dialog->getComboBoxComponent("cat")->getText());
                if (safe->browser.isVisible()) safe->browser.refresh();
            }
            safe->dialog->setVisible(false);
        }), false);
    }
    virtual void tick() {
        if (!juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) proc.undo.beginNewTransaction();
        title->setButtonText(proc.presetName);
        a->setToggleState(proc.activeSlot == 0, juce::dontSendNotification); b->setToggleState(proc.activeSlot == 1, juce::dontSendNotification);
        hq->setToggleState(proc.highQuality(), juce::dontSendNotification);
    }
    void paintBar(juce::Graphics& g) {
        g.setColour(theme.panel.withAlpha(0.92f)); g.fillRect(0, 0, getWidth(), 32);
        g.setColour(theme.text); g.setFont(juce::Font(juce::FontOptions(16.0f, juce::Font::bold)));
        g.drawText(proc.spec.name, 66, 3, 180, 26, juce::Justification::centredLeft);
    }
};

class Editor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    Editor(Processor& p, Theme theme, std::function<std::unique_ptr<Page>()> make) : AudioProcessorEditor(p), look(theme) {
        setLookAndFeel(&look);
        p.ensureFactory();
        page = make(); addAndMakeVisible(*page);
        const int w = page->getWidth(), h = page->getHeight();
        page->zoom.onChange = [this, w, h] { const float s = 0.75f + 0.25f * page->zoom.getSelectedId(); setSize(int(w * s), int(h * s)); };
        setResizable(true, true); setResizeLimits(w * 3 / 4, h * 3 / 4, w * 2, h * 2);
        getConstrainer()->setFixedAspectRatio(double(w) / h);
        designWidth = float(w); designHeight = float(h);
        setSize(w, h);
        startTimerHz(30);
    }
    ~Editor() override { stopTimer(); page.reset(); setLookAndFeel(nullptr); }
    void resized() override { if (page) page->setTransform(juce::AffineTransform::scale(getWidth() / designWidth, getHeight() / designHeight)); }
    Page& content() { return *page; }
private:
    void timerCallback() override { page->tick(); }
    Look look;
    std::unique_ptr<Page> page;
    float designWidth = 1, designHeight = 1;
};
}
