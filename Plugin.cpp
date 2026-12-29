#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
using namespace juce;

// thr, ratio, atk ms, rel ms, knee, mix %, sat %, drive %, hpf Hz, mode
struct Preset { const char* name; float v[10]; };
static const char* presetIds[10] = {"thresh","ratio","attack","release","knee","mix","sat","drive","hpf","mode"};
static const Preset presets[] = {
 {"VOCES"},
 {"Warm Vocal",{-20,3,10,150,8,100,35,30,90,0}},{"Modern Vocal",{-22,4,5,90,6,100,18,20,100,1}},
 {"Vintage Vocal",{-24,3,15,250,10,100,50,45,80,0}},{"Vocal Presence",{-20,3.5f,25,100,6,100,30,35,140,1}},
 {"Smooth Vocal",{-22,2.5f,20,300,12,100,22,22,90,2}},{"Vocal Glue",{-18,2,30,200,10,100,25,25,90,0}},
 {"Radio Voice",{-28,8,3,80,4,100,40,40,150,1}},{"Vocal Master",{-16,1.8f,30,250,12,100,15,15,80,2}},
 {"SNARE"},
 {"Snare Punch",{-18,4,25,90,4,100,30,35,120,1}},{"Vintage Snare",{-20,4,15,180,8,100,55,50,100,0}},
 {"Analog Snare",{-18,3,12,120,6,100,45,40,100,0}},{"Snare Body",{-22,3,35,200,8,70,40,40,80,0}},
 {"Snare Attack",{-20,5,40,70,3,100,20,30,120,1}},{"Snare Control",{-22,6,2,100,4,100,20,20,100,1}},
 {"KICK"},
 {"Deep Kick",{-16,3,30,150,6,100,40,35,20,0}},{"Punch Kick",{-18,4,30,80,4,100,30,35,30,1}},
 {"Vintage Kick",{-18,3,20,200,10,100,55,45,20,0}},{"Tight Kick",{-20,6,8,60,3,100,18,20,40,1}},
 {"Analog Drum",{-24,5,10,120,6,60,50,50,60,0}},
 {"808"},
 {"808 Control",{-18,6,15,200,6,100,20,20,20,1}},{"808 Warmth",{-16,2.5f,30,300,10,100,55,45,20,0}},
 {"Deep 808",{-18,3,40,400,8,100,35,35,20,0}},{"808 Punch",{-18,4,35,120,4,100,40,45,30,1}},
 {"Smooth 808",{-20,3,25,500,12,100,25,25,20,2}},{"Analog Bass",{-20,4,20,180,8,100,50,45,30,0}},
 {"BASS"},
 {"Bass Warmth",{-18,3,25,180,10,100,50,40,30,0}},{"Bass Glue",{-20,2.5f,30,220,10,100,30,30,40,0}},
 {"Vintage Bass",{-22,4,20,250,8,100,60,50,30,0}},{"Modern Bass",{-20,4,10,100,5,100,20,25,40,1}},
 {"Bass Control",{-24,6,8,150,6,100,18,20,30,1}},{"Tube Bass",{-18,3,20,200,8,100,70,65,30,0}},
 {"MIX BUS"},
 {"Analog Glue",{-14,2,30,200,10,100,25,25,90,0}},{"Warm Mix",{-14,1.7f,30,300,12,100,40,30,70,0}},
 {"Vintage Bus",{-16,2.5f,20,350,10,100,45,40,80,0}},{"Modern Glue",{-14,2,30,150,8,100,12,15,100,1}},
 {"Punchy Mix",{-16,4,40,100,6,70,20,25,120,1}},{"Smooth Bus",{-14,1.5f,50,400,14,100,18,20,80,2}},
 {"MASTERING"},
 {"Tube Mastering",{-12,1.6f,40,300,14,100,25,22,60,2}},{"Warm Master",{-12,1.5f,50,400,14,100,35,28,50,2}},
 {"Transparent Master",{-10,1.3f,40,250,14,100,0,0,60,2}},{"Analog Density",{-18,2,25,200,12,60,40,35,80,2}},
 {"Vintage Mastering",{-14,1.8f,35,500,14,100,45,35,60,0}},{"Smooth Limiting",{-8,10,1,200,8,100,10,10,60,2}},
 {"INSTRUMENTOS"},
 {"Acoustic Guitar",{-20,2.5f,20,180,10,100,22,22,100,2}},{"Electric Guitar",{-18,3,15,150,8,100,40,40,90,0}},
 {"Piano Soft",{-20,2,35,350,14,100,15,15,40,2}},{"Piano Punch",{-20,4,30,120,6,100,25,30,60,1}},
 {"Synth Warm",{-18,2.5f,20,250,10,100,55,45,40,0}},{"Strings Smooth",{-18,1.8f,60,500,14,100,20,18,60,2}}};

class Processor : public AudioProcessor, private Timer {
public:
    AudioProcessorValueTreeState state;
    std::atomic<float> inDb {-90}, outDb {-90}, grDb {0};

    Processor() : AudioProcessor(BusesProperties().withInput("In", AudioChannelSet::stereo())
        .withInput("Sidechain", AudioChannelSet::stereo(), false).withOutput("Out", AudioChannelSet::stereo())),
        state(*this, nullptr, "STATE", layout()) {
        for (int i = 0; i < 2; ++i)
            os[i] = std::make_unique<dsp::Oversampling<float>>(2, i + 1,
                dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        startTimerHz(10);
    }
    ~Processor() override { stopTimer(); }

    static AudioProcessorValueTreeState::ParameterLayout layout() {
        AudioProcessorValueTreeState::ParameterLayout l;
        auto f = [&](const char* id, const char* n, float lo, float hi, float def, float mid = 0) {
            NormalisableRange<float> r(lo, hi, 0.01f);
            if (mid != 0) r.setSkewForCentre(mid);
            l.add(std::make_unique<AudioParameterFloat>(ParameterID{id, 1}, n, r, def));
        };
        auto b = [&](const char* id, const char* n, bool d) { l.add(std::make_unique<AudioParameterBool>(ParameterID{id, 1}, n, d)); };
        f("input","Input",-24,24,0); f("output","Output",-24,24,0);
        f("thresh","Threshold",-40,10,-18); f("ratio","Ratio",1,20,3,4);
        f("attack","Attack",0.1f,100,10,10); f("release","Release",20,2000,200,200);
        f("knee","Knee",0,18,8); f("mix","Mix",0,100,100);
        f("sat","Saturation",0,100,25); f("drive","Tube Drive",0,100,25);
        f("link","Stereo Link",0,100,100); f("hpf","SC HPF",20,500,90,100);
        l.add(std::make_unique<AudioParameterChoice>(ParameterID{"mode",1}, "Tube Mode",
            StringArray{"Vintage Tube","Modern Tube","Mastering Tube"}, 0));
        l.add(std::make_unique<AudioParameterChoice>(ParameterID{"os",1}, "Oversampling", StringArray{"1x","2x","4x"}, 1));
        b("sc","Ext Sidechain",false); b("listen","SC Listen",false); b("auto","Auto Gain",false);
        b("autorel","Auto Release",false); b("bypass","Bypass",false);
        return l;
    }

    float get(const char* id) const { return state.getRawParameterValue(id)->load(); }
    void set(const char* id, float v) {
        auto* p = state.getParameter(id);
        p->setValueNotifyingHost(p->convertTo0to1(v));
    }
    void timerCallback() override {
        const int i = (int) get("os");
        setLatencySamples(i ? roundToInt(os[i - 1]->getLatencyInSamples()) : 0);
    }
    void prepareToPlay(double rate, int block) override {
        sr = rate; maxBlock = jmax(1, block); lastOs = -1;
        for (auto& o : os) o->initProcessing((size_t) maxBlock);
        timerCallback();
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        auto m = l.getMainOutputChannelSet();
        return m == l.getMainInputChannelSet() && (m == AudioChannelSet::mono() || m == AudioChannelSet::stereo());
    }

    void processBlock(AudioBuffer<float>& buffer, MidiBuffer&) override {
        ScopedNoDenormals noDenormals;
        auto main = getBusBuffer(buffer, true, 0);
        auto side = getBusBuffer(buffer, true, 1);
        const int ch = jmin(2, main.getNumChannels()), idx = (int) get("os"), factor = 1 << idx;
        const double rate = sr * factor;
        const float byp = get("bypass");
        const float target[9] = { Decibels::decibelsToGain(get("input")), Decibels::decibelsToGain(get("output")),
            get("thresh"), get("ratio"), get("knee"), get("mix") * 0.01f, get("sat") * 0.01f, get("drive") * 0.01f, byp };
        if (idx != lastOs) {
            lastOs = idx;
            for (auto& o : os) o->reset();
            for (int i = 0; i < 9; ++i) { sm[i].reset(rate, 0.02); sm[i].setCurrentAndTargetValue(target[i]); }
            fast = slow = 0;
            for (int c = 0; c < 2; ++c) hp[c] = hpX[c] = dcX[c] = dcY[c] = low[c] = 0;
        }
        for (int i = 0; i < 9; ++i) sm[i].setTargetValue(target[i]);

        const int mode = (int) get("mode");
        const float bias = mode == 0 ? 0.25f : mode == 1 ? 0.08f : 0.14f;
        const float driveScale = mode == 0 ? 4.0f : mode == 1 ? 2.5f : 1.8f;
        const float variMu = mode == 0 ? 0.05f : mode == 2 ? 0.025f : 0.0f;
        auto coef = [rate](float ms) { return (float) std::exp(-1.0 / (0.001 * ms * rate)); };
        const float att = coef(get("attack")), rel = coef(get("release"));
        const float slowAtt = coef(200.0f), slowRel = coef(1500.0f);
        const float hpA = (float) std::exp(-MathConstants<double>::twoPi * get("hpf") / rate);
        const float dcA = (float) std::exp(-MathConstants<double>::twoPi * 5.0 / rate);
        const float lowA = (float) std::exp(-MathConstants<double>::twoPi * 150.0 / rate);
        const float link = get("link") * 0.01f;
        const bool ext = get("sc") > 0.5f && side.getNumChannels() > 0;
        const bool listen = get("listen") > 0.5f, autoG = get("auto") > 0.5f, autoR = get("autorel") > 0.5f;
        float inPk = 0, outPk = 0, grMax = 0;

        for (int start = 0; start < main.getNumSamples(); start += maxBlock) {
            const int len = jmin(maxBlock, main.getNumSamples() - start);
            inPk = jmax(inPk, main.getMagnitude(start, len));
            auto base = dsp::AudioBlock<float>(main).getSubsetChannelBlock(0, (size_t) ch)
                            .getSubBlock((size_t) start, (size_t) len);
            auto up = idx ? os[idx - 1]->processSamplesUp(base) : base;

            for (int n = 0; n < (int) up.getNumSamples(); ++n) {
                float v[9];
                for (int i = 0; i < 9; ++i) v[i] = sm[i].getNextValue();
                float dry[2] {}, wet[2] {}, key[2] {}, level[2] {};
                for (int c = 0; c < ch; ++c) {
                    dry[c] = up.getSample(c, n);
                    wet[c] = dry[c] * v[0];
                    const float k = ext ? side.getSample(jmin(c, side.getNumChannels() - 1), start + n / factor) : wet[c];
                    hp[c] = hpA * (hp[c] + k - hpX[c]); hpX[c] = k;
                    key[c] = hp[c]; level[c] = std::abs(key[c]);
                }
                const float peak = jmax(level[0], level[1]);
                // Linked detector: per-channel level blended towards the loudest channel
                const float det = ch > 1 ? jmax(level[0] + link * (peak - level[0]), level[1] + link * (peak - level[1])) : level[0];
                const float over = Decibels::gainToDecibels(det, -90.0f) - v[2];
                const float knee = jmax(0.01f, v[4]);
                const float soft = over <= -knee / 2 ? 0.0f : over >= knee / 2 ? over : square(over + knee / 2) / (2 * knee);
                const float ratio = v[3] * (1.0f + variMu * soft);
                const float want = soft * (1.0f - 1.0f / ratio);
                fast = want + (want > fast ? att : rel) * (fast - want);
                slow = want + (want > slow ? slowAtt : slowRel) * (slow - want);
                const float gr = autoR ? jmax(fast, slow) : fast;
                grMax = jmax(grMax, gr * (1.0f - v[8]));
                const float makeup = autoG ? jmax(0.0f, -v[2] * (1.0f - 1.0f / v[3]) * 0.4f) : 0.0f;
                const float gain = Decibels::decibelsToGain(makeup - gr);

                // Unlinked channels get their own static reduction offset
                for (int c = 0; c < ch; ++c) {
                    const float ownDb = jmax(0.0f, peak > 0 ? Decibels::gainToDecibels(peak / jmax(level[c], 1.0e-5f)) : 0.0f);
                    const float relief = jmin(gr, (1.0f - link) * ownDb * (1.0f - 1.0f / ratio));
                    float x = wet[c] * gain * Decibels::decibelsToGain(relief);
                    const float k = 1.0f + v[7] * driveScale;
                    const float t0 = std::tanh(bias);
                    float d = (std::tanh(k * x + bias) - t0) / (k * (1.0f - t0 * t0)) - x; // tube
                    low[c] = x + lowA * (low[c] - x);
                    d += v[7] * (std::tanh(1.5f * low[c]) / 1.5f - low[c]);                 // transformer
                    dcY[c] = d - dcX[c] + dcA * dcY[c]; dcX[c] = d;
                    x = (x + v[6] * dcY[c]) * v[1];
                    float y = dry[c] + v[5] * (x - dry[c]);
                    if (listen) y = key[c];
                    up.setSample(c, n, y + v[8] * (dry[c] - y));
                }
            }
            if (idx) os[idx - 1]->processSamplesDown(base);
            outPk = jmax(outPk, main.getMagnitude(start, len));
        }
        inDb = Decibels::gainToDecibels(inPk, -90.0f);
        outDb = Decibels::gainToDecibels(outPk, -90.0f);
        grDb = grMax;
    }

    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const String getName() const override { return "ModeTrack Valvulas Tubos"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    AudioProcessorParameter* getBypassParameter() const override { return state.getParameter("bypass"); }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int, const String&) override {}
    void getStateInformation(MemoryBlock& m) override {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary(*xml, m);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto xml = getXmlFromBinary(data, size))
            if (xml->hasTagName("STATE")) state.replaceState(ValueTree::fromXml(*xml));
    }
    ValueTree other; bool isB = false;
private:
    std::unique_ptr<dsp::Oversampling<float>> os[2];
    SmoothedValue<float> sm[9];
    double sr = 44100; int maxBlock = 512, lastOs = -1;
    float fast = 0, slow = 0, hp[2] {}, hpX[2] {}, dcX[2] {}, dcY[2] {}, low[2] {};
};

static const Colour amber(0xffffa62b), dark(0xff15110d);

struct Look : LookAndFeel_V4 {
    Look() {
        setColour(Slider::textBoxTextColourId, amber);
        setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
        for (int id : {(int) ComboBox::textColourId, (int) TextButton::textColourOffId, (int) ToggleButton::textColourId,
                       (int) ToggleButton::tickColourId, (int) Label::textColourId}) setColour(id, amber);
        setColour(ComboBox::backgroundColourId, dark);
        setColour(TextButton::buttonColourId, dark);
    }
    void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&) override {
        auto r = Rectangle<int>(x, y, w, h).toFloat().reduced(8);
        const float d = jmin(r.getWidth(), r.getHeight()), a = a0 + pos * (a1 - a0);
        r = r.withSizeKeepingCentre(d, d);
        auto c = r.getCentre();
        g.setColour(Colours::black.withAlpha(0.6f)); g.fillEllipse(r.translated(3, 5));
        g.setGradientFill(ColourGradient(Colour(0xff5a5048), r.getX(), r.getY(), Colour(0xff0b0907), r.getRight(), r.getBottom(), false));
        g.fillEllipse(r);
        g.setColour(Colour(0xff8a6a30)); g.drawEllipse(r, 1.5f);
        g.setColour(amber);
        g.drawLine({c.getPointOnCircumference(d * 0.18f, a), c.getPointOnCircumference(d * 0.45f, a)}, 3.5f);
    }
};

struct Knob { Slider s; Label l; std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> a; };
struct Toggle { ToggleButton b; std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> a; };

struct Panel : Component, private Timer {
    Processor& p;
    Knob knobs[12]; Toggle toggles[5];
    ComboBox preset, mode, os, scale;
    TextButton save {"Guardar"}, load {"Cargar"}, reset {"Reset"}, ab {"A"}, prev {"<"}, next {">"};
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> modeA, osA;
    std::unique_ptr<FileChooser> chooser;
    float vu = -40, gr = 0, glow = 0;

    Panel(Processor& proc) : p(proc) {
        const char* ids[12] = {"input","output","thresh","ratio","attack","release","knee","mix","sat","drive","link","hpf"};
        const char* tips[12] = {"Nivel de entrada (dB)","Nivel de salida (dB)","Umbral de compresion (dB)","Relacion de compresion",
            "Ataque (ms)","Liberacion (ms)","Suavidad del codo (dB)","Mezcla paralela (%)","Cantidad de saturacion (%)",
            "Intensidad de la valvula (%)","Enlace estereo (%)","Filtro pasa altos del detector (Hz)"};
        for (int i = 0; i < 12; ++i) {
            auto& k = knobs[i];
            k.s.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            k.s.setTextBoxStyle(Slider::TextBoxBelow, false, 70, 18);
            k.s.setTooltip(tips[i]);
            k.l.setText(p.state.getParameter(ids[i])->getName(30).toUpperCase(), dontSendNotification);
            k.l.setJustificationType(Justification::centred);
            addAndMakeVisible(k.s); addAndMakeVisible(k.l);
            k.a = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(p.state, ids[i], k.s);
            if (i < 2) { k.s.setBounds(i ? 960 : 100, 310, 140, 140); k.l.setBounds(k.s.getX(), 290, 140, 20); }
            else { const int x = 20 + (i - 2) * 116; k.l.setBounds(x, 490, 110, 20); k.s.setBounds(x, 510, 110, 130); }
        }
        const char* tid[5] = {"bypass","auto","autorel","sc","listen"};
        const char* tn[5] = {"Bypass","Auto Gain","Auto Release","Sidechain Ext","SC Listen"};
        for (int i = 0; i < 5; ++i) {
            toggles[i].b.setButtonText(tn[i]);
            toggles[i].b.setTooltip(tn[i]);
            toggles[i].b.setBounds(60 + i * 225, 660, 180, 30);
            addAndMakeVisible(toggles[i].b);
            toggles[i].a = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(p.state, tid[i], toggles[i].b);
        }
        for (int i = 0; i < numElementsInArray(presets); ++i)
            if (presets[i].v[1] == 0) preset.addSectionHeading(presets[i].name);
            else preset.addItem(presets[i].name, i + 1);
        preset.setTextWhenNothingSelected("Presets");
        preset.onChange = [this] {
            const int i = preset.getSelectedId() - 1;
            if (i < 0) return;
            for (int j = 0; j < 10; ++j) p.set(presetIds[j], presets[i].v[j]);
        };
        prev.onClick = [this] { step(-1); };
        next.onClick = [this] { step(1); };
        mode.addItemList({"Vintage Tube","Modern Tube","Mastering Tube"}, 1);
        os.addItemList({"OS 1x","OS 2x","OS 4x"}, 1);
        modeA = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(p.state, "mode", mode);
        osA = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(p.state, "os", os);
        for (int s : {75,80,90,100,110,125,150,175}) scale.addItem(String(s) + "%", s);
        scale.setTextWhenNothingSelected("Escala");
        scale.onChange = [this] {
            const float s = scale.getSelectedId() / 100.0f;
            if (s > 0) if (auto* e = findParentComponentOfClass<AudioProcessorEditor>())
                e->setSize(roundToInt(1200 * s), roundToInt(720 * s));
        };
        ab.setButtonText(p.isB ? "B" : "A");
        ab.onClick = [this] {
            auto current = p.state.copyState();
            if (p.other.isValid()) p.state.replaceState(p.other);
            p.other = current; p.isB = ! p.isB;
            ab.setButtonText(p.isB ? "B" : "A");
        };
        reset.onClick = [this] {
            for (auto* q : p.getParameters()) q->setValueNotifyingHost(q->getDefaultValue());
            preset.setSelectedId(0, dontSendNotification);
        };
        save.onClick = [this] { choose(true); };
        load.onClick = [this] { choose(false); };
        Component* top[] = {&prev,&preset,&next,&save,&load,&reset,&ab,&mode,&os,&scale};
        const int widths[] = {35,230,35,85,85,70,45,160,90,90};
        for (int i = 0, x = 90; i < 10; x += widths[i++] + 10) { top[i]->setBounds(x, 75, widths[i], 30); addAndMakeVisible(top[i]); }
        setSize(1200, 720);
        startTimerHz(30);
    }
    void step(int dir) {
        const int n = numElementsInArray(presets);
        int i = preset.getSelectedId() - 1;
        do i = (i + dir + n) % n; while (presets[i].v[1] == 0);
        preset.setSelectedId(i + 1);
    }
    void choose(bool saving) {
        chooser = std::make_unique<FileChooser>("Preset ModeTrack", File::getSpecialLocation(File::userDocumentsDirectory), "*.mtpreset");
        const int flags = saving ? FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting
                                 : FileBrowserComponent::openMode;
        chooser->launchAsync(flags | FileBrowserComponent::canSelectFiles, [this, saving](const FileChooser& fc) {
            auto file = fc.getResult();
            if (file == File()) return;
            if (saving) { if (auto x = p.state.copyState().createXml()) x->writeTo(file.withFileExtension("mtpreset")); }
            else if (auto x = parseXML(file)) if (x->hasTagName("STATE")) p.state.replaceState(ValueTree::fromXml(*x));
        });
    }
    void timerCallback() override {
        const float level = jlimit(-20.0f, 3.0f, p.outDb.load() + 18.0f); // 0 VU = -18 dBFS
        vu += 0.2f * (level - vu);
        gr += 0.3f * (p.grDb.load() - gr);
        glow += 0.1f * (jlimit(0.0f, 1.0f, (p.inDb.load() + 48) / 48) - glow);
        repaint(0, 120, 1200, 350);
    }
    void paint(Graphics& g) override {
        g.setGradientFill(ColourGradient(Colour(0xff2a231c), 0, 0, Colour(0xff0a0806), 0, 720, false));
        g.fillAll();
        g.setColour(amber);
        g.setFont(FontOptions("Times New Roman", 34, Font::bold));
        g.drawText("MODETRACK VALVULAS TUBOS", 0, 8, 1200, 38, Justification::centred);
        g.setFont(FontOptions(14));
        g.drawText("PROFESSIONAL ANALOG TUBE COMPRESSOR", 0, 45, 1200, 20, Justification::centred);
        for (int i = 0; i < 4; ++i) { // tubes
            Rectangle<float> t((i < 2 ? 80.0f : 940.0f) + (i % 2) * 110.0f, 135, 70, 145);
            g.setGradientFill(ColourGradient(amber.withAlpha(0.25f + 0.6f * glow), t.getCentreX(), t.getCentreY(),
                                             Colours::transparentBlack, t.getRight() + 15, t.getCentreY(), true));
            g.fillRect(t.expanded(20, 0));
            g.setColour(Colours::white.withAlpha(0.25f)); g.drawRoundedRectangle(t, 30, 2);
            g.fillRect(t.getX() + 14, t.getY() + 20, 5.0f, 70.0f);
            g.setColour(amber); g.fillRect(t.getCentreX() - 3, t.getY() + 40, 6.0f, 70.0f);
            g.setColour(Colour(0xff050403)); g.fillRect(t.withTop(t.getBottom() - 22));
        }
        Rectangle<float> m(350, 130, 500, 270); // VU meter
        g.setGradientFill(ColourGradient(Colour(0xffffcc66), 600, 370, Colour(0xff8a4a08), 350, 130, true));
        g.fillRoundedRectangle(m, 14);
        const Point<float> c(600, 420);
        auto angle = [](float db) { return jmap(db, -20.0f, 3.0f, -0.85f, 0.85f); };
        g.setFont(FontOptions(16, Font::bold));
        for (int db : {-20,-10,-7,-5,-3,-2,-1,0,1,2,3}) {
            const float a = angle((float) db);
            g.setColour(db > 0 ? Colours::darkred : Colours::black);
            g.drawLine({c.getPointOnCircumference(215, a), c.getPointOnCircumference(235, a)}, 2);
            auto tp = c.getPointOnCircumference(252, a);
            g.drawText(String(db), Rectangle<float>(30, 18).withCentre(tp), Justification::centred);
        }
        g.setColour(Colours::black);
        g.drawText("VU", 550, 270, 100, 24, Justification::centred);
        g.drawText("GR " + String(gr, 1) + " dB", 500, 300, 200, 22, Justification::centred);
        g.drawText("IN " + String(p.inDb.load(), 1) + "    OUT " + String(p.outDb.load(), 1) + " dBFS",
                   400, 370, 400, 20, Justification::centred);
        g.drawLine({c.getPointOnCircumference(100, angle(vu)), c.getPointOnCircumference(225, angle(vu))}, 2.5f);
        g.setColour(amber.withAlpha(0.2f + 0.8f * glow)); g.fillEllipse(590, 420, 20, 20);
    }
};

struct Editor : AudioProcessorEditor {
    Look look; Panel panel; TooltipWindow tips {this};
    Editor(Processor& p) : AudioProcessorEditor(p), panel(p) {
        setLookAndFeel(&look);
        addAndMakeVisible(panel);
        setResizable(true, true);
        setResizeLimits(900, 540, 2100, 1260);
        getConstrainer()->setFixedAspectRatio(1200.0 / 720.0);
        const int w = p.state.state.getProperty("width", 1200);
        setSize(w, w * 3 / 5);
    }
    ~Editor() override { setLookAndFeel(nullptr); }
    void resized() override {
        panel.setTransform(AffineTransform::scale(getWidth() / 1200.0f));
        static_cast<Processor&>(processor).state.state.setProperty("width", getWidth(), nullptr);
    }
};

AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
