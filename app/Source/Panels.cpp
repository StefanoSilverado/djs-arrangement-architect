#include "Panels.h"

namespace arch::app
{
    // ---- SliderRow ---------------------------------------------------------------------------------
    SliderRow::SliderRow (const juce::String& c, double low, double high, double step, std::function<juce::String (double)> t) : caption (c), text (std::move (t))
    {
        addAndMakeVisible (slider); slider.setRange (low, high, step); slider.setTitle (c); slider.setScrollWheelEnabled (false);      // the wheel scrolls the panel
        slider.onValueChange = [this] { repaint(); if (onChange) onChange (slider.getValue()); };
    }
    void SliderRow::paint (juce::Graphics& g)
    {
        const auto& p = paletteFor (*this); const auto r = getLocalBounds().withHeight (16);
        g.setColour (isEnabled() ? p.textSecondary : p.textDisabled); g.setFont (bodyFont (11.5f)); g.drawText (caption, r, juce::Justification::centredLeft, true);
        g.setColour (isEnabled() ? p.textPrimary : p.textDisabled); g.setFont (numericFont (11)); g.drawText (text (slider.getValue()), r, juce::Justification::centredRight, false);
    }

    // ---- Page --------------------------------------------------------------------------------------
    juce::Rectangle<int> Page::panel (juce::Rectangle<int> area, const juce::String& title, const juce::String& detail) { panels.push_back ({ area, title, detail }); return area.reduced (14, 0).withTrimmedTop (title.isEmpty() ? 12 : 38).withTrimmedBottom (12); }
    void Page::paint (juce::Graphics& g)
    {
        const auto& p = paletteFor (*this);
        for (auto& x : panels) { DjsPanel::paintPanel (g, x.area.toFloat(), p); if (x.title.isNotEmpty()) DjsPanel::paintSectionHeader (g, x.area.reduced (14, 0).withTrimmedTop (10).withHeight (DjsPanel::sectionHeaderHeight), p, {}, x.title, x.detail); }
    }

    // ---- GenerationPanel ---------------------------------------------------------------------------
    static juce::String share (double v) { return number (v * 100, 0) + " %"; }
    GenerationPanel::GenerationPanel (Workspace& w) : ws (w),
        minutes ("Length", 0.5, 10, 0.25, [] (double v) { const int s = juce::roundToInt (v * 60); return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2); }), bpm ("Tempo", 60, 200, 0.5, [] (double v) { return number (v, std::abs (v - std::round (v)) > 0.01 ? 2 : 0) + " BPM"; }),
        density ("How full", 0, 1, 0.01, share), variation ("How much it changes", 0, 1, 0.01, share), fidelity ("Faithful to the material", 0, 1, 0.01, share),
        complexity ("Pieces per section", 0, 1, 0.01, share), transforms ("Transformations", 0, 1, 0.01, share), drums ("Drums", 0, 1, 0.01, share), bass ("Bass", 0, 1, 0.01, share), music ("Music", 0, 1, 0.01, share), vocals ("Vocals", 0, 1, 0.01, share)
    {
        body.owner = this; addAndMakeVisible (viewport); viewport.setViewedComponent (&body, false); viewport.setScrollBarsShown (true, false); viewport.setScrollBarThickness (7);
        for (auto* c : std::initializer_list<juce::Component*> { &profile, &shape, &minutes, &bpm, &density, &variation, &fidelity, &advanced, &complexity, &transforms, &drums, &bass, &music, &vocals, &breaks, &buildUps }) body.addAndMakeVisible (c);
        addAndMakeVisible (generate); addAndMakeVisible (again); advanced.setClickingTogglesState (true);
        profile.getSegment (0).setTooltip ("Close to the loop: what enters and leaves, few changes"); profile.getSegment (1).setTooltip ("Grows and develops: filters, fills, echoes"); profile.getSegment (2).setTooltip ("Takes liberties: new patterns, reordered sounds");
        shape.setTitle ("Shape"); shape.setTooltip ("The plan the sections follow: one of these, or a song you opened"); generate.setTooltip ("A new version. The ones you have stay"); again.setTooltip ("New clips in this version, with the settings above. Locked sections and clips changed by hand stay");
        profile.onChange = [this] (int) { change ([this] (Settings& s) { s.profile = profile.getSelectedIndex(); }); }; breaks.onChange = [this] (int) { change ([this] (Settings& s) { s.breaks = breaks.getSelectedIndex(); }); };
        shape.onChange = [this]
        {
            const int id = shape.getSelectedId(); if (id >= 1 && id <= 3) return change ([id] (Settings& s) { s.shape = id - 1; });
            if (id >= 100) return ws.chooseReference (id - 100, true); refresh(); if (id == 10 && onAddReference) onAddReference();
        }; buildUps.onClick = [this] { change ([this] (Settings& s) { s.buildUps = buildUps.getToggleState(); }); };
        minutes.onChange = [this] (double v) { change ([v] (Settings& s) { s.minutes = v; }); };
        bpm.slider.onDragEnd = [this] { ws.setArrangementTempo (bpm.slider.getValue()); }; bpm.slider.setTooltip ("Of the arrangement. The sounds are stretched, their pitch does not change");
        for (auto [row, member] : std::initializer_list<std::pair<SliderRow*, float Settings::*>> { { &density, &Settings::density }, { &variation, &Settings::variation }, { &fidelity, &Settings::fidelity }, { &complexity, &Settings::complexity }, { &transforms, &Settings::transforms }, { &drums, &Settings::drums }, { &bass, &Settings::bass }, { &music, &Settings::music }, { &vocals, &Settings::vocals } })
        {
            const auto m = member; row->onChange = [this, m] (double v) { change ([m, v] (Settings& s) { s.*m = (float) v; }); };
            const Settings standard; row->slider.setDoubleClickReturnValue (true, standard.*m);
        }
        density.slider.setTooltip ("How many tracks play together"); variation.slider.setTooltip ("How often something is different from what came before"); fidelity.slider.setTooltip ("High: your loops almost as they are");
        advanced.onClick = [this] { resized(); }; generate.onClick = [this] { ws.generateVersion(); }; again.onClick = [this] { ws.regenerate ({}); };
        ws.add (this); refresh();
    }
    void GenerationPanel::change (std::function<void (Settings&)> fn) { auto s = ws.project->settings; fn (s); ws.setSettings (s); }
    void GenerationPanel::refresh()
    {
        const auto& s = ws.project->settings; profile.setSelectedIndex (s.profile, juce::dontSendNotification); breaks.setSelectedIndex (s.breaks, juce::dontSendNotification); buildUps.setToggleState (s.buildUps, juce::dontSendNotification);
        minutes.set (s.minutes); bpm.set (ws.project->bpm); density.set (s.density); variation.set (s.variation); fidelity.set (s.fidelity); complexity.set (s.complexity); transforms.set (s.transforms); drums.set (s.drums); bass.set (s.bass); music.set (s.music); vocals.set (s.vocals);
        again.setEnabled (ws.arrangement() != nullptr);
        // the shapes, then the songs opened: one click to try another
        juce::StringArray songs; for (auto& r : ws.project->references) songs.add (r->name);
        if (songs != shownSongs || shape.getNumItems() == 0) { shownSongs = songs; shape.clear (juce::dontSendNotification); shape.addItemList ({ "Club track", "Song", "Short edit" }, 1); shape.addSectionHeading ("Like a song you opened"); for (int i = 0; i < songs.size(); ++i) shape.addItem (songs[i], 100 + i); shape.addItem (songs.isEmpty() ? "Open a song..." : "Open another song...", 10); }
        shape.setSelectedId (s.shape == 3 ? 100 + ws.project->referenceIndex() : s.shape + 1, juce::dontSendNotification);
    }
    void GenerationPanel::resized()
    {
        auto area = getLocalBounds().reduced (14, 0).withTrimmedTop (38).withTrimmedBottom (12); auto foot = area.removeFromBottom (74); generate.setBounds (foot.removeFromBottom (74).removeFromTop (40).withTrimmedTop (4)); again.setBounds (foot.withTop (foot.getY()).withTrimmedTop (0).withY (generate.getBottom() + 6).withHeight (28));
        viewport.setBounds (area.withTrimmedRight (-10)); const int w = area.getWidth() - 4; int y = 0; captions.clear();
        const auto put = [&] (juce::Component& c, int h, int gap) { c.setVisible (true); c.setBounds (0, y, w, h); y += h + gap; }; const auto caption = [&] (const juce::String& t) { captions.push_back ({ { 0, y, w, 16 }, t }); y += 18; };
        caption ("CHARACTER"); put (profile, 28, 10); caption ("SHAPE"); put (shape, 28, 10); for (auto* r : { &minutes, &bpm, &density, &variation, &fidelity }) put (*r, SliderRow::height, 4); y += 6; put (advanced, 24, 8);
        const bool more = advanced.getToggleState(); for (auto* r : { &complexity, &transforms, &drums, &bass, &music, &vocals }) { if (more) put (*r, SliderRow::height, 4); else r->setVisible (false); }
        breaks.setVisible (more); buildUps.setVisible (more); if (more) { caption ("BREAKDOWNS"); put (breaks, 28, 8); put (buildUps, 24, 4); }
        body.setSize (w, y); body.repaint();
    }
    void GenerationPanel::paintBody (juce::Graphics& g) { g.setColour (paletteFor (*this).textMuted); g.setFont (captionFont (9)); for (auto& [r, t] : captions) g.drawText (t, r, juce::Justification::centredLeft, false); }
    void GenerationPanel::paint (juce::Graphics& g) { const auto& p = paletteFor (*this); DjsPanel::paintPanel (g, getLocalBounds().toFloat(), p); DjsPanel::paintSectionHeader (g, getLocalBounds().reduced (14, 0).withTrimmedTop (10).withHeight (DjsPanel::sectionHeaderHeight), p, {}, "Loop to arrangement"); }

    // ---- Inspector ---------------------------------------------------------------------------------
    Inspector::Inspector (Workspace& w) : ws (w) { body.owner = this; addAndMakeVisible (viewport); viewport.setViewedComponent (&body, false); viewport.setScrollBarsShown (true, false); viewport.setScrollBarThickness (7); ws.add (this); refresh(); }
    void Inspector::resized() { viewport.setBounds (getLocalBounds().reduced (14, 0).withTrimmedRight (-10).withTrimmedTop (38).withTrimmedBottom (8)); signature = {}; refresh(); }
    void Inspector::paint (juce::Graphics& g) { const auto& p = paletteFor (*this); DjsPanel::paintPanel (g, getLocalBounds().toFloat(), p); DjsPanel::paintSectionHeader (g, getLocalBounds().reduced (14, 0).withTrimmedTop (10).withHeight (DjsPanel::sectionHeaderHeight), p, {}, ws.selectedClip() != nullptr ? "Clip" : ws.selection.size() > 1 ? juce::String ((int) ws.selection.size()) + " clips" : ws.section() != nullptr ? "Section" : "Arrangement"); }
    void Inspector::paintBody (juce::Graphics& g)
    {
        const auto& p = paletteFor (*this);
        for (auto& t : texts)
        {
            if (t.kind == 4) { g.setColour (p.textSecondary); g.setFont (bodyFont (11.5f)); g.drawText (t.text, t.area.withWidth (104), juce::Justification::centredLeft, false); const auto r = t.area.withTrimmedLeft (108).withTrimmedRight (36).toFloat().withSizeKeepingCentre ((float) t.area.getWidth() - 144, 4); g.setColour (p.meterInactive); g.fillRoundedRectangle (r, 2); g.setColour (p.accentPrimary); g.fillRoundedRectangle (r.withWidth (r.getWidth() * juce::jlimit (0.0f, 1.0f, t.value)), 2); g.setColour (p.textPrimary); g.setFont (numericFont (10.5f)); g.drawText (number (t.value * 100, 0), t.area, juce::Justification::centredRight, false); continue; }
            paintText (&g, t.text, t.kind == 1 ? boldFont (14) : t.kind == 2 ? captionFont (9) : bodyFont (t.kind == 3 ? 11.5f : 12.0f), t.kind == 1 ? p.textPrimary : t.kind == 0 ? p.textSecondary : p.textMuted, t.area.getX(), t.area.getY(), t.area.getWidth());
        }
    }
    void Inspector::say (const juce::String& t, int kind) { const int w = body.getWidth(); const int h = kind == 4 ? 20 : paintText (nullptr, t, kind == 1 ? boldFont (14) : kind == 2 ? captionFont (9) : bodyFont (kind == 3 ? 11.5f : 12.0f), {}, 0, 0, w); texts.push_back ({ { 0, y, w, h }, t, kind, 0 }); y += h + (kind == 2 ? 5 : 4); }
    void Inspector::add (juce::Component* c, int h) { items.add (c); body.addAndMakeVisible (c); c->setBounds (0, y, body.getWidth(), h); y += h + 4; }
    void Inspector::row (std::vector<juce::Component*> list, int h) { int x = 0; const int n = (int) list.size(), w = (body.getWidth() - 6 * (n - 1)) / n; for (auto* c : list) { items.add (c); body.addAndMakeVisible (c); c->setBounds (x, y, w, h); x += w + 6; } y += h + 6; }
    DjsButton* Inspector::button (const juce::String& t, std::function<void()> fn, DjsButton::Variant v) { auto* b = new DjsButton (t, v); b->onClick = [fn] { juce::MessageManager::callAsync (fn); }; return b; }      // later: the button may be thrown away by what it does
    SliderRow* Inspector::slider (const juce::String& c, double lo, double hi, double step, std::function<juce::String (double)> text, std::function<double()> get, std::function<void (double)> set, bool log)
    {
        auto* r = new SliderRow (c, lo, hi, step, text); if (log && lo > 0) r->slider.setSkewFactorFromMidPoint (std::sqrt (lo * hi)); r->set (get()); r->onChange = set; updates.push_back ([r, get] { r->set (get()); }); add (r, SliderRow::height); return r;
    }
    void Inspector::refresh()
    {
        juce::String s; s << ws.selectedSection << "/" << viewport.getWidth();
        if (auto* c = ws.selectedClip()) { s << c->id << c->name << (int) c->muted << c->purpose << c->source; for (auto& t : c->chain) s << (int) t.op << (int) t.enabled; s << c->start << c->length; }
        else if (auto* x = ws.section()) s << (int) x->locked << (int) x->type << x->name << x->startBar << x->bars; else { s << (int) ws.selection.size(); if (auto* a = ws.arrangement()) s << a->id << a->name << (int) a->clips.size() << a->quality.total() << a->bars() << ws.project->bpm; s << (int) (ws.mix() != nullptr) << (int) ws.mixing(); }
        if (s == signature) { for (auto& u : updates) u(); return; }
        const bool same = s.upToFirstOccurrenceOf ("/", false, false) == signature.upToFirstOccurrenceOf ("/", false, false); signature = s; const auto at = viewport.getViewPosition(); build(); if (same) viewport.setViewPosition (at); else viewport.setViewPosition (0, 0);
    }
    void Inspector::build()
    {
        items.clear(); texts.clear(); updates.clear(); y = 0; body.setSize (juce::jmax (60, viewport.getWidth() - 12), 10);
        auto& proj = *ws.project; const int bpb = proj.beatsPerBar; auto* a = ws.arrangement();
        const auto beats = [] (double v) { return v < 0.05 ? juce::String ("Off") : number (v, v < 4 ? 1 : 0) + (std::abs (v - 1) < 0.05 ? " beat" : " beats"); }; const auto db = [] (double v) { return (v > 0.05 ? "+" : "") + number (v) + " dB"; };
        if (const auto* c = ws.selectedClip())
        {
            const auto id = c->id; const auto clip = [this, id] () -> const Clip* { return ws.arrangement() != nullptr ? ws.arrangement()->clip (id) : nullptr; };
            say (c->name, 1); const auto* src = proj.source (c->source);
            say ("From " + (src != nullptr ? src->name : juce::String ("a missing file")) + ", " + barText (c->sourceStart, bpb) + " to " + barText (c->sourceStart + c->sourceLength, bpb) + (src != nullptr && src->origin == "capture" ? " (recorded from the DAW)" : src != nullptr && src->origin.startsWith ("split") ? " (" + src->origin + ")" : juce::String()), 0);
            say ("Plays from " + barText (c->start, bpb) + " to " + barText (c->end(), bpb) + (a->sectionAt (c->start / bpb) != nullptr ? ", " + a->sectionAt (c->start / bpb)->title() : juce::String()), 0);
            if (c->purpose.isNotEmpty()) say (c->purpose, 3); gap (4);
            row ({ button ("DUPLICATE", [this, id] { ws.duplicateClips ({ id }); }), button ("SPLIT", [this, id] { const double b = ws.beat(); if (auto* k = ws.arrangement()->clip (id); k != nullptr && b > k->start + 0.24 && b < k->end() - 0.24) ws.splitClip (id, b); else ws.tell ("Put the playhead on the clip, where it has to be split"); }) }, 26);
            row ({ button ("VARIANT", [this, id] { ws.replaceWithVariant (id); }), button (c->muted ? "UNMUTE" : "MUTE", [this, id, on = ! c->muted] { ws.editClip (id, on ? "Mute" : "Unmute", [on] (Clip& k) { k.muted = on; }); }), button ("DELETE", [this, id] { ws.deleteClips ({ id }); }) }, 26); gap (6);
            slider ("Level", -36, 6, 0.5, db, [clip] { return clip() != nullptr ? (double) clip()->gainDb : 0.0; }, [this, id] (double v) { ws.editClip (id, "Clip level", [v] (Clip& k) { k.gainDb = (float) v; }, "level" + id); })->slider.setDoubleClickReturnValue (true, 0);
            slider ("Fade in", 0, c->length, 0.25, beats, [clip] { return clip() != nullptr ? clip()->fadeIn : 0.0; }, [this, id] (double v) { ws.editClip (id, "Fade in", [v] (Clip& k) { k.fadeIn = v; }, "fi" + id); });
            slider ("Fade out", 0, c->length, 0.25, beats, [clip] { return clip() != nullptr ? clip()->fadeOut : 0.0; }, [this, id] (double v) { ws.editClip (id, "Fade out", [v] (Clip& k) { k.fadeOut = v; }, "fo" + id); }); gap (8);
            say ("TRANSFORMATIONS", 2);
            for (int i = 0; i < (int) c->chain.size(); ++i)
            {
                const auto& t = c->chain[(size_t) i]; const int w = body.getWidth();
                auto* on = new DjsToggle (opName (t.op)); on->setToggleState (t.enabled, juce::dontSendNotification); on->onClick = [this, id, i, on] { const bool v = on->getToggleState(); juce::MessageManager::callAsync ([this, id, i, v] { ws.editClip (id, "Transformation", [i, v] (Clip& k) { if (i < (int) k.chain.size()) k.chain[(size_t) i].enabled = v; }); }); }; on->setTooltip (t.text());
                auto* x = button ("X", [this, id, i] { ws.editClip (id, "Remove a transformation", [i] (Clip& k) { if (i < (int) k.chain.size()) k.chain.erase (k.chain.begin() + i); }); }, DjsButton::Variant::Ghost); x->setTooltip ("Remove");
                items.add (on); items.add (x); body.addAndMakeVisible (on); body.addAndMakeVisible (x); on->setBounds (0, y, w - 32, 24); x->setBounds (w - 28, y, 28, 24); y += 28;
                if (! t.enabled) continue;
                for (auto& o : opParameters (t.op)) if (juce::String (o.id) != "seed" && juce::String (o.id) != "mask")
                {
                    const juce::String pid (o.id), unit (o.unit); const bool hz = unit == "Hz"; const double step = hz ? 1 : o.high - o.low <= 4 ? 0.0625 : unit == "st" ? 1 : 0.5;
                    slider (o.name, o.low, o.high, step, [unit, hz] (double v) { return hz ? DjsFormat::hz (v) : unit == "%" ? number (v, 0) + " %" : unit == "dB" ? (v > 0.05 ? "+" : "") + number (v) + " dB" : number (v, std::abs (v - std::round (v)) > 0.01 ? 2 : 0) + (unit.isNotEmpty() ? " " + unit : juce::String()); },
                        [clip, i, pid] { const auto* k = clip(); return k != nullptr && i < (int) k->chain.size() ? (double) k->chain[(size_t) i].get (pid.toRawUTF8()) : 0.0; }, [this, id, i, pid] (double v) { ws.editClip (id, "Transformation", [i, pid, v] (Clip& k) { if (i < (int) k.chain.size()) k.chain[(size_t) i].values[pid] = (float) v; }, "op" + id + juce::String (i) + pid); }, hz);
                }
                if (t.op == Op::rearrange) { auto* b = button ("ANOTHER PATTERN", [this, id, i] { ws.editClip (id, "Pattern", [i] (Clip& k) { if (i < (int) k.chain.size()) k.chain[(size_t) i].values["seed"] = (float) (1 + juce::Random::getSystemRandom().nextInt (98)); }); }); add (b, 24); }
                if (t.op == Op::beatMute) say (t.text(), 3);
            }
            auto* more = new DjsSelector(); more->setTextWhenNothingSelected ("Add a transformation..."); more->setTitle ("Add a transformation"); for (int i = 0; i < numOps; ++i) more->addItem (opName ((Op) i), i + 1); more->onChange = [this, id, more] { const int k = more->getSelectedId() - 1; if (k < 0) return; juce::MessageManager::callAsync ([this, id, k] { ws.editClip (id, "Add a transformation", [k] (Clip& q) { auto t = Transform::make ((Op) k); const bool first = t.op == Op::reverse || t.op == Op::pitch || t.op == Op::stretch || t.op == Op::resample || t.op == Op::rearrange; q.chain.insert (first ? q.chain.begin() : q.chain.end(), t); if (t.op == Op::delay || t.op == Op::reverb) q.tail = juce::jmax (q.tail, 4.0); }); }); }; add (more, 26); gap (8);
            say ("IN YOUR DAW", 2); const auto guide = makeGuide (proj, *a); for (auto& e : guide.entries) if (e.clip == id) { int n = 0; for (auto& l : e.lines) say (juce::String (++n) + ". " + l.text + (l.ease == Ease::manual ? "  [by hand]" : juce::String()), 0); }
        }
        else if (ws.selection.size() > 1) { const auto ids = ws.selection; row ({ button ("DUPLICATE", [this, ids] { ws.duplicateClips (ids); }), button ("DELETE", [this, ids] { ws.deleteClips (ids); }) }, 26); say ("Drag one to move them all. Alt-drag copies them.", 3); }
        else if (const auto* s = ws.section())
        {
            const auto id = s->id; say (s->title(), 1); say ("Bars " + juce::String (s->startBar + 1) + " - " + juce::String (s->endBar()) + ", energy planned " + number (s->energy * 100, 0) + " %"); gap (4);
            auto* type = new DjsSelector(); for (int i = 0; i < numSectionTypes; ++i) type->addItem (sectionName ((SectionType) i), i + 1); type->setSelectedId ((int) s->type + 1, juce::dontSendNotification); type->setTitle ("Type"); type->onChange = [this, id, type] { const int k = type->getSelectedId() - 1; juce::MessageManager::callAsync ([this, id, k] { ws.editSection (id, "Type of section", [k] (Section& q) { q.type = (SectionType) k; q.energy = usualEnergy (q.type); q.name = {}; }); ws.tell ("Press Generate again to hear it as what it is now"); }); }; add (type, 26);
            row ({ button (s->locked ? "UNLOCK" : "LOCK", [this, id, on = ! s->locked] { ws.editSection (id, on ? "Lock" : "Unlock", [on] (Section& q) { q.locked = on; }); }), button ("RENAME", [this, id] { if (auto* q = ws.section()) askName (*getTopLevelComponent(), "Name of the section", q->title(), [this, id] (juce::String n) { ws.editSection (id, "Rename", [n] (Section& z) { z.name = n; }); }); }) }, 26);
            auto* again = button ("GENERATE AGAIN", [this, id] { ws.regenerate ({ id, {} }); }, DjsButton::Variant::Primary); again->setEnabled (! s->locked); add (again, 30); row ({ button ("DUPLICATE", [this, id] { ws.duplicateSection (id); }), button ("REMOVE", [this, id] { ws.removeSection (id); }) }, 26); gap (4);
            say (s->locked ? "Locked: generating again leaves it as it is." : "Lock it to keep it as it is when you generate again.", 3); gap (6); say ("WHO PLAYS", 2);
            juce::StringArray names; for (auto& lane : proj.laneOrder (*a)) for (auto& c2 : a->clips) if (c2.lane == lane && c2.start < s->endBar() * bpb && c2.end() > s->startBar * bpb) { names.add (proj.laneName (lane)); break; } say (names.joinIntoString (", "));
        }
        else if (a != nullptr)
        {
            say (a->name, 1); const double sec = a->beats (bpb) * 60 / proj.bpm; say (juce::String (a->bars()) + " bars, " + DjsAnalysisStyle::timeText (sec) + ", " + juce::String ((int) a->clips.size()) + " clips"); juce::String what = number (proj.bpm, std::abs (proj.bpm - std::round (proj.bpm)) > 0.01 ? 2 : 0) + " BPM"; if (proj.key.isNotEmpty()) what << ", " << proj.key; say (what); if (a->reference.isNotEmpty()) say ("Like " + a->reference); gap (8);
            say ("WHAT THE ENGINE CHECKED", 2); const auto& q = a->quality; for (auto [n, v] : std::initializer_list<std::pair<const char*, float>> { { "Follows the plan", q.energyFit }, { "Rises and falls", q.development }, { "Not repetitive", q.variety }, { "Like the loop", q.identity }, { "In key", q.harmony }, { "Transitions", q.transitions }, { "On the beat", q.rhythm } }) { say (n, 4); texts.back().value = v; } say ("Rules, not taste: your ears decide.", 3); gap (8);
            say ("HOW TO WORK HERE", 2); say ("Click a clip or a section to change it. Drag a clip to move it, its edges to make it longer. Wheel: zoom. Drag on the bars: loop. Right click: more. Double-click an empty place: a new clip.", 3);
        }
        else say ("Press Generate to write the first version.", 0);
        body.setSize (body.getWidth(), y + 8); body.repaint(); repaint();
    }

    // ---- TransportBar ------------------------------------------------------------------------------
    TransportBar::TransportBar (Workspace& w) : ws (w)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &start, &play, &stop, &loop, &ab, &volume }) addAndMakeVisible (c);
        volume.setRange (0, 1, 0.01); volume.setValue (ws.preferences().getDoubleValue ("volume", 1), juce::dontSendNotification); volume.setTitle ("Listening volume"); volume.setTooltip ("Listening volume. The export is not affected"); volume.setDoubleClickReturnValue (true, 1); volume.onValueChange = [this] { ws.player.setVolume ((float) volume.getValue()); ws.preferences().setValue ("volume", volume.getValue()); }; ws.player.setVolume ((float) volume.getValue());
        start.onClick = [this] { ws.seekBeat (0); }; play.onClick = [this] { ws.togglePlay(); }; stop.onClick = [this] { ws.stop(); }; loop.onClick = [this] { ws.setLoop (! ws.loop); }; ab.onChange = [this] (int) { ws.hear (ab.getSelectedIndex()); };
        start.setTooltip ("To the beginning"); play.setTooltip ("Space"); loop.setTooltip ("Loop  (L)"); ab.getSegment (0).setTooltip ("This version"); ab.getSegment (1).setTooltip ("The version it is compared with"); ws.add (this); refresh();
    }
    void TransportBar::resized()
    {
        auto area = getLocalBounds().reduced (16, 9); start.setBounds (area.removeFromLeft (38)); area.removeFromLeft (6); play.setBounds (area.removeFromLeft (84)); area.removeFromLeft (6); stop.setBounds (area.removeFromLeft (60)); area.removeFromLeft (6); loop.setBounds (area.removeFromLeft (64)); area.removeFromLeft (16);
        timeArea = area.removeFromLeft (238); meterArea = area.removeFromRight (110); area.removeFromRight (14); volume.setBounds (area.removeFromRight (110)); area.removeFromRight (46); if (ab.isVisible()) { ab.setBounds (area.removeFromRight (90)); area.removeFromRight (14); } messageArea = area;
    }
    void TransportBar::refresh() { const bool can = ws.mix() != nullptr; for (auto* b : { &start, &play, &stop }) b->setEnabled (can || ws.auditioned().isNotEmpty()); loop.setToggleState (ws.loop, juce::dontSendNotification); const bool two = ws.player.mix (1) != nullptr; ab.setVisible (two); ab.setSelectedIndex (ws.heard() == 1 ? 1 : 0, juce::dontSendNotification); resized(); repaint(); }
    void TransportBar::playheadMoved()
    {
        play.setButtonText (ws.player.isPlaying() ? "PAUSE" : "PLAY"); for (int c = 0; c < 2; ++c) level[(size_t) c] = ws.player.isPlaying() ? juce::jmax (ws.player.takePeak (c), level[(size_t) c] * 0.88f) : 0; repaint (timeArea); repaint (meterArea);
    }
    void TransportBar::paint (juce::Graphics& g)
    {
        const auto& p = paletteFor (*this); g.setColour (p.borderSubtle); g.fillRect (0, 0, getWidth(), 1); const bool alone = ws.auditioned().isNotEmpty(); const double b = ws.beat(), sec = b * 60 / ws.project->bpm;
        auto t = timeArea; g.setColour (p.textPrimary); g.setFont (numericFont (20)); g.drawText (alone ? DjsAnalysisStyle::timeText (sec, true) : barText (b, ws.project->beatsPerBar), t.removeFromLeft (84), juce::Justification::centredLeft, false);
        g.setFont (numericFont (11)); g.setColour (p.textMuted); juce::String rest = alone ? "listening to " + (ws.project->source (ws.auditioned()) != nullptr ? ws.project->source (ws.auditioned())->name : juce::String()) : DjsAnalysisStyle::timeText (sec, true) + " / " + DjsAnalysisStyle::timeText (ws.totalBeats() * 60 / ws.project->bpm) + "   " + number (ws.project->bpm, std::abs (ws.project->bpm - std::round (ws.project->bpm)) > 0.01 ? 2 : 0) + " BPM"; g.drawText (rest, t, juce::Justification::centredLeft, true);
        for (int c = 0; c < 2; ++c) { const auto bar = meterArea.toFloat().withSizeKeepingCentre ((float) meterArea.getWidth(), 12).withHeight (4.5f).translated (0, c == 0 ? 0.0f : 7.0f); g.setColour (p.meterInactive); g.fillRoundedRectangle (bar, 1.5f); const auto v = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (level[(size_t) c], -60.0f) + 48.0f) / 48.0f); g.setColour (level[(size_t) c] > 1.0f ? p.meterClipping : level[(size_t) c] > 0.97f ? p.meterWarning : p.meterNormal); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * v), 1.5f); }
        g.setFont (captionFont (8.5f)); g.setColour (p.textMuted); g.drawText ("VOL", volume.getBounds().withX (volume.getX() - 34).withWidth (30), juce::Justification::centredRight, false);
        juce::String text = ws.message; if (text.isEmpty() && ws.mixing() && ws.arrangement() != nullptr) text = "Rendering..."; g.setFont (bodyFont (11.5f)); g.setColour (ws.messageIsError ? p.meterWarning : p.textMuted); g.drawFittedText (text, messageArea, juce::Justification::centredLeft, 2, 1.0f);
    }

    // ---- ProgressOverlay ---------------------------------------------------------------------------
    ProgressOverlay::ProgressOverlay (Workspace& w) : ws (w)
    {
        addAndMakeVisible (cancel); cancel.onClick = [this] { ws.cancelJob(); };
        setVisible (false);
        ws.add (this);
    }
    void ProgressOverlay::statusChanged()
    {
        if (ws.busy() != isVisible()) { shown = 0; setVisible (ws.busy()); if (ws.busy()) toFront (false); }
        if (isVisible()) { const auto v = ws.jobValue(); shown = v < shown ? v : shown + (v - shown) * 0.35f; repaint(); }
    }
    void ProgressOverlay::resized() { cancel.setBounds (juce::Rectangle<int> (110, 28).withCentre (getLocalBounds().getCentre().translated (0, 70))); }
    void ProgressOverlay::paint (juce::Graphics& g)
    {
        const auto& p = paletteFor (*this);
        g.fillAll (p.backgroundPrimary.withAlpha (0.93f));
        const auto c = getLocalBounds().toFloat().getCentre();
        g.setColour (p.textPrimary); g.setFont (boldFont (15));
        g.drawText (ws.jobText(), juce::Rectangle<float> ((float) getWidth() - 80, 24).withCentre (c.translated (0, -40)), juce::Justification::centred, true);
        const int bars = 64; const float w = 420, gap = w / bars;
        for (int i = 0; i < bars; ++i)
        {
            const float x = (float) i / (bars - 1), h = 6 + 20 * std::exp (-std::pow ((x - 0.2f) / 0.14f, 2.0f)) + 13 * std::exp (-std::pow ((x - 0.52f) / 0.2f, 2.0f)) + 3 * std::sin (x * 40);
            g.setColour (x <= shown ? p.accentPrimary : p.meterInactive);
            g.fillRoundedRectangle (c.x - w / 2 + (float) i * gap, c.y + 12 - h / 2, gap - 2.5f, h, 1.5f);
        }
        g.setColour (p.textMuted); g.setFont (numericFont (11));
        g.drawText (number (shown * 100, 0) + " %", juce::Rectangle<float> (w, 16).withCentre (c.translated (0, 40)), juce::Justification::centred, false);
    }

    // ---- Welcome -----------------------------------------------------------------------------------
    Welcome::Welcome (Workspace& w) : ws (w)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &import, &capture, &open, &restore, &discard }) addAndMakeVisible (c);
        import.onClick = [this] { if (onImport) onImport(); }; open.onClick = [this] { if (onOpen) onOpen(); }; capture.onClick = [this] { if (onCapture) onCapture(); }; restore.onClick = [this] { ws.restoreRecovery(); }; discard.onClick = [this] { ws.discardRecovery(); refresh(); };
        refresh();
    }
    void Welcome::refresh() { recent = ws.recentProjects(); const bool lost = ws.recovery() != juce::File(); restore.setVisible (lost); discard.setVisible (lost); resized(); repaint(); }
    void Welcome::resized()
    {
        const int n = juce::jmin (5, recent.size()); box = getLocalBounds().withSizeKeepingCentre (juce::jmin (760, getWidth() - 60), juce::jmin (getHeight() - 30, 268 + (n > 0 ? 44 + n * 34 : 0) + (restore.isVisible() ? 46 : 0)));
        auto r = box.withTrimmedTop (188).withHeight (34).withSizeKeepingCentre (556, 34); import.setBounds (r.removeFromLeft (164)); r.removeFromLeft (12); capture.setBounds (r.removeFromLeft (214)); r.removeFromLeft (12); open.setBounds (r);
        auto under = box.withTrimmedTop (242); if (restore.isVisible()) { auto q = under.removeFromTop (28).withSizeKeepingCentre (332, 28); restore.setBounds (q.removeFromLeft (220)); q.removeFromLeft (12); discard.setBounds (q); under.removeFromTop (18); }
        rows.clear(); under.removeFromTop (40); for (int i = 0; i < n; ++i) rows.push_back (under.removeFromTop (34).reduced (110, 1));
    }
    void Welcome::mouseMove (const juce::MouseEvent& e) { int h = -1; for (size_t i = 0; i < rows.size(); ++i) if (rows[i].contains (e.getPosition())) h = (int) i; if (h != hover) { hover = h; setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); repaint(); } }
    void Welcome::mouseUp (const juce::MouseEvent& e) { for (size_t i = 0; i < rows.size(); ++i) if (rows[i].contains (e.getPosition())) return ws.openProject (juce::File (recent[(int) i])); }
    void Welcome::paint (juce::Graphics& g)
    {
        const auto& p = paletteFor (*this); auto r = box.toFloat();
        // one loop on the left becomes an arrangement on the right
        const auto pic = r.removeFromTop (100).withSizeKeepingCentre (520, 88); const float lane = 14, gap = 4; juce::Random random (4); const char* plan[] { "1110111100111110", "0111111011111100", "0011110001111000", "0001101111011000", "0000110110111000" };
        for (int i = 0; i < 5; ++i)
        {
            const float y = pic.getY() + (float) i * (lane + gap); const auto c = DjsAnalysisStyle::series (i * 2); g.setColour (c.withAlpha (0.8f)); g.fillRoundedRectangle (pic.getX(), y, 52, lane, 3);
            g.setColour (p.textMuted.withAlpha (0.5f)); if (i == 2) { juce::Path a; a.addArrow ({ pic.getX() + 68, y + lane / 2, pic.getX() + 100, y + lane / 2 }, 1.5f, 9, 9); g.fillPath (a); }
            for (int k = 0; k < 16; ++k) if (plan[i][k] == '1') { const float x = pic.getX() + 116 + (float) k * 25.2f; g.setColour (c.withAlpha (0.34f)); g.fillRoundedRectangle (x, y, 24.2f, lane, 2); g.setColour (c.withAlpha (0.9f)); for (int b = 0; b < 8; ++b) { const float h = 2 + random.nextFloat() * (lane - 4); g.fillRect (x + 1.5f + (float) b * 2.9f, y + (lane - h) / 2, 1.4f, h); } }
        }
        g.setColour (p.textPrimary); g.setFont (DjsTypography::get (DjsTypographyRole::Title).withHeight (22)); g.drawText ("Drop a loop, or the tracks of one", r.removeFromTop (36), juce::Justification::centred, false);
        g.setColour (p.textSecondary); g.setFont (bodyFont (13)); g.drawText ("It becomes a whole arrangement you can hear, change, and rebuild in your DAW. Nothing leaves this Mac.", r.removeFromTop (24), juce::Justification::centred, true);
        if (rows.empty()) return;
        g.setColour (p.textMuted); g.setFont (captionFont()); g.drawText ("RECENT PROJECTS", rows[0].withY (rows[0].getY() - 24).withHeight (16), juce::Justification::centredLeft, false);
        for (size_t i = 0; i < rows.size(); ++i) { DjsPanel::paintListRow (g, rows[i].toFloat(), p, false, (int) i == hover); const juce::File f (recent[(int) i]); g.setColour (p.textPrimary); g.setFont (bodyFont (12.5f)); g.drawText (f.getFileNameWithoutExtension(), rows[i].reduced (12, 0), juce::Justification::centredLeft, true); g.setColour (p.textMuted); g.setFont (bodyFont (11)); g.drawText (f.getLastModificationTime().formatted ("%d %b %Y"), rows[i].reduced (12, 0), juce::Justification::centredRight, false); }
    }

    // ---- AudioSettings -----------------------------------------------------------------------------
    AudioSettings::AudioSettings (Workspace& w) : ws (w)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &output, &channels, &rate, &buffer, &test, &done }) addAndMakeVisible (c);
        for (auto* s : { &output, &channels, &rate, &buffer }) s->onChange = [this] { if (! updating) apply(); };
        output.setTitle ("Output device");
        test.onClick = [this] { ws.player.playTestTone(); };
        done.onClick = [this] { close(); };
        setWantsKeyboardFocus (true);
        ws.player.deviceManager().addChangeListener (this);
    }
    AudioSettings::~AudioSettings() { ws.player.deviceManager().removeChangeListener (this); }
    void AudioSettings::open (bool device) { if (device) error = ws.player.setAudio (ws.player.audio()); refresh(); setVisible (true); toFront (true); if (isShowing()) grabKeyboardFocus(); }
    void AudioSettings::refresh()
    {
        const juce::ScopedValueSetter<bool> guard (updating, true);
        const auto& c = ws.player.audio();
        auto names = ws.player.deviceNames(); names.insert (0, "System default");
        const auto wanted = c.output.isEmpty() ? names[0] : c.output;
        if (! names.contains (wanted)) names.add (wanted);
        output.clear (juce::dontSendNotification); output.addItemList (names, 1); output.setSelectedItemIndex (names.indexOf (wanted), juce::dontSendNotification);
        for (auto* s : { &channels, &rate, &buffer }) s->clear (juce::dontSendNotification);
        rates.clear(); buffers.clear();
        if (auto* d = ws.player.deviceManager().getCurrentAudioDevice())
        {
            const int n = d->getOutputChannelNames().size();
            for (int i = 0; i + 1 < n; i += 2) channels.addItem (juce::String (i + 1) + " - " + juce::String (i + 2), i + 1);
            channels.setSelectedId (c.outputFirst + 1, juce::dontSendNotification);
            for (auto r : d->getAvailableSampleRates()) { rates.push_back (r); rate.addItem (number (r / 1000, std::fmod (r, 1000.0) > 0 ? 1 : 0) + " kHz", (int) rates.size()); if (std::abs (r - d->getCurrentSampleRate()) < 1) rate.setSelectedId ((int) rates.size(), juce::dontSendNotification); }
            for (auto b : d->getAvailableBufferSizes()) if (b >= 32 && b <= 2048 && juce::isPowerOfTwo (b)) { buffers.push_back (b); buffer.addItem (juce::String (b) + " samples", (int) buffers.size()); if (b == d->getCurrentBufferSizeSamples()) buffer.setSelectedId ((int) buffers.size(), juce::dontSendNotification); }
        }
        repaint();
    }
    void AudioSettings::apply()
    {
        auto c = ws.player.audio(); const auto before = c.output;
        c.output = output.getSelectedItemIndex() <= 0 ? juce::String() : output.getText();
        if (c.output != before) { c.outputFirst = 0; c.rate = 0; c.buffer = 0; }
        else
        {
            c.outputFirst = juce::jmax (0, channels.getSelectedId() - 1);
            if (juce::isPositiveAndBelow (rate.getSelectedId() - 1, (int) rates.size())) c.rate = rates[(size_t) rate.getSelectedId() - 1];
            if (juce::isPositiveAndBelow (buffer.getSelectedId() - 1, (int) buffers.size())) c.buffer = buffers[(size_t) buffer.getSelectedId() - 1];
        }
        error = ws.player.setAudio (c); ws.saveAudio(); refresh();
    }
    void AudioSettings::resized()
    {
        box = getLocalBounds().withSizeKeepingCentre (juce::jmin (600, getWidth() - 40), 290);
        auto area = box.reduced (24).withTrimmedTop (44);
        int i = 0; for (auto* s : { &output, &channels, &rate, &buffer }) { auto r = area.removeFromTop (28); labels[(size_t) i] = r.removeFromLeft (130); s->setBounds (r.removeFromLeft (i == 0 ? 380 : 200)); area.removeFromTop (8); ++i; }
        test.setBounds (rate.getRight() + 16, channels.getY(), 110, 28);
        done.setBounds (box.getRight() - 24 - 110, box.getBottom() - 24 - 28, 110, 28);
    }
    void AudioSettings::paint (juce::Graphics& g)
    {
        const auto& p = paletteFor (*this);
        g.fillAll (p.backgroundPrimary.withAlpha (0.82f));
        DjsPanel::paintPanel (g, box.toFloat(), p);
        g.setColour (p.textPrimary); g.setFont (DjsTypography::get (DjsTypographyRole::Title));
        g.drawText ("Audio output", box.reduced (24).removeFromTop (26), juce::Justification::centredLeft, false);
        const char* text[] { "Device", "Channels", "Sample rate", "Buffer" };
        g.setColour (p.textSecondary); g.setFont (bodyFont (12.5f));
        for (size_t i = 0; i < 4; ++i) g.drawText (text[i], labels[i], juce::Justification::centredLeft, false);
        g.setFont (bodyFont (11.5f)); g.setColour (error.isNotEmpty() ? p.meterWarning : p.textMuted);
        g.drawFittedText (error.isNotEmpty() ? error : "Audio at another rate is converted for listening. The export is not affected.", box.reduced (24).removeFromBottom (28).withTrimmedRight (126), juce::Justification::centredLeft, 2);
    }

    void paintMap (juce::Graphics& g, juce::Rectangle<float> r, const Palette& p, const Project& proj, const Arrangement& a)
    {
        const double total = juce::jmax (1.0, a.beats (proj.beatsPerBar)); const auto x = [&] (double b) { return r.getX() + (float) (b / total) * r.getWidth(); };
        auto top = r.withHeight (juce::jmin (16.0f, r.getHeight() * 0.2f)); for (auto& s : a.sections) { const auto q = juce::Rectangle<float>::leftTopRightBottom (x (s.startBar * proj.beatsPerBar) + 0.5f, top.getY(), x (s.endBar() * proj.beatsPerBar) - 0.5f, top.getBottom()); const auto c = sectionColour (s.type); g.setColour (c.withAlpha (0.35f)); g.fillRoundedRectangle (q, 2); if (top.getHeight() > 11 && q.getWidth() > 26) { g.setColour (p.textPrimary); g.setFont (bodyFont (9.5f)); g.drawText (s.title(), q.reduced (4, 0), juce::Justification::centredLeft, true); } }
        auto rest = r.withTop (top.getBottom() + 3); const auto lanes = proj.laneOrder (a); const float h = rest.getHeight() / (float) juce::jmax (1, (int) lanes.size());
        for (size_t i = 0; i < lanes.size(); ++i) for (auto& c : a.clips) if (c.lane == lanes[i]) { g.setColour (sourceColour (proj, c.lane).withAlpha (c.muted ? 0.2f : 0.7f)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x (c.start), rest.getY() + h * (float) i + 0.5f, juce::jmax (x (c.start) + 1, x (c.end()) - 0.5f), rest.getY() + h * (float) (i + 1) - 0.5f)); }
    }

    void askName (juce::Component& over, const juce::String& title, const juce::String& initial, std::function<void (juce::String)> done)
    {
        auto* w = new juce::AlertWindow (title, {}, juce::MessageBoxIconType::NoIcon, &over);
        w->addTextEditor ("name", initial); w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([w, done] (int r) { const auto text = w->getTextEditorContents ("name").trim(); if (r == 1 && text.isNotEmpty()) done (text); }), true);
    }
}
