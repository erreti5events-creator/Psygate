#include "GateEditor.h"

using namespace juce;
using namespace psyui;

namespace
{
    // 5x7 pixel logo "PSYGATE": one rainbow colour per row, dark outline and drop shadow
    void drawLogo (Graphics& g, int x, int y, int s)
    {
        static const char* P[7] = { "####.", "#...#", "#...#", "####.", "#....", "#....", "#...." };
        static const char* S[7] = { ".###.", "#...#", "#....", ".###.", "....#", "#...#", ".###." };
        static const char* Y[7] = { "#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.." };
        static const char* G[7] = { ".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".###." };
        static const char* A[7] = { ".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" };
        static const char* T[7] = { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.." };
        static const char* E[7] = { "#####", "#....", "#....", "####.", "#....", "#....", "#####" };
        const char** glyphs[7] = { P, S, Y, G, A, T, E };
        for (int pass = 0; pass < 2; ++pass)
            for (int gi = 0; gi < 7; ++gi)
                for (int row = 0; row < 7; ++row)
                    for (int col = 0; col < 5; ++col)
                    {
                        if (glyphs[gi][row][col] != '#') continue;
                        const int px = x + (gi * 6 + col) * s, py = y + row * s;
                        if (pass == 0)
                        {
                            g.setColour (Colour (0xff15152e));
                            g.fillRect (px - 2, py - 2, s + 4, s + 4);
                            g.fillRect (px + 2, py + 3, s + 2, s + 2);
                        }
                        else
                        {
                            g.setColour (theme::rainbow ((float) row / 6.0f));
                            g.fillRect (px, py, s, s);
                        }
                    }
    }

    class ActionButton : public Component
    {
    public:
        ActionButton (const String& text, Colour accent, std::function<void()> fn)
        {
            button.setButtonText (text);
            button.getProperties().set ("accent", (int) accent.getARGB());
            button.onClick = std::move (fn);
            addAndMakeVisible (button);
        }
        void resized() override { button.setBounds (getLocalBounds().reduced (4, 3)); }
        TextButton button;
    };

    // ------------------------------------------------------------------------------------------
    //  the step grid: LEVEL / RATCHET / PROB / TIE lanes, 32 steps, live play head
    // ------------------------------------------------------------------------------------------
    class StepGrid : public Component, private Timer
    {
    public:
        explicit StepGrid (PsyGateProcessor& p) : proc (p) { startTimerHz (30); }

        void paint (Graphics& g) override
        {
            pixelBox (g, getLocalBounds(), theme::panel, theme::line);
            const int n = jlimit (1, psygate::kMaxSteps, (int) proc.get ("steps"));
            const int perBeat = jmax (1, (int) std::lround (1.0 / psygate::rateQuarters ((int) proc.get ("rate"))));
            const int play = proc.uiStep.load();
            const float cw = cellW();
            static const char* names[kLanes] = { "LEVEL", "RATCHET", "PROB %", "TIE" };
            static const Colour laneCol[kLanes] = { theme::pink, theme::orange, theme::green, theme::cyan };

            g.setFont (fnt (11.0f, true));
            for (int l = 0; l < kLanes; ++l)
            {
                g.setColour (laneCol[l]);
                g.drawText (names[l], 8, laneTop (l), kLabelW - 10, kLaneH[l], Justification::centredLeft);
            }

            for (int i = 0; i < psygate::kMaxSteps; ++i)
            {
                const float x = (float) kLabelW + (float) i * cw;
                const bool active = i < n, beatGroup = ((i / perBeat) % 2) == 0, head = (i == play) && active;
                const auto s = proc.getStep (i);

                if (i % perBeat == 0 && active)          // beat numbers
                {
                    g.setColour (theme::dim);
                    g.setFont (fnt (10.0f, true));
                    g.drawText (String ((i / perBeat) % 4 + 1), (int) x, 2, (int) cw, 12, Justification::centred);
                }

                for (int l = 0; l < kLanes; ++l)
                {
                    const auto cell = Rectangle<float> (x, (float) laneTop (l), cw, (float) kLaneH[l]).reduced (1.5f, 1.0f).toNearestInt();
                    Colour bg = beatGroup ? theme::panel2 : theme::panel2.brighter (0.10f);
                    if (! active) bg = theme::bg.brighter (0.03f);
                    g.setColour (bg);
                    g.fillRect (cell);

                    const float alpha = active ? 1.0f : 0.25f;
                    if (l == 0 && s.level > 0)
                    {
                        const int h = (int) std::lround ((float) cell.getHeight() * (float) s.level * 0.01f);
                        g.setColour (theme::pink.withAlpha (alpha));
                        g.fillRect (cell.getX(), cell.getBottom() - h, cell.getWidth(), h);
                        g.setColour (theme::pinkLight.withAlpha (alpha));
                        g.fillRect (cell.getX(), cell.getBottom() - h, cell.getWidth(), jmin (3, h));
                    }
                    else if (l == 1)
                    {
                        const int pip = cell.getHeight() / 4;
                        for (int r = 0; r < 4; ++r)
                        {
                            const bool lit = s.ratchet > r && s.level > 0;
                            g.setColour (lit ? theme::orange.withAlpha (alpha) : theme::dim.withAlpha (0.12f));
                            g.fillRect (cell.getX() + 2, cell.getBottom() - (r + 1) * pip + 1, cell.getWidth() - 4, pip - 2);
                        }
                    }
                    else if (l == 2 && s.level > 0)
                    {
                        const int h = (int) std::lround ((float) cell.getHeight() * (float) s.prob * 0.01f);
                        g.setColour (theme::green.withAlpha (alpha));
                        g.fillRect (cell.getX(), cell.getBottom() - h, cell.getWidth(), h);
                    }
                    else if (l == 3 && s.tie)
                    {
                        g.setColour (theme::cyan.withAlpha (alpha));
                        g.fillRect (cell.getX() - 2, cell.getY() + 4, cell.getWidth() + 4, cell.getHeight() - 8);
                    }

                    if (head)
                    {
                        g.setColour (Colours::white.withAlpha (0.20f));
                        g.fillRect (cell);
                        g.setColour (Colours::white.withAlpha (0.9f));
                        g.drawRect (cell, 2);
                    }
                }
            }
        }

        void mouseDown (const MouseEvent& e) override
        {
            dragLane = laneAt (e.y);
            first = true;
            if (dragLane < 0) return;
            apply (e);
            first = false;
        }
        void mouseDrag (const MouseEvent& e) override { if (dragLane >= 0) apply (e); }
        void mouseUp (const MouseEvent&) override { dragLane = -1; }

    private:
        static constexpr int kLanes = 4, kLabelW = 70, kTop = 16;
        static constexpr int kLaneH[kLanes] = { 120, 46, 42, 22 };
        int laneTop (int l) const { int y = kTop; for (int i = 0; i < l; ++i) y += kLaneH[i] + 6; return y; }
        float cellW() const { return (float) (getWidth() - kLabelW - 10) / (float) psygate::kMaxSteps; }
        int laneAt (int y) const
        {
            for (int l = 0; l < kLanes; ++l) if (y >= laneTop (l) - 3 && y < laneTop (l) + kLaneH[l] + 3) return l;
            return -1;
        }
        void apply (const MouseEvent& e)
        {
            const int i = jlimit (0, psygate::kMaxSteps - 1, (int) std::floor ((float) (e.x - kLabelW) / cellW()));
            auto s = proc.getStep (i);
            const float t = jlimit (0.0f, 1.0f, 1.0f - (float) (e.y - laneTop (dragLane)) / (float) kLaneH[dragLane]);
            switch (dragLane)
            {
                case 0:
                {
                    int v = (int) std::lround (t * 20.0f) * 5;
                    if (e.mods.isRightButtonDown() || v < 5) v = 0;
                    s.level = (uint8_t) v;
                    break;
                }
                case 1: s.ratchet = (uint8_t) jlimit (1, 4, 1 + (int) std::floor (t * 3.999f)); break;
                case 2: s.prob = (uint8_t) ((int) std::lround (t * 10.0f) * 10); break;
                case 3:
                    if (first) paintTie = ! s.tie;
                    s.tie = e.mods.isRightButtonDown() ? false : paintTie;
                    break;
                default: break;
            }
            proc.setStep (i, s);
        }
        void timerCallback() override { repaint(); }

        PsyGateProcessor& proc;
        int dragLane = -1;
        bool first = true, paintTie = true;
    };

    // pattern tools + live gate meter
    class PatternBar : public Component, private Timer
    {
    public:
        explicit PatternBar (PsyGateProcessor& p)
            : proc (p),
              randomize ("RANDOMIZE", theme::pink, [&p] { p.randomizePattern(); }),
              clear ("CLEAR", theme::red, [&p] { p.clearPattern(); }),
              allOn ("ALL ON", theme::green, [&p] { p.allOn(); }),
              rotL ("< ROTATE", theme::cyan, [&p] { p.rotatePattern (-1); }),
              rotR ("ROTATE >", theme::cyan, [&p] { p.rotatePattern (1); })
        {
            preset.addItem ("LOAD A PATTERN...", 1);
            const auto names = PsyGateProcessor::patternNames();
            for (int i = 0; i < names.size(); ++i) preset.addItem (names[i], i + 2);
            preset.setSelectedId (1, dontSendNotification);
            preset.onChange = [this]
            {
                const int id = preset.getSelectedId();
                if (id >= 2) proc.loadPattern (id - 2);
                preset.setSelectedId (1, dontSendNotification);
            };
            for (auto* c : std::initializer_list<Component*> { &preset, &randomize, &clear, &allOn, &rotL, &rotR })
                addAndMakeVisible (c);
            startTimerHz (30);
        }
        void paint (Graphics& g) override
        {
            pixelBox (g, getLocalBounds(), theme::panel, theme::line);
            const auto m = meterArea();
            g.setColour (theme::dim);
            g.setFont (fnt (10.0f, true));
            g.drawText ("GATE", m.getX() - 38, m.getY(), 36, m.getHeight(), Justification::centredRight);
            const float v = jlimit (0.0f, 1.0f, proc.uiGate.load());
            const int blocks = 18, lit = (int) std::lround (v * (float) blocks);
            const int bw = m.getWidth() / blocks;
            for (int b = 0; b < blocks; ++b)
            {
                g.setColour (b < lit ? theme::rainbow (1.0f - (float) b / (float) blocks) : theme::panel2);
                g.fillRect (m.getX() + b * bw, m.getY(), bw - 2, m.getHeight());
            }
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (8, 5);
            r.removeFromRight (meterArea().getWidth() + 50);
            preset.setBounds (r.removeFromLeft (230).reduced (0, 3));
            const int w = r.getWidth() / 5;
            for (auto* c : std::initializer_list<Component*> { &randomize, &clear, &allOn, &rotL, &rotR })
                c->setBounds (r.removeFromLeft (w));
        }
    private:
        Rectangle<int> meterArea() const { return Rectangle<int> (getWidth() - 210, 14, 190, getHeight() - 28); }
        void timerCallback() override { repaint (meterArea().expanded (40, 0)); }

        PsyGateProcessor& proc;
        ComboBox preset;
        ActionButton randomize, clear, allOn, rotL, rotR;
    };

    class Panel : public Component
    {
    public:
        Panel (const String& t, Colour c, std::vector<Component*> its) : title (t), col (c), items (std::move (its))
        {
            for (auto* i : items) addAndMakeVisible (i);
        }
        void paint (Graphics& g) override { drawGroup (g, getLocalBounds(), title, col); }
        void resized() override { layoutRow (getLocalBounds().reduced (8, 4).withTrimmedTop (18), items); }
    private:
        String title; Colour col; std::vector<Component*> items;
    };
}

// =====================================================================================
PsyGateEditor::PsyGateEditor (PsyGateProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);
    auto& s = p.apvts;
    auto add = [this] (Component* c) { parts.add (c); return c; };

    patternBar = add (new PatternBar (p));
    grid = add (new StepGrid (p));

    panels[0] = add (new Panel ("GATE", theme::pink,
    {
        add (new Choice (s, "rate", "RATE")), add (new Knob (s, "steps", "STEPS")), add (new Choice (s, "dir", "DIRECTION")),
        add (new Knob (s, "swing", "SWING %")), add (new Knob (s, "length", "LENGTH %")), add (new Knob (s, "depth", "DEPTH %")),
        add (new Knob (s, "atk", "ATTACK ms")), add (new Knob (s, "rel", "RELEASE ms")), add (new Knob (s, "smooth", "SMOOTH %")),
        add (new Knob (s, "accent", "ACCENT %"))
    }));
    panels[1] = add (new Panel ("RANDOM  (always on the grid, repeatable with the seed)", theme::yellow,
    {
        add (new Knob (s, "seed", "SEED")), add (new ActionButton ("REROLL", theme::yellow, [&p] { p.rerollSeed(); })),
        add (new Choice (s, "loop", "REPEAT EVERY")),
        add (new Knob (s, "drop", "DROP %")), add (new Knob (s, "add", "ADD %")), add (new Knob (s, "lrand", "LEVEL RAND %")),
        add (new Knob (s, "rchance", "RATCHET %")), add (new Choice (s, "rmax", "RATCHET MAX")), add (new Knob (s, "rdecay", "R. DECAY %")),
        add (new Toggle (s, "protect", "BEATS", "PROTECT", theme::green)), add (new Choice (s, "fill", "FILL"))
    }));
    panels[2] = add (new Panel ("REPEAT  /  TONE  /  OUTPUT", theme::cyan,
    {
        add (new MiniMomentary (s, "repeat", "REPEAT (HOLD)", theme::pink)), add (new Choice (s, "rrate", "REPEAT RATE")),
        add (new Knob (s, "cutoff", "CUTOFF Hz")), add (new Knob (s, "res", "RESO %")), add (new Knob (s, "envamt", "GATE > CUTOFF %")),
        add (new Knob (s, "inDb", "INPUT dB")), add (new Knob (s, "outDb", "OUTPUT dB")), add (new Knob (s, "mix", "DRY / WET %")),
        add (new Toggle (s, "on", "GATE", "ON / OFF", theme::green))
    }));

    for (auto* c : std::initializer_list<Component*> { patternBar, grid, panels[0], panels[1], panels[2] })
        addAndMakeVisible (c);
    setSize (1100, 850);
}

PsyGateEditor::~PsyGateEditor() { setLookAndFeel (nullptr); }

void PsyGateEditor::paint (Graphics& g)
{
    if (background.isNull() || background.getWidth() != getWidth() || background.getHeight() != getHeight())
        background = makeSunburst (getWidth(), getHeight());
    g.drawImageAt (background, 0, 0);

    drawLogo (g, 24, 16, 5);
    const String tag = "TEMPO-SYNCED TRANCE GATE FOR PSYTRANCE FM LEADS   v0.1";
    g.setColour (Colour (0xff15152e));
    g.setFont (fnt (11.5f, true));
    g.drawText (tag, 25, 63, 560, 18, Justification::centredLeft);
    g.setColour (Colours::white);
    g.drawText (tag, 24, 62, 560, 18, Justification::centredLeft);

    drawPixelPlanet (g, getWidth() - 150, 36, 7, 4, theme::pinkLight, theme::cyan);
    drawPixelPlanet (g, getWidth() - 232, 22, 3, 4, theme::purple.brighter (0.4f), theme::yellow);
    drawBitmap (g, 640, 14, 5, { ".....KKKKKK.....", "....KbbbbbbK....", "..KKKKKKKKKKKK..", ".KRKYKGKCKPKRKYK", "KKKKKKKKKKKKKKKK" });
    g.setColour (theme::green.withAlpha (0.8f));
    g.fillRect (640 + 40, 14 + 25, 6, 18);
    drawBitmap (g, 430, 10, 4, { "....LLLL........", "..LLWWWWLL.LLL..", ".LWWWWWWWLLWWWL.", "LWWWWWWWWWWWWWWL", "LWWWWWWWWWWWWWWL", ".LLLLLLLLLLLLLL." });

    const bool playing = proc.uiPlaying.load();
    const auto pill = Rectangle<int> (getWidth() - 220, 78, 200, 22);
    pixelBox (g, pill, theme::panel, theme::bg, 2);
    g.setColour (playing ? theme::green : theme::dim);
    g.setFont (fnt (11.5f, true));
    g.drawText (playing ? "SYNCED TO HOST" : "FREE RUN (STOPPED)", pill, Justification::centred);

    drawBitmap (g, 14, getHeight() - 20, 2, { ".KK..KK.", "KMMKKMMK", "KMMMMMMK", "KMMMMMMK", ".KMMMMK.", "..KMMK..", "...KK..." });
    drawBitmap (g, getWidth() - 30, getHeight() - 22, 2, { ".KKKKKK.", "KWWWWWWK", "KWKWWKWK", "KWKWWKWK", "KWWWWWWK", ".KWKKWK.", ".KWWWWK.", "..KKKK.." });
}

void PsyGateEditor::resized()
{
    background = Image();
    auto a = getLocalBounds().reduced (14, 0);
    a.removeFromTop (106);
    a.removeFromBottom (22);
    patternBar->setBounds (a.removeFromTop (46));
    a.removeFromTop (6);
    grid->setBounds (a.removeFromTop (272));
    a.removeFromTop (6);
    const int ph = (a.getHeight() - 2 * 6) / 3;
    for (int i = 0; i < 3; ++i)
    {
        panels[i]->setBounds (a.removeFromTop (ph));
        a.removeFromTop (6);
    }
}
