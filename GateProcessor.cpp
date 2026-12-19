#include "GateProcessor.h"
#include "GateEditor.h"

using namespace juce;

namespace
{
    std::unique_ptr<AudioParameterFloat> fl (const String& id, const String& name, float lo, float hi, float def,
                                             const String& unit, float skew = 1.0f, float step = 0.1f)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, step, skew), def,
                                                      AudioParameterFloatAttributes().withLabel (unit));
    }
    std::unique_ptr<AudioParameterInt> in (const String& id, const String& name, int lo, int hi, int def)
    {
        return std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def);
    }
    std::unique_ptr<AudioParameterBool> bl (const String& id, const String& name, bool def)
    {
        return std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def);
    }
    std::unique_ptr<AudioParameterChoice> ch (const String& id, const String& name, const StringArray& items, int def)
    {
        return std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def);
    }

    struct PatternDef { const char* name; const char* cells; };      // X = 100, x = 80, o = 55, . = off
    const PatternDef kPatterns[] = {
        { "Gallop",            "X.xxX.xxX.xxX.xx" },
        { "Rolling 16ths",     "XoxoXoxoXoxoXoxo" },
        { "Offbeat 8ths",      "..X...X...X...X." },
        { "Straight 8ths",     "X.x.X.x.X.x.X.x." },
        { "3-3-2",             "X..x..x.X..x..x." },
        { "3-3-3-3-2-2",       "X..x..x..x..X.x." },
        { "Syncopated",        "X..x.x..X..x.x.." },
        { "Triple roll",       "XxxoXxxoXxxoXxxo" },
        { "Build-up",          "X...X...X.X.XxXx" },
        { "Sparse",            "X.....x...X...x." },
        { "All steps",         "XXXXXXXXXXXXXXXX" },
        { "Euclid 5/16",       "@5" },
        { "Euclid 7/16",       "@7" },
        { "Euclid 9/16",       "@9" },
        { "Euclid 11/16",      "@11" }
    };
    constexpr int kNumPatterns = (int) (sizeof (kPatterns) / sizeof (kPatterns[0]));
}

PsyGateProcessor::PsyGateProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto& s : stepData) s.store (pack (psygate::Step()));
    loadPattern (0);
}

AudioProcessorValueTreeState::ParameterLayout PsyGateProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (bl ("on", "Gate On", true));
    l.add (ch ("rate", "Rate", StringArray { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "1/64" }, 3));
    l.add (in ("steps", "Steps", 1, 32, 16));
    l.add (ch ("dir", "Direction", StringArray { "Forward", "Reverse", "Ping-Pong" }, 0));
    l.add (fl ("swing", "Swing", 0.0f, 50.0f, 0.0f, "%"));
    l.add (fl ("length", "Gate Length", 5.0f, 100.0f, 55.0f, "%"));
    l.add (fl ("depth", "Depth", 0.0f, 100.0f, 100.0f, "%"));
    l.add (fl ("atk", "Attack", 0.1f, 30.0f, 0.5f, "ms", 0.4f, 0.01f));
    l.add (fl ("rel", "Release", 0.2f, 300.0f, 3.0f, "ms", 0.35f, 0.01f));
    l.add (fl ("smooth", "Smooth", 0.0f, 100.0f, 50.0f, "%"));
    l.add (fl ("accent", "Accent", 0.0f, 100.0f, 0.0f, "%"));

    l.add (in ("seed", "Seed", 1, 9999, 1));
    l.add (ch ("loop", "Random Loop", StringArray { "Evolve", "1 bar", "2 bars", "4 bars", "8 bars" }, 1));
    l.add (fl ("drop", "Drop", 0.0f, 100.0f, 0.0f, "%"));
    l.add (fl ("add", "Add", 0.0f, 100.0f, 0.0f, "%"));
    l.add (fl ("lrand", "Level Random", 0.0f, 100.0f, 0.0f, "%"));
    l.add (fl ("rchance", "Ratchet Chance", 0.0f, 100.0f, 0.0f, "%"));
    l.add (ch ("rmax", "Ratchet Max", StringArray { "2", "3", "4" }, 0));
    l.add (fl ("rdecay", "Ratchet Decay", 0.0f, 90.0f, 0.0f, "%"));
    l.add (bl ("protect", "Protect Beats", true));
    l.add (ch ("fill", "Fill", StringArray { "Off", "Every 2 bars", "Every 4 bars", "Every 8 bars" }, 0));

    l.add (bl ("repeat", "Repeat", false));
    l.add (ch ("rrate", "Repeat Rate", StringArray { "1/8", "1/16", "1/32", "1/64" }, 1));

    l.add (fl ("cutoff", "Cutoff", 100.0f, 20000.0f, 20000.0f, "Hz", 0.3f, 1.0f));
    l.add (fl ("res", "Resonance", 0.0f, 95.0f, 20.0f, "%"));
    l.add (fl ("envamt", "Filter Env", -100.0f, 100.0f, 0.0f, "%"));

    l.add (fl ("inDb", "Input", -24.0f, 24.0f, 0.0f, "dB"));
    l.add (fl ("outDb", "Output", -24.0f, 12.0f, 0.0f, "dB"));
    l.add (fl ("mix", "Mix", 0.0f, 100.0f, 100.0f, "%"));
    return l;
}

void PsyGateProcessor::setParam (const String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}

uint32_t PsyGateProcessor::pack (const psygate::Step& s)
{
    return (uint32_t) (jlimit (0, 100, (int) s.level)) | ((uint32_t) (jlimit (1, 4, (int) s.ratchet) - 1) << 7)
         | ((s.tie ? 1u : 0u) << 9) | ((uint32_t) jlimit (0, 100, (int) s.prob) << 10);
}
psygate::Step PsyGateProcessor::unpack (uint32_t w)
{
    psygate::Step s;
    s.level   = (uint8_t) jlimit (0, 100, (int) (w & 127u));
    s.ratchet = (uint8_t) (1 + (int) ((w >> 7) & 3u));
    s.tie     = ((w >> 9) & 1u) != 0;
    s.prob    = (uint8_t) jlimit (0, 100, (int) ((w >> 10) & 127u));
    return s;
}

StringArray PsyGateProcessor::patternNames()
{
    StringArray n;
    for (auto& p : kPatterns) n.add (p.name);
    return n;
}

void PsyGateProcessor::loadPattern (int index)
{
    index = jlimit (0, kNumPatterns - 1, index);
    const String cells (kPatterns[index].cells);
    int n = 16;
    psygate::Step z;
    if (cells.startsWithChar ('@'))
    {
        const int hits = cells.substring (1).getIntValue();
        for (int i = 0; i < 16; ++i)
        {
            psygate::Step s;
            if (((i * hits) % 16) < hits) s.level = (uint8_t) ((i * hits) / 16 == 0 && i == 0 ? 100 : 85);
            setStep (i, s);
        }
        auto first = getStep (0); first.level = 100; setStep (0, first);
    }
    else
    {
        n = cells.length();
        for (int i = 0; i < 16; ++i)
        {
            psygate::Step s;
            const juce_wchar c = i < n ? cells[i] : '.';
            s.level = c == 'X' ? 100 : c == 'x' ? 80 : c == 'o' ? 55 : 0;
            setStep (i, s);
        }
    }
    for (int i = 16; i < psygate::kMaxSteps; ++i) setStep (i, psygate::Step());
    setParam ("steps", 16.0f);
}

void PsyGateProcessor::randomizePattern()
{
    Random r (Time::getMillisecondCounter());
    const int n = jlimit (1, psygate::kMaxSteps, (int) get ("steps"));
    const int perBeat = jmax (1, (int) std::lround (1.0 / psygate::rateQuarters ((int) get ("rate"))));
    int on = 0;
    for (int tries = 0; tries < 20 && on < jmax (2, n / 4); ++tries)
    {
        on = 0;
        for (int i = 0; i < psygate::kMaxSteps; ++i)
        {
            psygate::Step s;
            if (i < n)
            {
                const bool beat = (i % perBeat) == 0, eighth = (i % perBeat) == perBeat / 2;
                const float w = beat ? 0.95f : eighth ? 0.7f : 0.38f;
                if (r.nextFloat() < w)
                {
                    s.level = (uint8_t) (beat ? 100 : 55 + r.nextInt (31));
                    if (! beat && r.nextFloat() < 0.08f) s.ratchet = 2;
                    ++on;
                }
            }
            setStep (i, s);
        }
    }
}

void PsyGateProcessor::clearPattern()  { for (int i = 0; i < psygate::kMaxSteps; ++i) setStep (i, psygate::Step()); }
void PsyGateProcessor::allOn()         { for (int i = 0; i < psygate::kMaxSteps; ++i) { auto s = getStep (i); s.level = 100; setStep (i, s); } }
void PsyGateProcessor::rerollSeed()    { setParam ("seed", (float) (1 + Random::getSystemRandom().nextInt (9999))); }

void PsyGateProcessor::rotatePattern (int by)
{
    const int n = jlimit (1, psygate::kMaxSteps, (int) get ("steps"));
    std::vector<psygate::Step> t ((size_t) n);
    for (int i = 0; i < n; ++i) t[(size_t) (((i + by) % n + n) % n)] = getStep (i);
    for (int i = 0; i < n; ++i) setStep (i, t[(size_t) i]);
}

void PsyGateProcessor::readParams (psygate::Params& p) const
{
    p.on = get ("on") > 0.5f;
    p.rate = (int) get ("rate"); p.steps = (int) get ("steps"); p.dir = (int) get ("dir");
    p.swing = get ("swing") * 0.01f; p.length = get ("length") * 0.01f; p.depth = get ("depth") * 0.01f;
    p.attackMs = get ("atk"); p.releaseMs = get ("rel"); p.smooth = get ("smooth") * 0.01f; p.accent = get ("accent") * 0.01f;
    p.seed = (int) get ("seed"); p.loopIdx = (int) get ("loop");
    p.drop = get ("drop") * 0.01f; p.add = get ("add") * 0.01f; p.levelRand = get ("lrand") * 0.01f;
    p.ratchetChance = get ("rchance") * 0.01f; p.ratchetMax = 2 + (int) get ("rmax"); p.ratchetDecay = get ("rdecay") * 0.01f;
    p.protectBeats = get ("protect") > 0.5f; p.fillIdx = (int) get ("fill");
    p.repeatOn = get ("repeat") > 0.5f; p.repeatRate = (int) get ("rrate");
    p.cutoff = get ("cutoff"); p.res = get ("res") * 0.01f; p.envAmt = get ("envamt") * 0.01f;
    p.inDb = get ("inDb"); p.outDb = get ("outDb"); p.mix = get ("mix") * 0.01f;
    for (int i = 0; i < psygate::kMaxSteps; ++i) p.step[i] = getStep (i);
}

bool PsyGateProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return (o == AudioChannelSet::mono() || o == AudioChannelSet::stereo()) && o == l.getMainInputChannelSet();
}

void PsyGateProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    scratch.assign ((size_t) jmax (1, samplesPerBlock) + 8, 0.0f);
}

void PsyGateProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), numCh = buffer.getNumChannels();
    for (int c = getTotalNumInputChannels(); c < numCh; ++c) buffer.clear (c, 0, n);
    if (n < 1 || numCh < 1) return;

    static thread_local psygate::Params p;
    readParams (p);

    psygate::Transport t;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            t.playing = pos->getIsPlaying();
            if (auto b = pos->getBpm()) t.bpm = *b;
            if (auto q = pos->getPpqPosition()) t.ppq = *q;
            if (auto ts = pos->getTimeSignature())
                if (ts->denominator > 0) p.barQuarters = 4.0 * (double) ts->numerator / (double) ts->denominator;
        }

    if ((int) scratch.size() < n) scratch.assign ((size_t) n + 8, 0.0f);
    float* L = buffer.getWritePointer (0);
    if (numCh >= 2) engine.process (L, buffer.getWritePointer (1), n, p, t);
    else
    {
        std::copy (L, L + n, scratch.begin());
        engine.process (L, scratch.data(), n, p, t);
    }
    uiStep.store (engine.currentPatternIndex());
    uiGate.store (engine.gateLevel());
    uiPlaying.store (t.playing);
}

AudioProcessorEditor* PsyGateProcessor::createEditor() { return new PsyGateEditor (*this); }

void PsyGateProcessor::getStateInformation (MemoryBlock& destData)
{
    String s;
    for (int i = 0; i < psygate::kMaxSteps; ++i) s << (i ? "," : "") << (int64) stepData[(size_t) i].load();
    apvts.state.setProperty ("steps", s, nullptr);
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, destData);
}

void PsyGateProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (ValueTree::fromXml (*xml));
            const auto tok = StringArray::fromTokens (apvts.state.getProperty ("steps").toString(), ",", "");
            for (int i = 0; i < psygate::kMaxSteps && i < tok.size(); ++i)
                stepData[(size_t) i].store ((uint32_t) tok[i].getLargeIntValue());
        }
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PsyGateProcessor(); }
