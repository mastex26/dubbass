// MSX NeonMix AI - plugin and window.
#include <juce_audio_utils/juce_audio_utils.h>
#include "../../msx/Ui.h"
#include "Presets.h"

inline const msx::Spec& neonSpec() {
    static const msx::Spec spec = [] {
        msx::Spec s { "NeonMix AI", false, {}, {"Стриминг", "Клуб и SoundCloud", "Underground", "Характер", "Эталон"}, {} };
        for (auto& p : neon::params()) s.params.push_back({p.id.c_str(), p.name.c_str(), p.lo, p.hi, p.def, p.step, p.choices});
        for (auto& p : neon::factory()) s.factory.push_back({p.category, p.name, p.set});
        return s;
    }();
    return spec;
}

class NeonProcessor : public msx::Processor, private juce::Timer, private juce::Thread {
public:
    enum Job { None, File, Captured, Reference, Recalibrate, Export };
    static constexpr int kMaxSeconds = 420;
    neon::Analysis track, reference;                 // message thread; the audio thread reads them under the lock
    std::atomic<bool> listening { false }, before { false }, monoCheck { false }, subCheck { false };
    std::atomic<float> heard { 0 }, reduction[4] {}, outLufs { -70 };
    std::atomic<double> position { 0 };
    juce::String status, trackName;
    int revision = 0;

    NeonProcessor() : msx::Processor(neonSpec()), juce::Thread("NeonMix") {
        apply(valuesFor(spec.factory[0])); undo.clearUndoHistory(); status = idleText(); startTimerHz(10);
    }
    ~NeonProcessor() override { stopTimer(); stopThread(20000); }
    static juce::String idleText() { return msx::u8("Шаг 1: дай мне услышать трек целиком. Нажми СЛУШАТЬ и проиграй песню, или перетащи сюда WAV / MP3"); }

    neon::Values values() const { neon::Values v; for (int i = 0; i < neon::kParams; ++i) v[size_t(i)] = value(i); return v; }
    neon::Settings settings(float section = 0) const { return neon::derive(values(), track, reference, section); }
    bool busy() const { return job != None; }
    bool hasAudio() const { return !sourceL.empty() && !listening.load(); }

    void prepareToPlay(double rate, int) override {
        sampleRate = rate;
        { const juce::SpinLock::ScopedLockType l(lock); chain.prepare(rate, highQuality()); chain.set(settings()); }
        setLatencySamples(chain.latency());
        dryL.size(chain.latency() + 8); dryR.size(chain.latency() + 8);
        subL = {}; subR = {}; subL.set(neon::Biquad::LP, 100, 0.707, rate); subR = subL; subL2 = subL; subR2 = subL;
        inPower = outPower = 0; meter.prepare(rate);
    }
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        const int total = buffer.getNumSamples();
        if (buffer.getNumChannels() < 2 || total == 0) return;
        double time = -1; bool playing = true;
        if (auto* head = getPlayHead()) if (auto pos = head->getPosition()) {
            playing = pos->getIsPlaying();
            if (auto t = pos->getTimeInSeconds()) time = *t;
        }
        float* l = buffer.getWritePointer(0); float* r = buffer.getWritePointer(1);
        if (listening.load() && playing) {
            const juce::SpinLock::ScopedTryLockType guard(captureLock);
            if (guard.isLocked()) {
                if (captured == 0) captureStart = juce::jmax(0.0, time);
                const size_t n = juce::jmin(size_t(total), sourceL.size() - captured);
                std::copy(l, l + n, sourceL.begin() + long(captured)); std::copy(r, r + n, sourceR.begin() + long(captured));
                captured += n; heard = float(captured / sampleRate);
            }
        }
        const juce::SpinLock::ScopedTryLockType guard(lock);
        if (guard.isLocked()) {
            const float section = time >= 0 && playing ? neon::lookup(sectionCurve, time - offset) : 0.0f;
            chain.set(neon::derive(values(), track, reference, section));
        }
        position = time >= 0 ? time - offset : 0;
        const bool render = isNonRealtime(), dry = before.load() && !render, mono = monoCheck.load() && !render, sub = subCheck.load() && !render;
        const float slow = neon::coef(2.5, sampleRate);
        for (int i = 0; i < total; ++i) {
            const pc::St in {std::isfinite(l[i]) ? l[i] : 0.0f, std::isfinite(r[i]) ? r[i] : 0.0f};
            dryL.push(in.l); dryR.push(in.r);
            const pc::St late {dryL.at(chain.latency() + 1), dryR.at(chain.latency() + 1)};
            pc::St y = chain.process(in);
            meter.push(y.l, y.r);
            if (std::fabs(late.l) + std::fabs(late.r) > 0.002f) { inPower += (late.l * late.l + late.r * late.r - inPower) * slow; outPower += (y.l * y.l + y.r * y.r - outPower) * slow; }
            if (dry) { const float g = inPower > 1.0e-7f ? juce::jmin(8.0f, std::sqrt(outPower / inPower)) : 1.0f; y = {juce::jlimit(-0.99f, 0.99f, late.l * g), juce::jlimit(-0.99f, 0.99f, late.r * g)}; }
            if (mono) y.l = y.r = 0.5f * (y.l + y.r);
            if (sub) y = {float(subL2.run(subL.run(y.l))), float(subR2.run(subR.run(y.r)))};
            l[i] = y.l; r[i] = y.r;
        }
        for (int b = 0; b < 3; ++b) reduction[b] = chain.reduction[b];
        reduction[3] = chain.limiting;
        momentary += total;
        if (momentary > sampleRate * 3) { outLufs = meter.integrated(); meter.prepare(sampleRate); momentary = 0; }
    }

    // ---- listening and files (message thread)
    void startListening() {
        if (busy() || listening.load()) return;
        const juce::SpinLock::ScopedLockType guard(captureLock);
        sourceL.assign(size_t(sampleRate * kMaxSeconds), 0.0f); sourceR = sourceL; captured = 0; sourceRate = sampleRate; heard = 0; listening = true;
        status = msx::u8("Слушаю. Проиграй трек от начала до конца, потом нажми ГОТОВО");
    }
    void stopListening() {
        if (!listening.load()) return;
        listening = false;
        { const juce::SpinLock::ScopedLockType guard(captureLock); sourceL.resize(captured); sourceR.resize(captured); }
        trackName = msx::u8("прослушанный трек");
        if (captured < size_t(sourceRate * 3)) { sourceL.clear(); sourceR.clear(); status = msx::u8("Слишком мало звука: нужно хотя бы несколько секунд. В DAW трек должен играть"); return; }
        start(Captured);
    }
    void openTrack(const juce::File& f) { if (!busy() && !listening.load()) { input = f; start(File); } }
    void openReference(const juce::File& f) { if (!busy() && !listening.load()) { input = f; start(Reference); } }
    void exportMaster(const juce::File& f) { if (!busy() && hasAudio()) { input = f; start(Export); } }
    void forget() {
        if (busy() || listening.load()) return;
        const juce::SpinLock::ScopedLockType guard(lock);
        track = {}; reference = {}; sectionCurve.clear(); offset = 0; sourceL.clear(); sourceR.clear(); trackName = {}; status = idleText(); store(); ++revision;
    }

    static bool decode(const juce::File& file, std::vector<float>& l, std::vector<float>& r, double& rate) {
        juce::AudioFormatManager formats; formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
        if (reader == nullptr || reader->sampleRate < 22050 || reader->lengthInSamples <= 0) return false;
        const int n = int(juce::jmin<juce::int64>(reader->lengthInSamples, juce::int64(reader->sampleRate * kMaxSeconds)));
        juce::AudioBuffer<float> b(2, n); reader->read(&b, 0, n, 0, true, true);
        if (reader->numChannels == 1) b.copyFrom(1, 0, b, 0, 0, n);
        l.assign(b.getReadPointer(0), b.getReadPointer(0) + n); r.assign(b.getReadPointer(1), b.getReadPointer(1) + n); rate = reader->sampleRate;
        return true;
    }
    // runs a job now; the thread and the tests both use it
    void work() {
        const auto what = Job(job.load());
        if (what == Reference) {
            std::vector<float> l, r; double rate = 0;
            made = decode(input, l, r, rate) ? neon::analyse(l.data(), r.data(), l.size(), rate) : neon::Analysis();
        } else if (what == File) {
            std::vector<float> l, r; double rate = 0;
            made = {};
            if (decode(input, l, r, rate)) { sourceL.swap(l); sourceR.swap(r); sourceRate = rate; made = neon::analyse(sourceL.data(), sourceR.data(), sourceL.size(), sourceRate); }
        } else if (what == Captured) made = neon::analyse(sourceL.data(), sourceR.data(), sourceL.size(), sourceRate);
        else made = track;
        if (what == File || what == Captured || what == Recalibrate)
            neon::calibrate(made, jobValues, reference, sourceL.data(), sourceR.data(), sourceL.size(), sourceRate, jobUltra);
        if (what == Export) exported = render(input);
    }
    bool render(const juce::File& dest) {
        neon::Chain c; c.prepare(sourceRate, true);
        const auto curve = neon::sections(track);
        const int lat = c.latency(); const size_t n = sourceL.size();
        juce::AudioBuffer<float> out(2, int(n));
        c.set(neon::derive(jobValues, track, reference, neon::lookup(curve, 0)));
        for (size_t i = 0; i < n + size_t(lat); ++i) {
            if (i % 512 == 0) c.set(neon::derive(jobValues, track, reference, neon::lookup(curve, i / sourceRate)));
            const pc::St y = c.process(i < n ? pc::St {sourceL[i], sourceR[i]} : pc::St {});
            if (i >= size_t(lat)) { out.setSample(0, int(i) - lat, y.l); out.setSample(1, int(i) - lat, y.r); }
        }
        dest.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = dest.createOutputStream();
        if (stream == nullptr) return false;
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(sourceRate).withNumChannels(2).withBitsPerSample(24));
        return writer != nullptr && writer->writeFromAudioSampleBuffer(out, 0, int(n));
    }
    void finish() {
        const auto what = Job(job.load());
        if (what == None) return;
        const auto lufs = [](float v) { return juce::String(v, 1) + " LUFS"; };
        if (what == Export) status = exported ? msx::u8("Мастер сохранён: ") + input.getFileName() : msx::u8("Не получилось записать файл");
        else if (!made.ok) status = msx::u8("Не смог разобрать звук: файл не читается, слишком короткий или тихий");
        else {
            const juce::SpinLock::ScopedLockType guard(lock);
            if (what == Reference) {
                reference = made; status = msx::u8("Эталон снят: ") + input.getFileName();
                if (auto* g = state.getParameter("genre")) g->setValueNotifyingHost(1.0f);
            } else {
                track = made; sectionCurve = neon::sections(track);
                if (what == File) { offset = 0; trackName = input.getFileName(); }
                if (what == Captured) offset = captureStart;
                status = msx::u8("Готово: был ") + lufs(track.lufs) + msx::u8(", стал ") + lufs(track.result) + msx::u8(" (цель ") + lufs(neon::targetLufs(jobValues)) + ")";
            }
            store();
        }
        job = None; ++revision;
        if (what == Reference && hasAudio()) calibratedFor.clear();
    }
    juce::String key() const { juce::String k; for (float v : current()) k << juce::String(v, 2) << ' '; return k + (highQuality() ? "u" : "l"); }

    void setStateInformation(const void* data, int size) override {
        msx::Processor::setStateInformation(data, size);
        const juce::SpinLock::ScopedLockType guard(lock);
        track = neon::Analysis::parse(state.state.getProperty("analysis", "").toString().toStdString());
        reference = neon::Analysis::parse(state.state.getProperty("reference", "").toString().toStdString());
        offset = double(state.state.getProperty("offset", 0.0)); trackName = state.state.getProperty("track", "").toString();
        sectionCurve = neon::sections(track); sourceL.clear(); sourceR.clear();
        status = track.ok ? msx::u8("Настройки трека загружены из проекта") : idleText();
        calibratedFor = key(); ++revision;
    }
    juce::AudioProcessorEditor* createEditor() override;

private:
    void store() {
        state.state.setProperty("analysis", juce::String(track.text()), nullptr); state.state.setProperty("reference", juce::String(reference.text()), nullptr);
        state.state.setProperty("offset", offset, nullptr); state.state.setProperty("track", trackName, nullptr);
    }
    void start(Job what) {
        jobValues = values(); jobUltra = highQuality(); calibratedFor = key(); job = what; exported = false;
        status = what == Export ? msx::u8("Сохраняю мастер...") : what == Recalibrate ? msx::u8("Подстраиваю громкость...") : msx::u8("Разбираю трек целиком...");
        ++revision; startThread();
    }
    void run() override { work(); ready = true; }
    void timerCallback() override {
        if (ready.exchange(false)) finish();
        if (listening.load() && heard.load() >= kMaxSeconds - 0.5f) stopListening();
        // the knobs moved: check the loudness again once they rest
        if (!busy() && !listening.load() && hasAudio() && track.ok) {
            const auto now = key();
            if (now != calibratedFor) { if (now != seen) { seen = now; rest = 0; } else if (++rest >= 8) start(Recalibrate); }
        }
    }

    neon::Chain chain; neon::Loudness meter; juce::SpinLock lock, captureLock;
    std::vector<float> sectionCurve, sourceL, sourceR; size_t captured = 0;
    double sampleRate = 48000, sourceRate = 48000, offset = 0, captureStart = 0; int momentary = 0;
    pc::Line dryL, dryR; neon::Biquad subL, subR, subL2, subR2; float inPower = 0, outPower = 0;
    std::atomic<int> job { None }; std::atomic<bool> ready { false };
    juce::File input; neon::Values jobValues {}; bool jobUltra = true, exported = false; neon::Analysis made;
    juce::String calibratedFor, seen; int rest = 0;
};

namespace ui {
using juce::Colour;
const Colour kBg(0xff0b0a12), kPanel(0xff14121f), kText(0xffeeeaff), kDim(0xff8a84a8), kPink(0xffff3d9a), kCyan(0xff29e7ff), kViolet(0xff9a6bff), kLime(0xffb8ff3d), kOrange(0xffff9f43);
inline msx::Theme neonTheme() { return {kBg, Colour(0xff191628), kText, kViolet}; }
inline juce::Font font(float size, bool bold = false) { return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain)); }
inline void glow(juce::Graphics& g, const juce::Path& p, Colour c, float width = 2) {
    g.setColour(c.withAlpha(0.12f)); g.strokePath(p, juce::PathStrokeType(width * 5)); g.setColour(c.withAlpha(0.25f)); g.strokePath(p, juce::PathStrokeType(width * 2.4f));
    g.setColour(c); g.strokePath(p, juce::PathStrokeType(width));
}
inline void panel(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title) {
    g.setColour(kPanel); g.fillRoundedRectangle(r.toFloat(), 12); g.setColour(kViolet.withAlpha(0.25f)); g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 12, 1);
    g.setColour(kDim); g.setFont(font(12, true)); g.drawText(title, r.getX() + 12, r.getY() + 8, r.getWidth() - 24, 16, juce::Justification::centredLeft);
}

struct GenreMap : juce::Component {
    NeonProcessor& proc;
    explicit GenreMap(NeonProcessor& p) : proc(p) { setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    juce::Point<float> place(float x, float y) const { return {40 + x * (getWidth() - 80), getHeight() - 40 - y * (getHeight() - 90)}; }
    // the track sits closest to the genres whose balance it resembles
    juce::Point<float> locate(const neon::Analysis& a) const {
        float x = 0, y = 0, sum = 0;
        for (int i = 0; i < neon::kGenres; ++i) {
            const auto& g = neon::genres()[i]; float d = 0;
            for (int b = 0; b < neon::kBands; ++b) d += (a.shape[size_t(b)] - g.shape[b]) * (a.shape[size_t(b)] - g.shape[b]) / 8;
            d += (a.crest - g.crest) * (a.crest - g.crest) / 4;
            const float w = 1 / (d * d + 0.5f); x += w * g.x; y += w * g.y; sum += w;
        }
        return place(x / sum, y / sum);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        int best = -1; float dist = 40;
        for (int i = 0; i < neon::kGenres; ++i) { const float d = place(neon::genres()[i].x, neon::genres()[i].y).getDistanceFrom(e.position); if (d < dist) { dist = d; best = i; } }
        if (best >= 0) if (auto* p = proc.state.getParameter("genre")) { p->setValueNotifyingHost(p->convertTo0to1(float(best))); repaint(); }
    }
    void paint(juce::Graphics& g) override {
        panel(g, getLocalBounds(), msx::u8("КАРТА ЖАНРОВ · клик выбирает, куда вести звук"));
        const int chosen = int(proc.value(neon::GenreP) + 0.5f);
        g.setFont(font(11)); g.setColour(kDim.withAlpha(0.6f));
        g.drawText(msx::u8("темнее"), 12, getHeight() - 22, 80, 14, juce::Justification::left); g.drawText(msx::u8("ярче"), getWidth() - 92, getHeight() - 22, 80, 14, juce::Justification::right);
        g.drawText(msx::u8("вверху плотнее"), getWidth() - 92, 28, 80, 14, juce::Justification::right);
        for (int i = 0; i < neon::kGenres; ++i) {
            const auto& genre = neon::genres()[i]; const auto at = place(genre.x, genre.y);
            const Colour c = Colour::fromHSV(0.52f + genre.y * 0.42f, 0.75f, 1.0f, 1.0f); const bool on = i == chosen;
            g.setColour(c.withAlpha(on ? 0.3f : 0.1f)); g.fillEllipse(at.x - 20, at.y - 20, 40, 40);
            g.setColour(c.withAlpha(on ? 1.0f : 0.75f)); const float r = on ? 8.0f : 5.0f; g.fillEllipse(at.x - r, at.y - r, r * 2, r * 2);
            g.setColour(on ? kText : kDim); g.setFont(font(on ? 13.0f : 11.0f, on)); g.drawText(msx::u8(genre.name), int(at.x) - 55, int(at.y) + 8, 110, 14, juce::Justification::centred);
        }
        if (proc.track.ok) {
            const auto at = locate(proc.track);
            if (chosen < neon::kGenres) { g.setColour(kLime.withAlpha(0.5f)); const float dash[2] = {4, 4}; g.drawDashedLine({at, place(neon::genres()[chosen].x, neon::genres()[chosen].y)}, dash, 2, 1.2f); }
            g.setColour(kLime.withAlpha(0.3f)); g.fillEllipse(at.x - 13, at.y - 13, 26, 26); g.setColour(kLime); g.drawEllipse(at.x - 8, at.y - 8, 16, 16, 2.5f);
            g.setFont(font(12, true)); g.drawText(msx::u8("твой трек"), int(at.x) - 50, int(at.y) - 27, 100, 14, juce::Justification::centred);
        }
        if (chosen == neon::kReference) { g.setColour(proc.reference.ok ? kOrange : kPink); g.setFont(font(13, true)); g.drawText(msx::u8(proc.reference.ok ? "ведём звук к эталону" : "загрузи эталон кнопкой ЭТАЛОН"), 12, 28, getWidth() - 24, 16, juce::Justification::left); }
    }
};

// the eight EQ moves, how hard each compressor works, and what is going on in plain words
struct Report : juce::Component {
    NeonProcessor& proc;
    explicit Report(NeonProcessor& p) : proc(p) {}
    void paint(juce::Graphics& g) override {
        panel(g, getLocalBounds(), msx::u8("ЧТО Я ДЕЛАЮ СО ЗВУКОМ"));
        const auto s = proc.settings();
        const float result = proc.track.ok ? proc.track.result : -70;
        g.setColour(proc.track.ok ? kLime : kDim); g.setFont(font(40, true)); g.drawText(result > -60 ? juce::String(result, 1) : juce::String("--"), 12, 28, 150, 44, juce::Justification::left);
        g.setColour(kDim); g.setFont(font(12)); g.drawText(msx::u8("LUFS на выходе"), 14, 70, 150, 14, juce::Justification::left);
        g.drawText(msx::u8("цель ") + juce::String(neon::targetLufs(proc.values()), 1), 180, 44, getWidth() - 192, 14, juce::Justification::right);
        const float live = proc.outLufs.load(); if (live > -60) g.drawText(msx::u8("сейчас ") + juce::String(live, 1), 180, 62, getWidth() - 192, 14, juce::Justification::right);
        juce::StringArray lines;
        if (!proc.track.ok) { lines.add(msx::u8("Пока я не слышал трек, эквалайзер")); lines.add(msx::u8("и громкость не подбираются.")); lines.add(msx::u8("Работают только ручки Tone, Space,")); lines.add(msx::u8("Punch, Warmth и Loudness.")); }
        else {
            static const char* hz[8] = {"45 Гц", "90 Гц", "180 Гц", "360 Гц", "720 Гц", "1.8 кГц", "4.5 кГц", "11 кГц"};
            std::vector<std::pair<float, int>> moves; for (int i = 0; i < 8; ++i) moves.push_back({s.eq[size_t(i)], i});
            std::sort(moves.begin(), moves.end(), [](auto& a, auto& b) { return std::fabs(a.first) > std::fabs(b.first); });
            for (int i = 0; i < 4; ++i) if (std::fabs(moves[size_t(i)].first) >= 0.5f)
                lines.add(msx::u8(moves[size_t(i)].first > 0 ? "Добавил " : "Убрал ") + juce::String(std::fabs(moves[size_t(i)].first), 1) + msx::u8(" dB на ") + msx::u8(hz[moves[size_t(i)].second]));
            if (std::fabs(s.width) >= 0.5f) lines.add(msx::u8(s.width > 0 ? "Расширил стерео на " : "Сузил стерео на ") + juce::String(std::fabs(s.width), 1) + " dB");
            lines.add(msx::u8("Бас ниже ") + juce::String(juce::roundToInt(s.monoHz)) + msx::u8(" Гц свёл в моно"));
            if (s.ratio[0] > 1.05f) lines.add(msx::u8("Уплотнил: ratio ") + juce::String(s.ratio[0], 1) + ":1");
            lines.add(msx::u8("Громкость ") + juce::String(s.input >= 0 ? "+" : "") + juce::String(s.input, 1) + msx::u8(" dB, потолок ") + juce::String(s.ceiling, 1) + " dB");
        }
        g.setColour(kText); g.setFont(font(14));
        for (int i = 0; i < lines.size(); ++i) g.drawText(lines[i], 14, 98 + i * 22, getWidth() - 24, 20, juce::Justification::left);
    }
};

struct Bars : juce::Component {
    NeonProcessor& proc;
    explicit Bars(NeonProcessor& p) : proc(p) {}
    void paint(juce::Graphics& g) override {
        panel(g, getLocalBounds(), msx::u8("ЭКВАЛАЙЗЕР, который получился · справа: сколько прижимают компрессоры и лимитер"));
        const auto s = proc.settings();
        static const char* hz[8] = {"45", "90", "180", "360", "720", "1.8k", "4.5k", "11k"};
        const float mid = getHeight() * 0.56f, half = getHeight() * 0.28f;
        g.setColour(kDim.withAlpha(0.3f)); g.drawHorizontalLine(int(mid), 12, 740);
        for (int i = 0; i < 8; ++i) {
            const float x = 24 + i * 90.0f, v = s.eq[size_t(i)], h = juce::jlimit(-half, half, v / 9 * half);
            const Colour c = v >= 0 ? kCyan : kPink;
            g.setColour(c.withAlpha(0.2f)); g.fillRoundedRectangle(x - 3, juce::jmin(mid, mid - h) - 3, 50, std::fabs(h) + 6, 5);
            g.setColour(c); g.fillRoundedRectangle(x, juce::jmin(mid, mid - h), 44, std::fabs(h) + 1.5f, 3);
            g.setColour(kDim); g.setFont(font(11)); g.drawText(hz[i], int(x), getHeight() - 18, 44, 14, juce::Justification::centred);
            g.setColour(kText); g.drawText((v >= 0.05f ? "+" : "") + juce::String(v, 1), int(x) + 44, int(mid) - 7, 42, 14, juce::Justification::left);
        }
        const char* names[4] = {"НИЗ", "СЕР", "ВЕРХ", "ЛИМ"};
        for (int i = 0; i < 4; ++i) {
            const float x = 780 + i * 96.0f, amount = juce::jlimit(0.0f, 1.0f, proc.reduction[i].load() / 12);
            g.setColour(kViolet.withAlpha(0.15f)); g.fillRoundedRectangle(x, 30, 30, getHeight() - 52.0f, 4);
            g.setColour(i == 3 ? kOrange : kViolet); g.fillRoundedRectangle(x, 30, 30, (getHeight() - 52.0f) * amount + 1, 4);
            g.setColour(kDim); g.setFont(font(11)); g.drawText(msx::u8(names[i]), int(x) - 12, getHeight() - 18, 54, 14, juce::Justification::centred);
            g.setColour(kText); const float down = proc.reduction[i].load(); g.drawText(down < 0.05f ? juce::String("0") : "-" + juce::String(down, 1), int(x) + 34, 34, 50, 14, juce::Justification::left);
        }
    }
};

struct Timeline : juce::Component {
    NeonProcessor& proc; std::vector<float> curve; int last = -1000;
    explicit Timeline(NeonProcessor& p) : proc(p) {}
    void refresh() { curve = neon::sections(proc.track); repaint(); }
    void update() {
        const int now = int(proc.position.load() * 4);
        if (proc.listening.load() || now != last) { last = now; repaint(); }
    }
    void paint(juce::Graphics& g) override {
        panel(g, getLocalBounds(), msx::u8("КАРТА ТРЕКА · розовым отмечены дропы: там чуть шире стерео и острее атака"));
        const auto area = getLocalBounds().toFloat().reduced(12).withTrimmedTop(20);
        const int n = int(proc.track.seconds.size());
        if (proc.listening.load()) {
            g.setColour(kPink); g.setFont(font(26, true)); const int t = int(proc.heard.load());
            g.drawText(msx::u8("● слушаю ") + juce::String::formatted("%d:%02d", t / 60, t % 60), area, juce::Justification::centred); return;
        }
        if (n == 0) { g.setColour(kDim); g.setFont(font(14)); g.drawText(msx::u8("Здесь появится вся песня"), area, juce::Justification::centred); return; }
        const float w = area.getWidth() / n; float top = -70; for (float v : proc.track.seconds) top = juce::jmax(top, v);
        const bool sections = proc.value(neon::Sections) > 0.5f;
        for (int i = 0; i < n; ++i) {
            const float h = juce::jmax(2.0f, area.getHeight() * juce::jlimit(0.0f, 1.0f, (proc.track.seconds[size_t(i)] - (top - 30)) / 30));
            const float drop = sections && i < int(curve.size()) ? curve[size_t(i)] : 0.0f;
            g.setColour(kViolet.interpolatedWith(kPink, drop)); g.fillRect(area.getX() + i * w + 0.5f, area.getCentreY() - h / 2, juce::jmax(1.0f, w - 1), h);
        }
        const double at = proc.position.load();
        if (at > 0 && at < n) { g.setColour(kLime); g.fillRect(area.getX() + float(at) * w - 1, area.getY(), 2.0f, area.getHeight()); }
    }
};

// every parameter of the four modules
struct Hood : juce::Component {
    juce::OwnedArray<msx::Knob> knobs;
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> titles;
    Hood(NeonProcessor& p, juce::Component* popups) {
        setSize(1172, 626);
        auto add = [&](int index, int x, int y, Colour c) { auto* k = knobs.add(new msx::Knob(p, index, popups)); addAndMakeVisible(k); k->setBounds(x, y, 104, 84); k->slider.setColour(juce::Slider::rotarySliderFillColourId, c); };
        titles.push_back({msx::u8("1. ЭКВАЛАЙЗЕР: добавка поверх автоподбора, dB"), {16, 10, 600, 18}});
        for (int i = 0; i < 8; ++i) add(neon::Eq0 + i, 16 + i * 128, 30, kCyan);
        titles.push_back({msx::u8("2. КОМПРЕССОР И АТАКА: низ, середина, верх"), {16, 124, 600, 18}});
        for (int b = 0; b < 3; ++b) for (int i = 0; i < 5; ++i) add(neon::Comp0 + b * 5 + i, 16 + i * 128, 146 + b * 92, kViolet);
        add(neon::PunchLow, 720, 146, kOrange); add(neon::PunchMid, 720, 238, kOrange);
        titles.push_back({msx::u8("3. СТЕРЕО   4. ВЫХОД"), {16, 430, 600, 18}});
        add(neon::MonoHz, 16, 454, kPink); add(neon::Air, 144, 454, kPink); add(neon::Ceiling, 272, 454, kLime);
    }
    void paint(juce::Graphics& g) override {
        g.setColour(Colour(0xfa14121f)); g.fillRoundedRectangle(getLocalBounds().toFloat(), 12); g.setColour(kViolet); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 12, 1.5f);
        g.setColour(kText); g.setFont(font(13, true)); for (auto& t : titles) g.drawText(t.first, t.second, juce::Justification::left);
        g.setColour(kDim); g.setFont(font(13)); g.drawText(msx::u8("Двойной клик по ручке возвращает её на место. Кнопка ПОД КАПОТОМ закрывает эту панель."), 16, getHeight() - 30, 900, 18, juce::Justification::left);
    }
};

struct Page : msx::Page, juce::FileDragAndDropTarget {
    NeonProcessor& np;
    GenreMap map; Report report; Bars bars; Timeline timeline; std::unique_ptr<Hood> hood;
    juce::TextButton *listen, *load, *ref, *save, *forget, *compare, *mono, *sub, *mode, *under;
    std::unique_ptr<juce::FileChooser> files;
    juce::String shownStatus, shownKey; int shownRevision = -1, frame = 0;
    static constexpr int kW = 1200, kH = 760;
    explicit Page(NeonProcessor& p) : msx::Page(p, neonTheme(), kW, kH), np(p), map(p), report(p), bars(p), timeline(p) {
        listen = button(msx::u8("СЛУШАТЬ"), {14, 66, 150, 38}, [this] { np.listening.load() ? np.stopListening() : np.startListening(); });
        load = button(msx::u8("Файл..."), {170, 66, 90, 38}, [this] { choose(false); });
        ref = button(msx::u8("Эталон..."), {266, 66, 100, 38}, [this] { choose(true); });
        save = button(msx::u8("Сохранить мастер..."), {372, 66, 170, 38}, [this] { saveMaster(); });
        forget = button(msx::u8("Сброс"), {548, 66, 72, 38}, [this] { np.forget(); });
        compare = button(msx::u8("ДО / ПОСЛЕ"), {640, 66, 120, 38}, [this] { np.before = !np.before.load(); });
        mono = button(msx::u8("Моно"), {766, 66, 70, 38}, [this] { np.monoCheck = !np.monoCheck.load(); });
        sub = button(msx::u8("Только саб"), {842, 66, 100, 38}, [this] { np.subCheck = !np.subCheck.load(); });
        mode = button({}, {948, 66, 118, 38}, [this] { np.setHighQuality(!np.highQuality()); });
        under = button(msx::u8("Под капотом"), {1072, 66, 114, 38}, [this] { hood->setVisible(!hood->isVisible()); hood->toFront(false); });
        addAndMakeVisible(map); map.setBounds(14, 112, 430, 360);
        addAndMakeVisible(report); report.setBounds(856, 112, 330, 360);
        control(neon::Amount, {555, 116, 190, 190}, kPink);
        const Colour ring[5] = {kCyan, kViolet, kOrange, kPink, kLime};
        const int ids[5] = {neon::Tone, neon::Space, neon::Punch, neon::Warmth, neon::Louder};
        for (int i = 0; i < 5; ++i) control(ids[i], {454 + i * 79, 308, 78, 96}, ring[i]);
        control(neon::Platform, {466, 420, 230, 32}, kCyan); control(neon::Sections, {710, 420, 140, 32}, kPink);
        addAndMakeVisible(bars); bars.setBounds(14, 480, 1172, 132);
        addAndMakeVisible(timeline); timeline.setBounds(14, 620, 1172, 130);
        hood = std::make_unique<Hood>(p, this); addChildComponent(*hood); hood->setTopLeftPosition(14, 112);
        browser.toFront(false); about.toFront(false);
    }
    bool isInterestedInFileDrag(const juce::StringArray& f) override { return f.size() > 0 && juce::File(f[0]).hasFileExtension("wav;mp3;flac;aif;aiff;ogg"); }
    void filesDropped(const juce::StringArray& f, int, int) override { np.openTrack(juce::File(f[0])); }
    void choose(bool asReference) {
        files = std::make_unique<juce::FileChooser>(msx::u8(asReference ? "Эталонный трек" : "Твой трек"), juce::File(), "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg");
        juce::Component::SafePointer<Page> safe(this);
        files->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe, asReference](const juce::FileChooser& c) {
            if (safe == nullptr || !c.getResult().existsAsFile()) return;
            if (asReference) safe->np.openReference(c.getResult()); else safe->np.openTrack(c.getResult());
        });
    }
    void saveMaster() {
        files = std::make_unique<juce::FileChooser>(msx::u8("Сохранить мастер"), juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("NeonMix master.wav"), "*.wav");
        juce::Component::SafePointer<Page> safe(this);
        files->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [safe](const juce::FileChooser& c) {
            if (safe != nullptr && c.getResult() != juce::File()) safe->np.exportMaster(c.getResult().withFileExtension("wav"));
        });
    }
    void tick() override {
        msx::Page::tick();
        const bool listening = np.listening.load(), busy = np.busy();
        listen->setButtonText(msx::u8(listening ? "ГОТОВО" : "СЛУШАТЬ")); listen->setToggleState(listening, juce::dontSendNotification);
        listen->setEnabled(!busy); load->setEnabled(!busy && !listening); ref->setEnabled(!busy && !listening); forget->setEnabled(!busy && !listening);
        save->setEnabled(!busy && np.hasAudio() && np.track.ok);
        compare->setToggleState(np.before.load(), juce::dontSendNotification); mono->setToggleState(np.monoCheck.load(), juce::dontSendNotification);
        sub->setToggleState(np.subCheck.load(), juce::dontSendNotification);
        mode->setButtonText(msx::u8(np.highQuality() ? "Режим: Ultra" : "Режим: Live 0"));
        under->setToggleState(hood->isVisible(), juce::dontSendNotification);
        if (shownStatus != np.status) { shownStatus = np.status; repaint(0, 32, kW, 32); }
        if (++frame % 3) return;                                          // the drawings need no more than ten frames a second
        const auto key = np.key();
        if (shownRevision != np.revision || shownKey != key) {
            if (shownRevision != np.revision) timeline.refresh(); else timeline.repaint();
            shownRevision = np.revision; shownKey = key; map.repaint(); report.repaint(); bars.repaint();
        } else if (np.position.load() != 0) { bars.repaint(); if (frame % 15 == 0) report.repaint(); }
        timeline.update();
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(kBg); paintBar(g);
        g.setColour(np.track.ok ? kLime : kCyan); g.setFont(font(15, true)); g.drawText(np.status, 16, 38, kW - 32, 22, juce::Justification::centredLeft);
    }
};
}

juce::AudioProcessorEditor* NeonProcessor::createEditor() {
    return new msx::Editor(*this, ui::neonTheme(), [this]() -> std::unique_ptr<msx::Page> { return std::make_unique<ui::Page>(*this); });
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NeonProcessor(); }
