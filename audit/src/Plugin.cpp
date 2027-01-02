// MSX MixAudit Terminal - plugin and window.
#include <juce_audio_utils/juce_audio_utils.h>
#include "../../msx/Ui.h"
#include "Analyzer.h"

enum AuditParam { GenreP, StrictP, MonitorP, TargetP, CeilingP, kAuditParams };

inline const msx::Spec& auditSpec() {
    static const msx::Spec spec = [] {
        msx::Spec s { "MixAudit Terminal", false, {}, {"Стриминг", "Клуб", "Жанры", "Проверки"}, {} };
        s.params = { {"genre", "Материал", 0, 5, 0, 1, "Авто|Трэп / Фонк|Клубная|Поп|Акустика|Эмбиент"},
                     {"strict", "Строгость", 0, 2, 1, 1, "Мягко|Строго|Беспощадно"},
                     {"monitor", "Прослушка", 0, 3, 0, 1, "Выкл|Телефон|Клубный саб|Моно"},
                     {"target", "Цель LUFS", -20, -5, -10, 0.5f, nullptr},
                     {"ceiling", "Потолок dBTP", -2, 0, -0.1f, 0.1f, nullptr} };
        auto add = [&](const char* cat, const char* name, int genre, int strict, float target, float ceiling, int monitor = 0) {
            s.factory.push_back({cat, name, {{GenreP, float(genre)}, {StrictP, float(strict)}, {TargetP, target}, {CeilingP, ceiling}, {MonitorP, float(monitor)}}});
        };
        add("Стриминг", "Универсальный мастер", 0, 1, -10, -0.1f);   add("Стриминг", "Spotify -14", 0, 1, -14, -1);
        add("Стриминг", "YouTube -14", 0, 1, -14, -1);               add("Стриминг", "Apple Music -16", 0, 1, -16, -1);
        add("Стриминг", "Яндекс Музыка", 0, 1, -14, -1);             add("Клуб", "Клубный мастер -8", 2, 1, -8, -0.1f);
        add("Клуб", "Фонк на максимум -6", 1, 0, -6, 0);             add("Клуб", "Трэп-мастер -8", 1, 1, -8, -0.1f);
        add("Жанры", "Поп", 3, 1, -10, -0.5f);                       add("Жанры", "Рэп с вокалом", 1, 1, -9, -0.3f);
        add("Жанры", "Акустика", 4, 1, -16, -1);                     add("Жанры", "Эмбиент", 5, 1, -18, -1);
        add("Жанры", "Черновой бит", 0, 0, -10, 0);                  add("Проверки", "Беспощадный экзамен", 0, 2, -10, -0.3f);
        add("Проверки", "Как на телефоне", 0, 1, -10, -0.1f, 1);     add("Проверки", "Клубный саб", 0, 1, -8, -0.1f, 2);
        add("Проверки", "Проверка в моно", 0, 1, -10, -0.1f, 3);
        return s;
    }();
    return spec;
}

static const char* kIssueName[audit::kIssues] = {"Клиппинг", "Пики выше потолка", "Пережато", "Слишком громко", "Муть 200–400 Гц", "Песок 3–8 кГц", "Нет воздуха", "Тонкий низ", "Гудящий низ",
                                                 "Резонанс", "Противофаза", "Стерео в сабе", "Микс в моно", "Смазанные атаки", "Неровный грув"};
static const char* kIssueHint[audit::kIssues] = {"Убавь громкость перед лимитером", "Лимитер с True Peak, потолок ниже", "Меньше лимитинга на мастере", "Убавь вход в лимитер",
    "Вырежь 200–400 Гц на пэдах и басу", "Приглуши 3–8 кГц на хэтах и синтах", "Добавь верх полкой от 10 кГц", "Добавь 60–120 Гц или саб", "Убавь бас и бочку ниже 125 Гц",
    "Узкий вырез EQ на этой частоте", "Проверь стерео-расширители и фазу", "Всё ниже 100 Гц переведи в моно", "Разведи элементы по панораме", "Меньше компрессии, медленнее атака", "Проверь квантизацию ударных"};

inline juce::String describe(const audit::Candle& c, int i) {
    const float v = c.value[size_t(i)];
    juce::String s = msx::u8(kIssueName[i]);
    if (i == audit::Resonance) s << " " << juce::roundToInt(v) << msx::u8(" Гц");
    else if (i == audit::Clipping) s << " x" << juce::roundToInt(v);
    else if (i == audit::TruePeakOver) s << " " << juce::String(v, 1) << " dBTP";
    else if (i == audit::Squashed) s << " (crest " << juce::String(v, 1) << " dB)";
    else if (i == audit::TooLoud) s << " " << juce::String(v, 1) << " LUFS";
    else if (i == audit::AntiPhase) s << " (" << juce::String(v, 2) << ")";
    else if (i == audit::WideSub) s << " (" << juce::String(v, 1) << " dB)";
    return s;
}
inline juce::String stamp(const audit::Candle& c) {
    const int t = int(c.time);
    return juce::String::formatted("%02d:%02d", t / 60, t % 60) + msx::u8(" | Такт ") + juce::String(int(c.bar));
}

class AuditProcessor : public msx::Processor, private juce::Timer, private juce::Thread {
public:
    using Session = std::vector<audit::Candle>;
    Session session, previous;                      // message thread only
    juce::String source { "LIVE" };
    int revision = 0;
    std::atomic<float> monitorScore { -1 };

    AuditProcessor() : msx::Processor(auditSpec()), juce::Thread("MixAudit file") { apply(valuesFor(spec.factory[0])); undo.clearUndoHistory(); startTimerHz(20); }
    ~AuditProcessor() override { stopTimer(); stopThread(5000); }

    audit::Profile profile() const { return {int(value(GenreP) + 0.5f), int(value(StrictP) + 0.5f), value(TargetP), value(CeilingP)}; }

    void prepareToPlay(double rate, int) override {
        live.prepare(rate); ear.prepare(rate);
        for (int c = 0; c < 2; ++c) {
            phoneHp[c] = phoneHp2[c] = audit::Biquad::highpass(300, rate); phoneLp[c] = phoneLp2[c] = audit::Biquad::lowpass(4000, rate);
            subLp[c] = subLp2[c] = audit::Biquad::lowpass(100, rate);
        }
    }
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        const int total = buffer.getNumSamples();
        if (buffer.getNumChannels() < 2) return;
        double bpm = 120, ppq = -1;
        if (auto* head = getPlayHead()) if (auto pos = head->getPosition()) {
            if (auto b = pos->getBpm()) bpm = *b;
            if (pos->getIsPlaying()) if (auto q = pos->getPpqPosition()) ppq = juce::jmax(0.0, *q);
        }
        if (restart.exchange(false)) live.reset();
        const auto p = profile(); live.setProfile(p);
        float* l = buffer.getWritePointer(0); float* r = buffer.getWritePointer(1);
        live.push(l, r, total, bpm, ppq, [this](const audit::Candle& c) {
            const auto w = fifo.write(1);
            if (w.blockSize1 > 0) queue[size_t(w.startIndex1)] = c;
        });
        const int monitor = int(value(MonitorP) + 0.5f);
        if (monitor == 0 || isNonRealtime()) { monitorScore = -1; return; }       // never printed into a render
        for (int i = 0; i < total; ++i) {
            float x[2] = {l[i], r[i]};
            if (monitor == 3) x[0] = x[1] = 0.5f * (x[0] + x[1]);
            else for (int c = 0; c < 2; ++c) x[c] = float(monitor == 1 ? phoneLp2[c].run(phoneLp[c].run(phoneHp2[c].run(phoneHp[c].run(x[c])))) : subLp2[c].run(subLp[c].run(x[c])));
            l[i] = x[0]; r[i] = x[1];
        }
        ear.setProfile(p);
        ear.push(l, r, total, bpm, ppq, [this](const audit::Candle& c) { monitorScore = c.score; });
    }

    // moves finished seconds from the audio thread into the session
    void drain() {
        const auto r = fifo.read(fifo.getNumReady());
        auto take = [&](int start, int n) {
            for (int i = 0; i < n; ++i) {
                if (fromFile) continue;
                const auto& c = queue[size_t(start + i)];
                if (!session.empty() && c.time < session.back().time - 4) { previous = session; session.clear(); }   // the song was started again
                session.push_back(c);
                if (session.size() > 3600) session.erase(session.begin());
                ++revision;
            }
        };
        take(r.startIndex1, r.blockSize1); take(r.startIndex2, r.blockSize2);
        if (ready.exchange(false)) {
            const juce::ScopedLock l(resultLock);
            if (!result.empty()) { previous = session; session = result; source = resultName; fromFile = true; ++revision; }
        }
    }
    void resetSession() {
        drain(); if (!session.empty()) previous = session;
        session.clear(); fromFile = false; source = "LIVE"; restart = true; ++revision;
    }
    static Session analyseFile(const juce::File& file, audit::Profile p, juce::Thread* thread = nullptr) {
        juce::AudioFormatManager formats; formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
        Session out;
        if (reader == nullptr || reader->sampleRate < 8000) return out;
        audit::Analyzer a; a.prepare(reader->sampleRate); a.setProfile(p);
        juce::AudioBuffer<float> block(2, 4096);
        for (juce::int64 at = 0; at < reader->lengthInSamples && out.size() < 3600; at += 4096) {
            if (thread != nullptr && thread->threadShouldExit()) break;
            const int n = int(juce::jmin<juce::int64>(4096, reader->lengthInSamples - at));
            reader->read(&block, 0, n, at, true, true);
            if (reader->numChannels == 1) block.copyFrom(1, 0, block, 0, 0, n);
            a.push(block.getReadPointer(0), block.getReadPointer(1), n, 120, -1, [&](const audit::Candle& c) { out.push_back(c); });
        }
        return out;
    }
    bool busy() const { return isThreadRunning(); }
    void openFile(const juce::File& f) {
        if (isThreadRunning()) return;
        pending = f; pendingProfile = profile(); startThread();
    }

    juce::String report() const {
        juce::String out; out << "MSX MixAudit Terminal\n" << msx::u8("Источник: ") << source << "\n";
        if (session.empty()) return out + msx::u8("Сессия пуста\n");
        float sum = 0; for (auto& c : session) sum += c.score;
        out << msx::u8("Общая оценка: ") << juce::String(sum / float(session.size()), 1) << "%\n\n";
        const int strict = profile().strictness;
        for (auto& c : session) {
            juce::StringArray items;
            for (int i = 0; i < audit::kIssues; ++i) { const float cost = audit::cost(c, i, strict); if (cost >= 2) items.add("-" + juce::String(cost, 1) + "%: " + describe(c, i)); }
            if (!items.isEmpty()) out << "[" << stamp(c) << "] " << items.joinIntoString(" | ") << "\n";
        }
        return out;
    }
    juce::AudioProcessorEditor* createEditor() override;

private:
    void timerCallback() override { drain(); }
    void run() override {
        auto s = analyseFile(pending, pendingProfile, this);
        { const juce::ScopedLock l(resultLock); result = std::move(s); resultName = pending.getFileName(); }
        ready = true;
    }
    audit::Analyzer live, ear;
    audit::Biquad phoneHp[2], phoneHp2[2], phoneLp[2], phoneLp2[2], subLp[2], subLp2[2];
    juce::AbstractFifo fifo { 512 }; std::vector<audit::Candle> queue { 512 };
    std::atomic<bool> restart { false }, ready { false };
    bool fromFile = false;
    juce::File pending; audit::Profile pendingProfile;
    juce::CriticalSection resultLock; Session result; juce::String resultName;
};

namespace ui {
using juce::Colour;
const Colour kBg(0xff0a0a0a), kPanel(0xff111111), kGrid(0xff242424), kText(0xffd6d6d6), kDim(0xff7a7a7a), kGreen(0xff00c853), kRed(0xffff1744), kAmber(0xffffb300);
inline msx::Theme auditTheme() { return {kBg, Colour(0xff181818), kText, kGreen}; }
inline juce::Font mono(float size, bool bold = false) { return juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), size, bold ? juce::Font::bold : juce::Font::plain)); }
inline Colour grade(float s) { return s >= 60 ? kGreen : s >= 30 ? kAmber : kRed; }

struct Terminal : juce::Component {
    AuditProcessor& proc; int selected = -1, seen = -1, strict = -1;
    struct Line { int index; juce::String text; bool head; };
    std::vector<Line> log; std::vector<std::pair<juce::Rectangle<int>, int>> rows;
    const juce::Rectangle<int> chart {0, 78, 1172, 270}, spec {0, 356, 456, 312}, field {464, 356, 222, 312}, meters {694, 356, 142, 312}, feed {844, 356, 328, 312};
    explicit Terminal(AuditProcessor& p) : proc(p) {}
    const audit::Candle* shown() const {
        if (proc.session.empty()) return nullptr;
        return &proc.session[size_t(selected >= 0 && selected < int(proc.session.size()) ? selected : int(proc.session.size()) - 1)];
    }
    void update() {
        if (proc.revision != seen || strict != proc.profile().strictness) {
            seen = proc.revision; strict = proc.profile().strictness;
            if (selected >= int(proc.session.size())) selected = -1;
            log.clear();
            const int last = selected >= 0 ? selected : int(proc.session.size()) - 1;
            for (int n = last; n >= 0 && log.size() < 24; --n) {                // newest first, only what changed
                const auto& c = proc.session[size_t(n)];
                bool head = true;
                for (int i = 0; i < audit::kIssues; ++i) {
                    const float cost = audit::cost(c, i, strict);
                    if (cost < 2 || (n > 0 && n != last && audit::cost(proc.session[size_t(n - 1)], i, strict) >= 2)) continue;
                    if (head) log.push_back({n, stamp(c), true});
                    head = false;
                    log.push_back({n, "-" + juce::String(cost, 1) + "% " + describe(c, i), false});
                }
            }
        }
        repaint();
    }
    float xStep() const { const int n = juce::jmax(1, int(proc.session.size()), int(proc.previous.size())); return juce::jlimit(0.3f, 14.0f, float(chart.getWidth() - 52) / float(n)); }
    void mouseDown(const juce::MouseEvent& e) override {
        if (chart.contains(e.getPosition()) && !proc.session.empty()) { selected = juce::jlimit(0, int(proc.session.size()) - 1, int((e.x - 8) / xStep())); seen = -1; }
        for (auto& r : rows) if (r.first.contains(e.getPosition())) { selected = r.second; seen = -1; }
        update();
    }
    void frame(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title) {
        g.setColour(kPanel); g.fillRect(r); g.setColour(kGrid); g.drawRect(r);
        g.setColour(kDim); g.setFont(mono(11.0f, true)); g.drawText(title, r.getX() + 8, r.getY() + 5, r.getWidth() - 16, 14, juce::Justification::centredLeft);
    }
    static float mean(const AuditProcessor::Session& s, int group) {
        if (s.empty()) return 0; float t = 0; for (auto& c : s) t += group < 0 ? c.score : c.sub[size_t(group)]; return t / float(s.size());
    }
    void paint(juce::Graphics& g) override {
        const auto* c = shown();
        // --- tickers
        const juce::Rectangle<int> main(0, 0, 300, 70);
        frame(g, main, msx::u8("ОЦЕНКА СЕССИИ · ") + proc.source);
        const float all = mean(proc.session, -1);
        g.setColour(proc.session.empty() ? kDim : grade(all)); g.setFont(mono(40.0f, true));
        g.drawText(proc.session.empty() ? "--.-%" : juce::String(all, 1) + "%", 10, 22, 190, 44, juce::Justification::centredLeft);
        if (!proc.previous.empty() && !proc.session.empty()) {
            const float d = all - mean(proc.previous, -1);
            g.setColour(d >= 0 ? kGreen : kRed); g.setFont(mono(15.0f, true));
            g.drawText(juce::String(d >= 0 ? "+" : "") + juce::String(d, 1) + "%" + msx::u8(d >= 0 ? " ▲" : " ▼"), 196, 30, 96, 20, juce::Justification::centredRight);
            g.setColour(kDim); g.setFont(mono(10.0f)); g.drawText(msx::u8("к прошлому"), 196, 48, 96, 14, juce::Justification::centredRight);
        }
        const char* names[4] = {"FREQ · частоты", "DYN · динамика", "PHASE · стерео", "RHYTHM · атаки"};
        for (int k = 0; k < 4; ++k) {
            const juce::Rectangle<int> r(308 + k * 217, 0, 213, 70);
            frame(g, r, msx::u8(names[k]));
            if (c == nullptr) continue;
            const float now = c->sub[size_t(k)];
            const int at = int(c - proc.session.data()); const float before = at > 0 ? proc.session[size_t(at - 1)].sub[size_t(k)] : now;
            g.setColour(grade(now)); g.setFont(mono(30.0f, true)); g.drawText(juce::String(now, 1), r.getX() + 10, 24, 120, 38, juce::Justification::centredLeft);
            if (std::fabs(now - before) > 0.5f) { g.setColour(now > before ? kGreen : kRed); g.setFont(mono(14.0f)); g.drawText(msx::u8(now > before ? "▲ " : "▼ ") + juce::String(std::fabs(now - before), 1), r.getX() + 130, 34, 74, 20, juce::Justification::centredRight); }
        }
        // --- quality chart
        frame(g, chart, msx::u8("КАЧЕСТВО ПО ХОДУ ТРЕКА · клик по свече замораживает снимок"));
        const float top = float(chart.getY() + 24), bottom = float(chart.getBottom() - 8);
        auto yOf = [&](float s) { return bottom - (bottom - top) * s / 98.0f; };
        for (int v : {0, 20, 40, 60, 80, 98}) {
            g.setColour(kGrid); g.drawHorizontalLine(int(yOf(float(v))), 8.0f, float(chart.getRight() - 36));
            g.setColour(kDim); g.setFont(mono(10.0f)); g.drawText(juce::String(v), chart.getRight() - 32, int(yOf(float(v))) - 6, 28, 12, juce::Justification::centredLeft);
        }
        const float w = xStep();
        if (!proc.previous.empty()) {
            juce::Path p; for (int i = 0; i < int(proc.previous.size()); ++i) { const float x = 8 + (i + 0.5f) * w, y = yOf(proc.previous[size_t(i)].score); if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y); }
            g.setColour(Colour(0xff6a6a6a)); g.strokePath(p, juce::PathStrokeType(1.2f));
        }
        for (int i = 0; i < int(proc.session.size()); ++i) {
            const float now = proc.session[size_t(i)].score, before = i > 0 ? proc.session[size_t(i - 1)].score : now;
            const float x = 8 + i * w, a = yOf(juce::jmax(now, before)), b = yOf(juce::jmin(now, before));
            g.setColour(now >= before - 0.05f ? kGreen : kRed);
            g.fillRect(x + w * 0.15f, a, juce::jmax(1.0f, w * 0.7f), juce::jmax(2.0f, b - a));
        }
        if (selected >= 0) { g.setColour(kAmber); g.drawVerticalLine(int(8 + (selected + 0.5f) * w), top, bottom); }
        if (proc.session.empty()) {
            g.setColour(kDim); g.setFont(mono(16.0f));
            g.drawText(msx::u8(proc.busy() ? "Анализирую файл..." : "Нажми Play в FL или перетащи сюда WAV / MP3"), chart, juce::Justification::centred);
        }
        // --- spectrum
        frame(g, spec, msx::u8("СПЕКТР И МАСКИРОВАНИЕ"));
        const auto sa = spec.toFloat().reduced(8).withTrimmedTop(18).withTrimmedBottom(16);
        auto xf = [&](double hz) { return sa.getX() + sa.getWidth() * float(std::log10(hz / 20) / 3); };
        auto zone = [&](double a, double b, bool bad, const char* name) {
            g.setColour(bad ? kRed.withAlpha(0.22f) : juce::Colours::white.withAlpha(0.025f)); g.fillRect(xf(a), sa.getY(), xf(b) - xf(a), sa.getHeight());
            g.setColour(bad ? kRed : kDim); g.setFont(mono(10.0f)); g.drawText(msx::u8(name), int(xf(a)), int(sa.getY()) + 2, int(xf(b) - xf(a)), 12, juce::Justification::centred);
        };
        auto flag = [&](int i) { return c != nullptr && c->points[size_t(i)] > 0; };
        zone(40, 125, flag(audit::Boom) || flag(audit::Thin), "НИЗ"); zone(200, 400, flag(audit::Mud), "МУТЬ"); zone(3000, 8000, flag(audit::Harsh), "ПЕСОК"); zone(8000, 16000, flag(audit::Dull), "ВОЗДУХ");
        g.setFont(mono(10.0f));
        for (int hz : {100, 1000, 10000}) { g.setColour(kGrid); g.drawVerticalLine(int(xf(hz)), sa.getY(), sa.getBottom()); g.setColour(kDim); g.drawText(hz < 1000 ? juce::String(hz) : juce::String(hz / 1000) + "k", int(xf(hz)) - 20, int(sa.getBottom()) + 2, 40, 12, juce::Justification::centred); }
        if (c != nullptr) {
            float peak = -120; for (float v : c->spectrum) peak = juce::jmax(peak, v);
            juce::Path line, fill; fill.startNewSubPath(sa.getX(), sa.getBottom());
            for (int i = 0; i < audit::kBands; ++i) {
                const float x = xf(audit::bandHz(i)), y = sa.getBottom() - sa.getHeight() * juce::jlimit(0.0f, 1.0f, (c->spectrum[size_t(i)] - (peak - 66)) / 70);
                if (i == 0) line.startNewSubPath(x, y); else line.lineTo(x, y);
                fill.lineTo(x, y);
            }
            fill.lineTo(sa.getRight(), sa.getBottom()); fill.closeSubPath();
            g.setColour(kGreen.withAlpha(0.14f)); g.fillPath(fill); g.setColour(kGreen); g.strokePath(line, juce::PathStrokeType(1.4f));
            if (flag(audit::Resonance)) { const float x = xf(c->value[audit::Resonance]); g.setColour(kRed); g.drawVerticalLine(int(x), sa.getY() + 16, sa.getBottom()); g.drawText(juce::String(juce::roundToInt(c->value[audit::Resonance])), int(x) - 30, int(sa.getY()) + 16, 60, 12, juce::Justification::centred); }
        }
        // --- stereo field
        frame(g, field, msx::u8("СТЕРЕО И ФАЗА"));
        const juce::Point<float> centre(float(field.getCentreX()), float(field.getY() + 130)); const float rad = 96;
        g.setColour(kGrid); g.drawEllipse(centre.x - rad, centre.y - rad, rad * 2, rad * 2, 1);
        g.drawLine(centre.x - rad * 0.7f, centre.y - rad * 0.7f, centre.x + rad * 0.7f, centre.y + rad * 0.7f); g.drawLine(centre.x - rad * 0.7f, centre.y + rad * 0.7f, centre.x + rad * 0.7f, centre.y - rad * 0.7f);
        g.setColour(kDim); g.setFont(mono(10.0f)); g.drawText("L", int(centre.x - rad), int(centre.y - rad), 14, 12, juce::Justification::centred); g.drawText("R", int(centre.x + rad - 14), int(centre.y - rad), 14, 12, juce::Justification::centred);
        if (c != nullptr) {
            float top2 = 0.05f; for (float v : c->dots) top2 = juce::jmax(top2, std::fabs(v));
            g.setColour((c->corr < 0.25f ? kRed : kGreen).withAlpha(0.85f));
            for (int i = 0; i < audit::kDots; ++i) g.fillEllipse(centre.x - c->dots[size_t(i * 2)] / top2 * rad * 0.9f - 1.5f, centre.y - c->dots[size_t(i * 2 + 1)] / top2 * rad * 0.9f - 1.5f, 3, 3);
            const juce::Rectangle<float> bar(float(field.getX() + 16), float(field.getBottom() - 46), float(field.getWidth() - 32), 8);
            g.setColour(kGrid); g.fillRect(bar);
            const float mid = bar.getCentreX(), at = mid + c->corr * bar.getWidth() * 0.5f;
            g.setColour(c->corr < 0.25f ? kRed : kGreen); g.fillRect(juce::jmin(mid, at), bar.getY(), std::fabs(at - mid), bar.getHeight());
            g.setColour(kDim); g.drawText("-1", int(bar.getX()) - 4, int(bar.getBottom()) + 4, 24, 12, juce::Justification::left); g.drawText("+1", int(bar.getRight()) - 20, int(bar.getBottom()) + 4, 24, 12, juce::Justification::right);
            g.setColour(kText); g.drawText(msx::u8("корреляция ") + juce::String(c->corr, 2), field.getX(), int(bar.getBottom()) + 4, field.getWidth(), 12, juce::Justification::centred);
        }
        // --- meters
        frame(g, meters, msx::u8("ПРИБОРЫ"));
        static const char* genres[audit::kGenres] = {"Авто", "Трэп/Фонк", "Клубная", "Поп", "Акустика", "Эмбиент"};
        const char* labels[6] = {"LUFS", "TRUE PEAK", "CREST", "НИЗ: СТЕРЕО", "МАТЕРИАЛ", "ПРОСЛУШКА"};
        const float monitor = proc.monitorScore.load();
        for (int i = 0; i < 6; ++i) {
            const int y = meters.getY() + 28 + i * 46;
            g.setColour(kDim); g.setFont(mono(10.0f)); g.drawText(msx::u8(labels[i]), meters.getX() + 10, y, 124, 12, juce::Justification::centredLeft);
            juce::String v = "--"; Colour col = kText;
            if (i == 5) { if (monitor >= 0) { v = juce::String(monitor, 1) + "%"; col = grade(monitor); } }
            else if (c != nullptr) {
                if (i == 0) { v = juce::String(c->lufs, 1); col = c->points[audit::TooLoud] > 0 ? kRed : kText; }
                if (i == 1) { v = juce::String(c->truePeak, 1) + " dB"; col = c->points[audit::TruePeakOver] > 0 || c->points[audit::Clipping] > 0 ? kRed : kText; }
                if (i == 2) { v = juce::String(c->crest, 1) + " dB"; col = c->points[audit::Squashed] > 0 ? kRed : kText; }
                if (i == 3) { v = juce::String(juce::roundToInt(c->lowSide)) + " dB"; col = c->points[audit::WideSub] > 0 ? kRed : kText; }
                if (i == 4) v = msx::u8(genres[juce::jlimit(0, audit::kGenres - 1, c->genre)]);
            }
            g.setColour(col); g.setFont(mono(i == 4 ? 15.0f : 20.0f, true)); g.drawText(v, meters.getX() + 10, y + 14, 128, 24, juce::Justification::centredLeft);
        }
        // --- log
        frame(g, feed, msx::u8("ТЕРМИНАЛ ОШИБОК"));
        rows.clear();
        int y = feed.getY() + 26;
        for (auto& line : log) {
            if (y > feed.getBottom() - (line.head ? 65 : 50)) break;
            g.setColour(line.head ? kDim : kRed); g.setFont(mono(line.head ? 11.0f : 12.0f));
            g.drawText(line.head ? "[" + line.text + "]" : line.text, feed.getX() + (line.head ? 8 : 16), y, feed.getWidth() - 22, 15, juce::Justification::centredLeft);
            rows.push_back({{feed.getX(), y, feed.getWidth(), 15}, line.index}); y += 15;
        }
        if (log.empty()) { g.setColour(c != nullptr ? kGreen : kDim); g.setFont(mono(12.0f)); g.drawText(msx::u8(c != nullptr ? "Замечаний нет" : "Ждём сигнал"), feed.getX() + 10, feed.getY() + 28, 240, 16, juce::Justification::centredLeft); }
        if (c != nullptr) {                                                    // what to do about the worst one
            int worst = -1; for (int i = 0; i < audit::kIssues; ++i) if (c->points[size_t(i)] > 0 && (worst < 0 || c->points[size_t(i)] > c->points[size_t(worst)])) worst = i;
            if (worst >= 0) { g.setColour(kAmber); g.setFont(mono(11.0f)); g.drawFittedText(msx::u8("СОВЕТ: ") + msx::u8(kIssueHint[worst]), feed.getX() + 8, feed.getBottom() - 34, feed.getWidth() - 16, 30, juce::Justification::centredLeft, 2); }
        }
    }
};

struct Page : msx::Page, juce::FileDragAndDropTarget {
    AuditProcessor& ap; Terminal term;
    juce::Slider target { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> targetLink;
    std::unique_ptr<juce::FileChooser> files;
    std::array<juce::TextButton*, 3> ears {}; juce::TextButton* liveButton = nullptr;
    static constexpr int kW = 1200, kH = 760;
    explicit Page(AuditProcessor& p) : msx::Page(p, auditTheme(), kW, kH), ap(p), term(p) {
        addAndMakeVisible(term); term.setBounds(14, 42, 1172, 668);
        button(msx::u8("Reset Session"), {14, 718, 120, 32}, [this] { ap.resetSession(); term.selected = -1; });
        liveButton = button("Live", {140, 718, 56, 32}, [this] { term.selected = -1; term.seen = -1; });
        button(msx::u8("Открыть файл..."), {202, 718, 130, 32}, [this] { choose(); });
        button(msx::u8("Экспорт отчёта"), {338, 718, 128, 32}, [this] { save(); });
        const char* names[3] = {"Телефон", "Клубный саб", "Моно"};
        const int xs[3] = {482, 572, 686}, ws[3] = {86, 110, 60};
        for (int i = 0; i < 3; ++i) ears[size_t(i)] = button(msx::u8(names[i]), {xs[i], 718, ws[i], 32}, [this, i] {
            if (auto* x = ap.state.getParameter("monitor")) x->setValueNotifyingHost(x->convertTo0to1(int(ap.value(MonitorP) + 0.5f) == i + 1 ? 0.0f : float(i + 1)));
        });
        control(GenreP, {762, 718, 136, 32}, kGreen); control(StrictP, {904, 718, 130, 32}, kGreen);
        addAndMakeVisible(target); target.setBounds(1040, 718, 146, 32); target.setColour(juce::Slider::trackColourId, Colour(0xff1d3b29));
        targetLink = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(ap.state, "target", target);
        target.textFromValueFunction = [](double v) { return msx::u8("Цель ") + juce::String(v, 1) + " LUFS"; }; target.updateText();
        target.setDoubleClickReturnValue(true, -10);
        browser.toFront(false); about.toFront(false);
    }
    bool isInterestedInFileDrag(const juce::StringArray& f) override { return f.size() > 0 && juce::File(f[0]).hasFileExtension("wav;mp3;flac;aif;aiff;ogg"); }
    void filesDropped(const juce::StringArray& f, int, int) override { term.selected = -1; ap.openFile(juce::File(f[0])); }
    void choose() {
        files = std::make_unique<juce::FileChooser>(msx::u8("Трек для анализа"), juce::File(), "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg");
        juce::Component::SafePointer<Page> safe(this);
        files->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe](const juce::FileChooser& c) {
            if (safe != nullptr && c.getResult().existsAsFile()) { safe->term.selected = -1; safe->ap.openFile(c.getResult()); }
        });
    }
    void save() {
        files = std::make_unique<juce::FileChooser>(msx::u8("Сохранить отчёт"), juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("MixAudit report.txt"), "*.txt");
        juce::Component::SafePointer<Page> safe(this);
        files->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [safe](const juce::FileChooser& c) {
            if (safe != nullptr && c.getResult() != juce::File()) c.getResult().replaceWithText(safe->ap.report(), false, false, "\r\n");
        });
    }
    void tick() override {
        msx::Page::tick(); ap.drain(); term.update();
        const int m = int(ap.value(MonitorP) + 0.5f);
        for (int i = 0; i < 3; ++i) ears[size_t(i)]->setToggleState(m == i + 1, juce::dontSendNotification);
        liveButton->setToggleState(term.selected < 0, juce::dontSendNotification);
    }
    void paint(juce::Graphics& g) override { g.fillAll(kBg); paintBar(g); }
};
}

juce::AudioProcessorEditor* AuditProcessor::createEditor() {
    return new msx::Editor(*this, ui::auditTheme(), [this]() -> std::unique_ptr<msx::Page> { return std::make_unique<ui::Page>(*this); });
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AuditProcessor(); }
