#include "Pages.h"

namespace arch::app
{
    // ---- MaterialPage ------------------------------------------------------------------------------
    MaterialPage::Row::Row (Workspace& w) : ws (w)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &listen, &role, &use, &more }) addAndMakeVisible (c);
        for (int i = 0; i < numRoles; ++i) role.addItem (roleName ((Role) i), i + 1);
        use.addItemList ({ "Featured", "Normal", "Seldom", "Left out" }, 1); role.setTitle ("What it is"); use.setTitle ("How much it is used");
        role.onChange = [this] { const int k = role.getSelectedId() - 1; if (k >= 0) ws.editSource (id, "What a track is", [k] (Source& s) { s.role = (Role) k; s.roleByHand = true; s.roleConfidence = 1; }); };
        use.onChange = [this] { const int k = use.getSelectedItemIndex(); ws.editSource (id, "How much a track is used", [k] (Source& s) { s.excluded = k == 3; s.priority = k == 0 ? 1 : k == 2 ? -1 : 0; }); };
        listen.onClick = [this] { if (ws.project->source (id) != nullptr && ws.project->source (id)->missing) { if (onFind) onFind (id); } else ws.audition (ws.auditioned() == id ? juce::String() : id); }; listen.setTooltip ("Listen to it alone");
        more.onClick = [this]
        {
            const auto* s = ws.project->source (id); if (s == nullptr) return; bool parts = false; for (auto& x : ws.project->sources) parts = parts || x.parent == id;
            juce::PopupMenu m; m.addItem (1, "Rename..."); if (s->parent.isEmpty()) m.addItem (2, "Split in three layers", s->audio != nullptr); if (s->parent.isNotEmpty()) m.addItem (3, "Join the split again"); m.addItem (4, "Find its file..."); m.addSeparator(); m.addItem (5, "Remove from the project");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (more), [safe = juce::Component::SafePointer (this)] (int r)
            {
                if (safe == nullptr) return; auto& w = safe->ws; const auto sid = safe->id; const auto* x = w.project->source (sid); if (x == nullptr) return;
                if (r == 1) askName (*safe->getTopLevelComponent(), "Name of the track", x->name, [&w, sid] (juce::String n) { w.editSource (sid, "Rename", [n] (Source& q) { q.name = n; }); }); if (r == 2) w.split (sid); if (r == 3) w.unsplit (x->parent); if (r == 4 && safe->onFind) safe->onFind (sid); if (r == 5) w.removeSource (sid);
            });
        };
    }
    void MaterialPage::Row::columns (juce::Rectangle<int> r, std::array<juce::Rectangle<int>, 8>& c)
    {
        // listen, name, wave, role, sure, length, use, more
        r = r.reduced (8, 0); c[0] = r.removeFromLeft (30); r.removeFromLeft (10); c[7] = r.removeFromRight (32); r.removeFromRight (8); c[6] = r.removeFromRight (104); r.removeFromRight (12); c[5] = r.removeFromRight (64); r.removeFromRight (8); c[4] = r.removeFromRight (58); r.removeFromRight (8); c[3] = r.removeFromRight (124); r.removeFromRight (12); c[1] = r.removeFromLeft (juce::jmax (110, r.getWidth() * 45 / 100)); r.removeFromLeft (8); c[2] = r;
    }
    void MaterialPage::Row::show (const juce::String& sid)
    {
        id = sid; const auto* s = ws.project->source (id); if (s == nullptr) return;
        role.setSelectedId ((int) s->role + 1, juce::dontSendNotification); use.setSelectedItemIndex (s->excluded ? 3 : s->priority > 0 ? 0 : s->priority < 0 ? 2 : 1, juce::dontSendNotification); listen.setButtonText (s->missing ? "?" : ws.auditioned() == id ? "||" : ">"); repaint();
    }
    void MaterialPage::Row::resized() { std::array<juce::Rectangle<int>, 8> c; columns (getLocalBounds(), c); const auto fit = [] (juce::Rectangle<int> r, int h) { return r.withSizeKeepingCentre (r.getWidth(), h); }; listen.setBounds (fit (c[0], 26)); role.setBounds (fit (c[3], 26)); use.setBounds (fit (c[6], 26)); more.setBounds (fit (c[7], 26)); }
    void MaterialPage::Row::paint (juce::Graphics& g)
    {
        const auto& p = paletteFor (*this); const auto* s = ws.project->source (id); if (s == nullptr) return; std::array<juce::Rectangle<int>, 8> c; columns (getLocalBounds(), c);
        DjsPanel::paintListRow (g, getLocalBounds().toFloat(), p, ws.auditioned() == id); const auto colour = sourceColour (*ws.project, id); g.setColour (colour); g.fillRect (0, 3, 3, getHeight() - 6);
        g.setColour (s->missing ? p.meterWarning : s->excluded ? p.textDisabled : p.textPrimary); g.setFont (boldFont (12.5f)); const bool sub = s->origin != "file" || s->missing; g.drawText (s->name, sub ? c[1].withTrimmedBottom (c[1].getHeight() / 2 - 2) : c[1], sub ? juce::Justification::bottomLeft : juce::Justification::centredLeft, true);
        if (sub) { g.setColour (s->missing ? p.meterWarning : p.textMuted); g.setFont (bodyFont (10.5f)); g.drawText (s->missing ? "Missing: click ? to find it" : s->origin == "capture" ? "from the DAW" : s->origin, c[1].withTrimmedTop (c[1].getHeight() / 2 + 2), juce::Justification::topLeft, true); }
        if (s->audio != nullptr && c[2].getWidth() > 20)
        {
            const auto r = c[2].toFloat().reduced (0, 6); const auto& b = s->audio->audio; const int n = b.getNumSamples(), w = (int) r.getWidth(); const float top = juce::jmax (1e-4f, s->analysis != nullptr ? s->analysis->peak : 1.0f); g.setColour (colour.withAlpha (s->excluded ? 0.3f : 0.8f));
            for (int x = 0; x < w; ++x) { const int at = (int) ((juce::int64) n * x / w), len = juce::jmin (juce::jmax (1, n / w), 2400); const auto m = b.findMinMax (0, at, juce::jmin (len, n - at)); const float h = juce::jmax (1.0f, (m.getEnd() - m.getStart()) / top * r.getHeight() * 0.5f); g.fillRect (r.getX() + (float) x, r.getCentreY() - h / 2, 1.0f, h); }
        }
        g.setFont (numericFont (11)); g.setColour (s->roleByHand ? p.textMuted : s->roleConfidence < 0.5f ? p.meterWarning : p.textSecondary); g.drawText (s->roleByHand ? "by you" : number (s->roleConfidence * 100, 0) + " %", c[4], juce::Justification::centredLeft, false);
        g.setColour (p.textSecondary); if (s->analysis != nullptr) g.drawText (number (s->analysis->bars, 0) + (s->analysis->bars == 1 ? " bar" : " bars"), c[5], juce::Justification::centredLeft, false);
    }

    MaterialPage::MaterialPage (Workspace& w) : Page (w)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &list, &add, &generate, &setTempo, &tempo, &arm, &badge }) addAndMakeVisible (c); for (auto* c : std::initializer_list<juce::Component*> { &stop, &cancel }) addChildComponent (c);
        list.setModel (this); list.setRowHeight (46); list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack); list.setTitle ("Tracks"); tempo.setNumeric (true); tempo.setInputRestrictions (7, "0123456789."); tempo.setTooltip ("The tempo of what you brought in");
        add.onClick = [this] { if (onAdd) onAdd(); }; generate.onClick = [this] { ws.generateVersion(); }; setTempo.onClick = [this] { const double v = tempo.getText().getDoubleValue(); if (v >= 40 && v <= 240) ws.setTempo (v); else ws.tell ("A tempo between 40 and 240", true); }; tempo.onReturnKey = setTempo.onClick;
        arm.onClick = [this] { startCapture(); }; stop.onClick = [this] { ws.bridge.stop(); }; cancel.onClick = [this] { ws.bridge.cancel(); };
        setTempo.setTooltip ("Listen again with this tempo"); arm.setTooltip ("Gets ready. The recording starts when you press Play in the DAW");
    }
    void MaterialPage::startCapture()
    {
        if (ws.bridge.status().state == Bridge::State::failed) ws.bridge.reset();
        if (const auto e = ws.bridge.arm (ws.captureFolder()); e.isNotEmpty()) ws.tell (e, true);
    }
    void MaterialPage::captureChanged()
    {
        if (! isVisible()) return; const auto s = ws.bridge.status(); const bool changed = s.state != status.state || s.tracks.size() != status.tracks.size(); const bool moving = s.state == Bridge::State::recording || s.state == Bridge::State::armed; status = s; if (changed) resized(); if (changed || moving) repaint (capture);
        if (changed) refresh();
    }
    void MaterialPage::refresh()
    {
        status = ws.bridge.status(); shown.clear(); for (auto& s : ws.project->sources) if (! s.hidden) shown.push_back (s.id); list.updateContent(); for (int i = 0; i < (int) shown.size(); ++i) if (auto* r = dynamic_cast<Row*> (list.getComponentForRowNumber (i))) r->show (shown[(size_t) i]);
        if (! tempo.hasKeyboardFocus (true)) tempo.setText (number (ws.project->sourceBpm, std::abs (ws.project->sourceBpm - std::round (ws.project->sourceBpm)) > 0.005 ? 2 : 0), juce::dontSendNotification); generate.setEnabled (! shown.empty());
        using S = Bridge::State; const auto s = status.state; const bool running = s == S::armed || s == S::recording || s == S::paused; arm.setVisible (! running && s != S::finalizing); stop.setVisible (s == S::recording || s == S::paused); cancel.setVisible (running); arm.setEnabled (! status.tracks.empty());
        badge.setText (s == S::idle ? (status.tracks.empty() ? "No plugin" : juce::String ((int) status.tracks.size()) + " found") : Bridge::stateName (s)); badge.setStatus (s == S::failed || s == S::recording ? djs::ui::DjsStatusBadge::Status::Error : s == S::armed || s == S::paused ? djs::ui::DjsStatusBadge::Status::Warning : status.tracks.empty() ? djs::ui::DjsStatusBadge::Status::Neutral : djs::ui::DjsStatusBadge::Status::Positive); repaint();
    }
    juce::Component* MaterialPage::refreshComponentForRow (int i, bool, juce::Component* old)
    {
        std::unique_ptr<juce::Component> keep (old); if (! juce::isPositiveAndBelow (i, (int) shown.size())) return nullptr; auto* r = dynamic_cast<Row*> (old); if (r == nullptr) { keep = std::make_unique<Row> (ws); r = static_cast<Row*> (keep.get()); r->onFind = [this] (juce::String id) { if (onFind) onFind (id); }; } r->show (shown[(size_t) i]); keep.release(); return r;
    }
    void MaterialPage::resized()
    {
        panels.clear(); auto area = getLocalBounds(); auto side = area.removeFromRight (juce::jlimit (330, 420, getWidth() * 28 / 100)); area.removeFromRight (12);
        int count = 0; for (auto& s : ws.project->sources) count += ! s.hidden; auto r = panel (area, "Tracks", juce::String (count) + (count == 1 ? " TRACK" : " TRACKS")); auto foot = r.removeFromBottom (36); foot.removeFromTop (4); add.setBounds (foot.removeFromLeft (140)); generate.setBounds (foot.removeFromRight (260)); heads = r.removeFromTop (20); list.setBounds (r.withTrimmedBottom (6));
        auto what = panel (side.removeFromTop (juce::jmin (250, side.getHeight() * 42 / 100)), "What it heard"); auto t = what.removeFromTop (28); tempoLabel = t.removeFromLeft (70); tempo.setBounds (t.removeFromLeft (90)); t.removeFromLeft (8); setTempo.setBounds (t.removeFromLeft (60)); what.removeFromTop (8); facts = what;
        side.removeFromTop (12); auto c = panel (side, "From the DAW"); badge.setBounds (side.getRight() - 14 - 128, side.getY() + 8, 128, 22); auto b = c.removeFromBottom (32); arm.setBounds (b); stop.setBounds (b.withWidth ((b.getWidth() - 8) / 2)); cancel.setBounds (stop.isVisible() || status.state == Bridge::State::recording || status.state == Bridge::State::paused ? b.withLeft (stop.getRight() + 8) : b); capture = c.withTrimmedBottom (8);
    }
    void MaterialPage::paint (juce::Graphics& g)
    {
        Page::paint (g); const auto& p = paletteFor (*this); auto& pr = *ws.project;
        std::array<juce::Rectangle<int>, 8> c; Row::columns (heads, c); g.setColour (p.textMuted); g.setFont (captionFont (9)); for (auto [i, t] : std::initializer_list<std::pair<size_t, const char*>> { { 1, "NAME" }, { 3, "WHAT IT IS" }, { 4, "SURE" }, { 5, "LENGTH" }, { 6, "USE" } }) g.drawText (t, c[i], juce::Justification::centredLeft, false);
        if (shown.empty()) { g.setColour (p.textSecondary); g.setFont (bodyFont (13)); g.drawFittedText ("Drop audio files here, or record them from the DAW.\nOne track for each instrument gives the best result; a single loop works too.", list.getBounds(), juce::Justification::centred, 3); }
        // what was heard
        g.setColour (p.textSecondary); g.setFont (bodyFont (12)); g.drawText ("Tempo", tempoLabel, juce::Justification::centredLeft, false); if (! shown.empty()) { g.setColour (pr.bpmConfidence < 0.6f ? p.meterWarning : p.textMuted); g.setFont (bodyFont (11.5f)); g.drawText (pr.bpmConfidence < 0.6f ? "check it" : number (pr.bpmConfidence * 100, 0) + " % sure", tempoLabel.withLeft (setTempo.getRight() + 12).withRight (facts.getRight()), juce::Justification::centredLeft, false); }
        auto f = facts; const auto line = [&] (const juce::String& k, const juce::String& v) { if (f.getHeight() < 18) return; const int h = juce::jmin (f.getHeight(), juce::jmax (20, paintText (nullptr, v, bodyFont (12), {}, 0, 0, f.getWidth() - 70) + 4)); auto r = f.removeFromTop (h); g.setColour (p.textSecondary); g.setFont (bodyFont (12)); g.drawText (k, r.removeFromLeft (70).withHeight (16), juce::Justification::centredLeft, false); paintText (&g, v, bodyFont (12), p.textPrimary, r.getX(), r.getY() + 1, r.getWidth()); };
        if (! shown.empty())
        {
            line ("Key", pr.key.isEmpty() ? "not clear" : pr.key + (pr.keyConfidence < 0.4f ? "  (not sure)" : juce::String())); juce::StringArray ch; for (auto& x : pr.chords) ch.add (x.isEmpty() ? "-" : x); if (ch.size() >= 8) { bool twice = ch.size() % 2 == 0; for (int i = 0; i < ch.size() / 2 && twice; ++i) twice = ch[i] == ch[i + ch.size() / 2]; if (twice) ch.removeRange (ch.size() / 2, ch.size()); }
            line ("Chords", ch.isEmpty() ? juce::String ("none heard") : ch.joinIntoString (" ")); line ("Loop", juce::String (pr.loopBars) + (pr.loopBars == 1 ? " bar" : " bars") + (pr.loopStart > 0 ? ", from bar " + juce::String (pr.loopStart + 1) : juce::String()));
            int unsure = 0, visible = 0; for (auto& s : pr.sources) if (! s.hidden) { ++visible; unsure += ! s.roleByHand && s.roleConfidence < 0.5f; } if (visible == 1) line ("", "One track: it will be split in three layers before it is arranged."); else if (unsure > 0) line ("", juce::String (unsure) + (unsure == 1 ? " track is" : " tracks are") + " a guess: check what it is, the arrangement depends on it.");
        }
        // the capture
        using S = Bridge::State; auto d = capture; const bool recording = status.state == S::recording || status.state == S::paused || status.state == S::armed;
        if (attention != 0 && juce::Time::getMillisecondCounter() - attention < 4000) { g.setColour (p.accentPrimary); g.drawRoundedRectangle (capture.toFloat().expanded (10, 8), 4, 1.5f); }
        juce::String text = status.message; if (status.state == S::idle) text = status.tracks.empty() ? "1. Put the djs-listener plugin on every track you want, after its other effects.\n2. Come back here: the tracks appear by themselves.\n3. Press Import, then Play in the DAW. The recording begins by itself and ends when you stop.\n\nIt hears the tracks before their faders." : "Press Import, then Play in the DAW. Nothing is recorded until then.";
        const int th = paintText (&g, text, bodyFont (12), status.state == S::failed ? p.meterWarning : p.textSecondary, d.getX(), d.getY(), d.getWidth()); d.removeFromTop (th + 8);
        if (recording) { g.setColour (p.textPrimary); g.setFont (numericFont (20)); g.drawText (DjsAnalysisStyle::timeText (status.seconds, true), d.removeFromTop (26), juce::Justification::centredLeft, false); d.removeFromTop (4); }
        for (auto& t : status.tracks)
        {
            if (d.getHeight() < 20) { g.setColour (p.textMuted); g.setFont (bodyFont (11)); g.drawText ("...", d, juce::Justification::topLeft, false); break; } auto r = d.removeFromTop (20); g.setColour (t.alive ? p.statusPositive : p.meterWarning); g.fillEllipse (r.removeFromLeft (14).toFloat().withSizeKeepingCentre (6, 6)); const auto m = r.removeFromRight (70).toFloat().withSizeKeepingCentre (70, 4);
            if (recording) { g.setColour (p.meterInactive); g.fillRoundedRectangle (m, 2); g.setColour (p.meterNormal); g.fillRoundedRectangle (m.withWidth (m.getWidth() * juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (t.level, -60.0f) + 48) / 48)), 2); } g.setColour (p.textPrimary); g.setFont (bodyFont (12)); g.drawText (t.name + (t.alive ? juce::String() : "  (gone)"), r, juce::Justification::centredLeft, true);
        }
    }

    // ---- ArrangePage -------------------------------------------------------------------------------
    ArrangePage::ArrangePage (Workspace& w) : Page (w), timeline (w), panelLeft (w), inspector (w)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &timeline, &panelLeft, &inspector, &left, &right, &fit, &split, &duplicate, &variant, &remove, &section, &snap, &version }) addAndMakeVisible (c);
        for (auto* b : { &left, &right }) { b->setClickingTogglesState (true); b->setToggleState (true, juce::dontSendNotification); b->onClick = [this] { resized(); repaint(); }; }
        snap.addItemList ({ "Snap to 4 bars", "Snap to the bar", "Snap to the beat", "Snap to 1/2 beat", "No snap" }, 1); snap.setTitle ("Snap"); snap.onChange = [this] { const double v[] { 16, 4, 1, 0.5, 0 }; ws.grid = v[juce::jlimit (0, 4, snap.getSelectedItemIndex())]; ws.saveView(); }; snap.setSelectedItemIndex (ws.grid >= 16 ? 0 : ws.grid >= 4 ? 1 : ws.grid >= 1 ? 2 : ws.grid > 0 ? 3 : 4, juce::dontSendNotification); snap.setTooltip ("Hold Command while dragging to move freely");
        version.setTitle ("Version"); version.onChange = [this] { if (! updating) ws.showVersion (version.getSelectedItemIndex()); }; fit.onClick = [this] { timeline.fit(); }; fit.setTooltip ("See all of it  (Z)");
        split.onClick = [this] { if (auto* c = ws.selectedClip()) { const double b = ws.beat(); if (b > c->start + 0.24 && b < c->end() - 0.24) ws.splitClip (c->id, b); else ws.tell ("Put the playhead on the clip, where it has to be split"); } }; split.setTooltip ("At the playhead  (S)");
        duplicate.onClick = [this] { if (! ws.selection.empty()) ws.duplicateClips (ws.selection); else if (ws.section() != nullptr) ws.duplicateSection (ws.selectedSection); }; duplicate.setTooltip ("Cmd D"); variant.onClick = [this] { if (auto* c = ws.selectedClip()) ws.replaceWithVariant (c->id); }; variant.setTooltip ("Another sound from the same material");
        remove.onClick = [this] { if (! ws.selection.empty()) ws.deleteClips (ws.selection); else if (ws.section() != nullptr) ws.removeSection (ws.selectedSection); }; section.onClick = [this] { if (ws.section() != nullptr) ws.regenerate ({ ws.selectedSection, {} }); }; section.setTooltip ("Generates the selected section again");
        timeline.onEditClip = [this] { right.setToggleState (true, juce::dontSendNotification); resized(); };
    }
    void ArrangePage::refresh()
    {
        const juce::ScopedValueSetter<bool> guard (updating, true); juce::StringArray names; for (auto& v : ws.project->versions) names.add (v.name); juce::StringArray now; for (int i = 0; i < version.getNumItems(); ++i) now.add (version.getItemText (i)); if (names != now) { version.clear (juce::dontSendNotification); version.addItemList (names, 1); } version.setSelectedItemIndex (ws.project->active, juce::dontSendNotification); version.setVisible (! names.isEmpty());
        const bool one = ws.selectedClip() != nullptr, some = ! ws.selection.empty(), sec = ws.section() != nullptr; split.setEnabled (one); variant.setEnabled (one); duplicate.setEnabled (some || sec); remove.setEnabled (some || sec); section.setEnabled (sec && ! ws.section()->locked);
    }
    void ArrangePage::resized()
    {
        auto area = getLocalBounds(); auto bar = area.removeFromTop (36).withTrimmedBottom (10); left.setBounds (bar.removeFromLeft (96)); bar.removeFromLeft (8); version.setBounds (bar.removeFromLeft (150)); right.setBounds (bar.removeFromRight (90)); bar.removeFromRight (14); fit.setBounds (bar.removeFromRight (72)); bar.removeFromRight (6); snap.setBounds (bar.removeFromRight (140));
        bar.removeFromLeft (14); for (auto [b, w] : std::initializer_list<std::pair<DjsButton*, int>> { { &split, 64 }, { &duplicate, 96 }, { &variant, 82 }, { &remove, 74 }, { &section, 118 } }) { b->setVisible (bar.getWidth() >= w); if (b->isVisible()) b->setBounds (bar.removeFromLeft (w)); bar.removeFromLeft (6); }
        panelLeft.setVisible (left.getToggleState()); inspector.setVisible (right.getToggleState()); if (panelLeft.isVisible()) { panelLeft.setBounds (area.removeFromLeft (232)); area.removeFromLeft (10); } if (inspector.isVisible()) { inspector.setBounds (area.removeFromRight (264)); area.removeFromRight (10); } timeline.setBounds (area);
    }
    void ArrangePage::paint (juce::Graphics&) {}

    // ---- ReferencePage -----------------------------------------------------------------------------
    ReferencePage::ReferencePage (Workspace& w) : Page (w)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &add, &use, &other, &remove, &viewport, &song }) addAndMakeVisible (c); song.setTitle ("Song"); song.setTooltip ("The songs opened in this project"); song.onChange = [this] { ws.chooseReference (song.getSelectedItemIndex(), false); }; body.owner = this; viewport.setViewedComponent (&body, false); viewport.setScrollBarsShown (true, false);
        add.onClick = other.onClick = [this] { if (onAdd) onAdd(); }; remove.onClick = [this] { ws.removeReference(); }; use.onClick = [this] { ws.chooseReference (ws.project->referenceIndex(), true); if (onUse) onUse(); }; use.setTooltip ("The next arrangement follows these sections, at your tempo");
    }
    void ReferencePage::refresh()
    {
        auto* r = ws.project->reference.get(); add.setVisible (r == nullptr); for (auto* c : std::initializer_list<juce::Component*> { &use, &other, &remove, &viewport, &song }) c->setVisible (r != nullptr); types.clear(); if (r == nullptr) return;
        juce::StringArray names, now; for (auto& x : ws.project->references) names.add (x->name); for (int i = 0; i < song.getNumItems(); ++i) now.add (song.getItemText (i)); if (names != now) { song.clear (juce::dontSendNotification); song.addItemList (names, 1); } song.setSelectedItemIndex (ws.project->referenceIndex(), juce::dontSendNotification);
        int y = 0; for (size_t i = 0; i < r->sections.size(); ++i, y += 34) { auto* t = types.add (new DjsSelector()); for (int k = 0; k < numSectionTypes; ++k) t->addItem (sectionName ((SectionType) k), k + 1); t->setSelectedId ((int) r->sections[i].type + 1, juce::dontSendNotification); t->setTitle ("Section " + juce::String ((int) i + 1)); t->onChange = [this, t, i] { const auto old = ws.project->reference; if (old == nullptr) return; auto m = std::make_shared<ReferenceModel> (*old); m->sections[i].type = (SectionType) (t->getSelectedId() - 1); m->sections[i].confidence = 1; ws.edit ("Section of the reference", [m] (Project& p) { p.addReference (m); }); repaint(); }; body.addAndMakeVisible (t); t->setBounds (120, y + 4, 150, 26); }
        body.setSize (juce::jmax (100, viewport.getWidth() - 12), juce::jmax (y, 10)); body.repaint();
    }
    void ReferencePage::resized()
    {
        panels.clear(); auto area = getLocalBounds(); auto r = panel (area, "Reference", "ITS STRUCTURE IS FOLLOWED, ITS SOUND IS NEVER USED"); add.setBounds (juce::Rectangle<int> (200, 36).withCentre (r.getCentre().translated (0, 50))); auto top = r.removeFromTop (30); songLabel = top.removeFromLeft (52); song.setBounds (top.removeFromLeft (juce::jmin (420, top.getWidth() - 160))); top.removeFromLeft (8); other.setBounds (top.removeFromLeft (140)); r.removeFromTop (10); picture = r.removeFromTop (juce::jlimit (140, 320, r.getHeight() * 38 / 100)); r.removeFromTop (12); auto foot = r.removeFromBottom (32); use.setBounds (foot.removeFromLeft (220)); foot.removeFromLeft (8); remove.setBounds (foot.removeFromLeft (100)); r.removeFromBottom (10); facts = r.removeFromRight (juce::jmin (330, r.getWidth() / 3)); r.removeFromRight (16); viewport.setBounds (r.withTrimmedTop (20)); refresh();
    }
    void ReferencePage::paintTable (juce::Graphics& g)
    {
        auto* r = ws.project->reference.get(); if (r == nullptr) return; const auto& p = paletteFor (*this); int y = 0;
        for (auto& s : r->sections) { juce::Rectangle<int> row (0, y, body.getWidth(), 34); g.setColour (p.borderSubtle); g.fillRect (row.withTop (row.getBottom() - 1)); g.setColour (sectionColour (s.type)); g.fillRect (0, y + 8, 3, 18); g.setColour (p.textPrimary); g.setFont (numericFont (11.5f)); g.drawText (juce::String (s.startBar + 1) + " - " + juce::String (s.startBar + s.bars), 12, y, 100, 34, juce::Justification::centredLeft, false); g.setColour (p.textSecondary); g.drawText (juce::String (s.bars) + " bars", 286, y, 70, 34, juce::Justification::centredLeft, false); const juce::Rectangle<float> e (360, (float) y + 15, 90, 4); g.setColour (p.meterInactive); g.fillRoundedRectangle (e, 2); g.setColour (p.accentPrimary); g.fillRoundedRectangle (e.withWidth (e.getWidth() * s.energy), 2); g.setColour (s.confidence < 0.5f ? p.meterWarning : p.textMuted); g.setFont (bodyFont (11)); g.drawText (s.confidence >= 0.99f ? "by you" : s.confidence < 0.5f ? "a guess" : juce::String(), 470, y, 70, 34, juce::Justification::centredLeft, false); y += 34; }
    }
    void ReferencePage::paint (juce::Graphics& g)
    {
        Page::paint (g); const auto& p = paletteFor (*this); auto* r = ws.project->reference.get();
        if (r == nullptr) { auto c = getLocalBounds().withSizeKeepingCentre (juce::jmin (560, getWidth() - 60), 120).translated (0, -40); g.setColour (p.textPrimary); g.setFont (DjsTypography::get (DjsTypographyRole::Title).withHeight (18)); g.drawText ("Arrange like a song you know", c.removeFromTop (30), juce::Justification::centred, false); g.setColour (p.textSecondary); g.setFont (bodyFont (13)); g.drawFittedText ("The app reads where its sections begin, how long they are and how the energy moves. Your loop then follows the same shape. None of the song's sound ends up in yours.", c, juce::Justification::centredTop, 4); return; }
        g.setColour (p.textSecondary); g.setFont (bodyFont (12)); g.drawText ("Song", songLabel, juce::Justification::centredLeft, false);
        auto pic = picture.toFloat(); g.setColour (p.backgroundInset); g.fillRoundedRectangle (pic, 4); const float bars = (float) juce::jmax (1, r->bars); const auto x = [&] (float b) { return pic.getX() + b / bars * pic.getWidth(); };
        for (auto& s : r->sections) { const auto q = juce::Rectangle<float>::leftTopRightBottom (x ((float) s.startBar) + 0.5f, pic.getY(), x ((float) (s.startBar + s.bars)) - 0.5f, pic.getBottom()); const auto c = sectionColour (s.type); g.setColour (c.withAlpha (0.13f)); g.fillRect (q); g.setColour (c.withAlpha (0.45f)); g.fillRect (q.withHeight (22)); g.setColour (p.textPrimary); g.setFont (boldFont (11)); if (q.getWidth() > 24) g.drawText (sectionName (s.type), q.withHeight (22).reduced (5, 0), juce::Justification::centredLeft, true); }
        auto body2 = pic.withTrimmedTop (26).reduced (0, 4); const double per = body2.getWidth() / juce::jmax ((size_t) 1, r->peaks.size()); float top = 0.01f; for (auto v : r->peaks) top = juce::jmax (top, v); g.setColour (p.textMuted.withAlpha (0.45f)); const double first = r->firstBeat / r->seconds; for (size_t i = 0; i < r->peaks.size(); ++i) { const float h = r->peaks[i] / top * body2.getHeight() * 0.9f, px = body2.getX() + (float) (((double) i / (double) r->peaks.size() - first) * r->seconds * r->bpm / 240 / bars) * body2.getWidth(); if (px >= body2.getX() && px < body2.getRight()) g.fillRect (px, body2.getCentreY() - h / 2, (float) juce::jmax (1.0, per), h); }
        juce::Path line; for (size_t i = 0; i < r->energy.size(); ++i) { const juce::Point<float> q (x ((float) i + 0.5f), body2.getBottom() - r->energy[i] * body2.getHeight()); if (i == 0) line.startNewSubPath (q); else line.lineTo (q); } g.setColour (p.accentPrimary); g.strokePath (line, juce::PathStrokeType (1.8f));
        g.setColour (p.textMuted); g.setFont (captionFont (9)); auto h = viewport.getBounds().translated (0, -20).withHeight (16); g.drawText ("BARS", h.translated (12, 0), juce::Justification::centredLeft, false); g.drawText ("SECTION", h.translated (120, 0), juce::Justification::centredLeft, false); g.drawText ("ENERGY", h.translated (360, 0), juce::Justification::centredLeft, false);
        int y = facts.getY(); const auto say = [&] (const juce::String& t, juce::Font f, juce::Colour c) { y += paintText (&g, t, f, c, facts.getX(), y, facts.getWidth()) + 5; }; say (r->name, boldFont (14), p.textPrimary); say (number (r->bpm, 1) + " BPM, " + juce::String (r->bars) + " bars, " + DjsAnalysisStyle::timeText (r->seconds), bodyFont (12), p.textSecondary); y += 6; say ("The names are what each part sounds like from its energy: change the ones that are wrong. The blue line is the energy.", bodyFont (11.5f), p.textMuted); if (ws.project->settings.shape == 3) { y += 6; say ("The next arrangement follows it.", bodyFont (12), p.statusPositive); }
    }

    // ---- VersionsPage ------------------------------------------------------------------------------
    VersionsPage::VersionsPage (Workspace& w) : Page (w)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &list, &open, &compare, &rename, &duplicate, &erase }) addAndMakeVisible (c); list.setModel (this); list.setRowHeight (92); list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack); list.setTitle ("Versions");
        open.onClick = [this] { ws.showVersion (list.getSelectedRow()); if (onOpen) onOpen(); }; compare.onClick = [this] { const int r = list.getSelectedRow(); ws.compareWith (r == ws.project->compare ? -1 : r); }; duplicate.onClick = [this] { ws.duplicateVersion (list.getSelectedRow()); }; rename.onClick = [this] { const int r = list.getSelectedRow(); if (juce::isPositiveAndBelow (r, getNumRows())) askName (*getTopLevelComponent(), "Name of the version", ws.project->versions[(size_t) r].name, [this, r] (juce::String n) { ws.renameVersion (r, n); }); };
        erase.onClick = [this] { const int r = list.getSelectedRow(); if (! juce::isPositiveAndBelow (r, getNumRows())) return; juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Delete " + ws.project->versions[(size_t) r].name + "?").withMessage ("Undo brings it back.").withButton ("Delete").withButton ("Cancel").withAssociatedComponent (this), [this, r] (int k) { if (k == 1) ws.deleteVersion (r); }); };
    }
    void VersionsPage::refreshButtons() { const int r = list.getSelectedRow(); const bool on = juce::isPositiveAndBelow (r, getNumRows()); for (auto* b : { &open, &rename, &duplicate, &erase }) b->setEnabled (on); compare.setEnabled (on && r != ws.project->active); compare.setButtonText (on && r == ws.project->compare ? "STOP COMPARING" : "COMPARE"); }
    void VersionsPage::refresh() { list.updateContent(); if (list.getSelectedRow() < 0 && getNumRows() > 0) list.selectRow (juce::jmax (0, ws.project->active)); refreshButtons(); list.repaint(); }
    void VersionsPage::resized()
    {
        panels.clear(); auto area = getLocalBounds(); auto r = panel (area.removeFromLeft (juce::jmax (470, area.getWidth() * 42 / 100)), "Versions"); auto foot = r.removeFromBottom (30); int x = foot.getX(); for (auto [b, w] : std::initializer_list<std::pair<DjsButton*, int>> { { &open, 68 }, { &compare, 124 }, { &rename, 78 }, { &duplicate, 92 }, { &erase, 72 } }) { b->setBounds (x, foot.getY(), w, 30); x += w + 5; } list.setBounds (r.withTrimmedBottom (10)); area.removeFromLeft (12); right = panel (area, "Side by side");
    }
    void VersionsPage::paintListBoxItem (int i, juce::Graphics& g, int w, int h, bool on)
    {
        if (! juce::isPositiveAndBelow (i, getNumRows())) return; const auto& p = paletteFor (*this); const auto& a = ws.project->versions[(size_t) i]; juce::Rectangle<int> r (0, 0, w, h); DjsPanel::paintListRow (g, r.toFloat(), p, on); auto t = r.reduced (12, 6); auto head = t.removeFromTop (20); g.setColour (p.textPrimary); g.setFont (boldFont (13)); g.drawText (a.name, head, juce::Justification::centredLeft, true);
        juce::String tag = i == ws.project->active ? "A - open now" : i == ws.project->compare ? "B - compared" : juce::String(); g.setColour (i == ws.project->active ? p.accentPrimary : p.meterWarning); g.setFont (boldFont (11)); g.drawText (tag, head, juce::Justification::centredRight, false); const char* names[] { "Safe", "Progressive", "Creative" }; g.setColour (p.textMuted); g.setFont (bodyFont (11)); g.drawText (juce::String (a.bars()) + " bars, " + DjsAnalysisStyle::timeText (a.beats (ws.project->beatsPerBar) * 60 / ws.project->bpm) + ", " + juce::String ((int) a.clips.size()) + " clips, " + (a.reference.isNotEmpty() ? "like " + a.reference : juce::String (names[juce::jlimit (0, 2, a.settings.profile)])) + ", " + a.made.formatted ("%d %b %H:%M"), t.removeFromTop (16), juce::Justification::centredLeft, true); paintMap (g, t.withTrimmedTop (3).toFloat(), p, *ws.project, a);
    }
    void VersionsPage::paint (juce::Graphics& g)
    {
        Page::paint (g); const auto& p = paletteFor (*this); auto& pr = *ws.project; const auto* a = pr.arrangement(); if (a == nullptr) { g.setColour (p.textMuted); g.setFont (bodyFont (13)); g.drawText ("There is no version yet", right, juce::Justification::centred, false); return; }
        const auto* b = pr.compare >= 0 && pr.compare < (int) pr.versions.size() ? &pr.versions[(size_t) pr.compare] : nullptr; auto r = right; const int h = juce::jlimit (90, 210, (r.getHeight() - 220) / 2);
        for (auto* x : { a, b }) { auto head = r.removeFromTop (24); g.setColour (x == a ? p.accentPrimary : p.meterWarning); g.setFont (boldFont (13)); g.drawText (x == a ? "A   " + a->name : b != nullptr ? "B   " + b->name : juce::String ("B   choose another version and press Compare"), head, juce::Justification::centredLeft, true); auto box = r.removeFromTop (h); g.setColour (p.backgroundInset); g.fillRoundedRectangle (box.toFloat(), 4); if (x != nullptr) paintMap (g, box.toFloat().reduced (6), p, pr, *x); r.removeFromTop (10); }
        if (b == nullptr) return;
        g.setColour (p.textMuted); g.setFont (captionFont (9)); g.drawText ("ENERGY", r.removeFromTop (16), juce::Justification::centredLeft, false); auto e = r.removeFromTop (juce::jmin (90, r.getHeight() - 60)).toFloat(); g.setColour (p.backgroundInset); g.fillRoundedRectangle (e, 4); const auto ma = ws.player.mix (0), mb = ws.player.mix (1); const size_t most = juce::jmax (ma != nullptr ? ma->energy.size() : 1, mb != nullptr ? mb->energy.size() : 1);
        for (auto& [m, c] : { std::pair { mb, p.meterWarning }, { ma, p.accentPrimary } }) if (m != nullptr) { juce::Path q; for (size_t i = 0; i < m->energy.size(); ++i) { const juce::Point<float> o (e.getX() + ((float) i + 0.5f) / (float) most * e.getWidth(), e.getBottom() - 4 - m->energy[i] * (e.getHeight() - 8)); if (i == 0) q.startNewSubPath (o); else q.lineTo (o); } g.setColour (c); g.strokePath (q, juce::PathStrokeType (1.6f)); }
        r.removeFromTop (8); std::set<juce::String> ka; for (auto& c : a->clips) ka.insert (c.lane + juce::String (c.start, 2) + c.soundKey()); int same = 0; for (auto& c : b->clips) same += ka.contains (c.lane + juce::String (c.start, 2) + c.soundKey()); g.setColour (p.textSecondary); g.setFont (bodyFont (12)); g.drawFittedText (juce::String (same) + " clips are the same in both. Only in A: " + juce::String ((int) a->clips.size() - same) + ". Only in B: " + juce::String ((int) b->clips.size() - same) + (mb != nullptr ? ".\nSwitch between A and B beside the volume, while it plays." : ".\nB is being rendered..."), r, juce::Justification::topLeft, 3);
    }

    // ---- GuidePage ---------------------------------------------------------------------------------
    GuidePage::GuidePage (Workspace& w) : Page (w)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &list, &by, &show, &hear, &pdf, &viewport }) addAndMakeVisible (c); body.owner = this; viewport.setViewedComponent (&body, false); viewport.setScrollBarsShown (true, false); list.setModel (this); list.setRowHeight (38); list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack); list.setTitle ("Steps"); by.setSelectedIndex (0, juce::dontSendNotification);
        by.onChange = [this] (int) { refresh(); }; pdf.onClick = [this] { if (onPdf) onPdf(); }; show.onClick = [this] { if (onShow) onShow(); }; hear.onClick = [this] { const int r = list.getSelectedRow(); if (! juce::isPositiveAndBelow (r, getNumRows()) || rows[(size_t) r].entry < 0) return; ws.seekBeat (guide.entries[(size_t) rows[(size_t) r].entry].start); if (! ws.player.isPlaying()) ws.togglePlay(); };
    }
    void GuidePage::refresh()
    {
        const juce::ScopedValueSetter<bool> guard (updating, true); guide = ws.arrangement() != nullptr ? makeGuide (*ws.project, *ws.arrangement()) : Guide(); rows.clear(); if (ws.arrangement() != nullptr) rows.push_back ({ -1, "Before you begin" }); std::vector<int> order; for (int i = 0; i < (int) guide.entries.size(); ++i) order.push_back (i);
        const bool sections = by.getSelectedIndex() == 1; if (sections) std::stable_sort (order.begin(), order.end(), [this] (int x, int y) { return guide.entries[(size_t) x].start < guide.entries[(size_t) y].start; }); juce::String last;
        for (int i : order) { const auto& e = guide.entries[(size_t) i]; const auto head = sections ? e.section : e.track; if (head != last) { rows.push_back ({ -2, head }); last = head; } rows.push_back ({ i, {} }); }
        list.updateContent(); int pick = -1; if (ws.selection.size() == 1) for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i].entry >= 0 && guide.entries[(size_t) rows[(size_t) i].entry].clip == *ws.selection.begin()) pick = i; if (pick < 0) pick = juce::jlimit (0, juce::jmax (0, (int) rows.size() - 1), juce::jmax (0, list.getSelectedRow())); if (! rows.empty()) list.selectRow (pick); body.setSize (juce::jmax (60, viewport.getWidth() - 12), juce::jmax (20, paintEntry (nullptr, juce::jmax (60, viewport.getWidth() - 12)))); body.repaint(); list.repaint();
    }
    void GuidePage::selectedRowsChanged (int r)
    {
        viewport.setViewPosition (0, 0); body.setSize (juce::jmax (60, viewport.getWidth() - 12), juce::jmax (20, paintEntry (nullptr, juce::jmax (60, viewport.getWidth() - 12)))); body.repaint(); const bool on = juce::isPositiveAndBelow (r, getNumRows()) && rows[(size_t) r].entry >= 0; hear.setEnabled (on); show.setEnabled (on && guide.entries[(size_t) rows[(size_t) r].entry].clip.isNotEmpty());
        if (! updating && on) { const juce::ScopedValueSetter<bool> guard (updating, true); ws.select ({ guide.entries[(size_t) rows[(size_t) r].entry].clip }); }
    }
    static juce::Colour easeColour (Ease e, const Palette& p) { return e == Ease::exact ? p.statusPositive : e == Ease::rebuild ? p.accentPrimary : p.meterWarning; }
    void GuidePage::paintListBoxItem (int i, juce::Graphics& g, int w, int h, bool on)
    {
        if (! juce::isPositiveAndBelow (i, getNumRows())) return; const auto& p = paletteFor (*this); const auto& r = rows[(size_t) i]; juce::Rectangle<int> b (0, 0, w, h);
        if (r.entry == -2) { g.setColour (p.textMuted); g.setFont (captionFont (9.5f)); g.drawText (r.head.toUpperCase(), b.reduced (12, 4), juce::Justification::bottomLeft, true); return; }
        DjsPanel::paintListRow (g, b.toFloat(), p, on); if (r.entry < 0) { g.setColour (p.textPrimary); g.setFont (boldFont (12.5f)); g.drawText (r.head, b.reduced (12, 0), juce::Justification::centredLeft, true); return; }
        const auto& e = guide.entries[(size_t) r.entry]; auto t = b.reduced (12, 0); g.setColour (easeColour (e.ease, p)); g.fillEllipse (t.removeFromLeft (14).toFloat().withSizeKeepingCentre (7, 7).translated (-3, 0)); g.setColour (p.textPrimary); g.setFont (numericFont (11.5f)); g.drawText (e.where, t.removeFromLeft (juce::jmin (150, w * 40 / 100)), juce::Justification::centredLeft, true); g.setColour (e.clip.isEmpty() ? p.textMuted : p.textSecondary); g.setFont (bodyFont (12)); g.drawText (by.getSelectedIndex() == 1 ? e.track : e.title.fromFirstOccurrenceOf (" - ", false, false).isNotEmpty() ? e.title.fromFirstOccurrenceOf (" - ", false, false) : e.title, t, juce::Justification::centredLeft, true);
    }
    int GuidePage::paintEntry (juce::Graphics* g, int w)
    {
        const auto& p = paletteFor (*this); int y = 0; const auto say = [&] (const juce::String& t, juce::Font f, juce::Colour c, int x = 0, int after = 6) { y += paintText (g, t, f, c, x, y, w - x) + after; }; const int r = list.getSelectedRow(); if (! juce::isPositiveAndBelow (r, getNumRows())) return 0;
        const int entry = rows[(size_t) r].entry;
        if (entry < 0)
        {
            if (entry == -2) { say (rows[(size_t) r].head, boldFont (16), p.textPrimary); say ("Choose a step below it.", bodyFont (13), p.textSecondary); return y; }
            say ("Before you begin", boldFont (16), p.textPrimary, 0, 10); int n = 0; for (auto& t : guide.before) { if (g != nullptr) { g->setColour (p.accentPrimary); g->setFont (numericFont (13)); g->drawText (juce::String (++n), 0, y, 22, 18, juce::Justification::centredLeft, false); } say (t, bodyFont (13.5f), p.textPrimary, 28, 10); }
            y += 12; say ("How close you get", boldFont (13), p.textPrimary); for (auto e : { Ease::exact, Ease::rebuild, Ease::manual }) { if (g != nullptr) { g->setColour (easeColour (e, p)); g->fillEllipse (4, (float) y + 4, 8, 8); } say (e == Ease::exact ? "Exact: copy, move, cut. It sounds the same." : e == Ease::rebuild ? "With an effect of your DAW and the values given: close, not identical." : "By hand, or use the audio exported from here.", bodyFont (12.5f), p.textSecondary, 28, 6); } return y;
        }
        const auto& e = guide.entries[(size_t) entry]; say (e.track, boldFont (18), p.textPrimary, 0, 3); say (e.where + "   " + e.section, bodyFont (13), p.textSecondary, 0, 14);
        int n = 0; for (auto& l : e.lines) { if (g != nullptr) { g->setColour (easeColour (l.ease, p)); g->fillEllipse (2, (float) y + 1, 20, 20); g->setColour (p.backgroundPrimary); g->setFont (boldFont (12)); g->drawText (juce::String (n + 1), 2, y + 1, 20, 20, juce::Justification::centred, false); } ++n; const int from = y; say (l.text, bodyFont (14), p.textPrimary, 34, 2); say (easeName (l.ease), bodyFont (11.5f), easeColour (l.ease, p), 34, 12); y = juce::jmax (y, from + 34); } return y;
    }
    void GuidePage::resized()
    {
        panels.clear(); auto area = getLocalBounds(); auto r = panel (area.removeFromLeft (juce::jlimit (360, 520, area.getWidth() * 38 / 100)), "Steps"); by.setBounds (r.removeFromTop (28)); r.removeFromTop (8); list.setBounds (r); area.removeFromLeft (12); auto d = panel (area, "How to rebuild it"); auto foot = d.removeFromBottom (32); show.setBounds (foot.removeFromLeft (200)); foot.removeFromLeft (8); hear.setBounds (foot.removeFromLeft (90)); pdf.setBounds (foot.removeFromRight (150)); viewport.setBounds (d.withTrimmedBottom (10)); if (isVisible()) refresh();
    }
    void GuidePage::paint (juce::Graphics& g) { Page::paint (g); if (ws.arrangement() == nullptr) { g.setColour (paletteFor (*this).textMuted); g.setFont (bodyFont (13)); g.drawText ("There is nothing to rebuild yet: generate an arrangement first", viewport.getBounds(), juce::Justification::centred, true); } }

    // ---- ExportPage --------------------------------------------------------------------------------
    ExportPage::ExportPage (Workspace& w) : Page (w)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &master, &stems, &guide, &report, &bits, &run, &reveal }) addAndMakeVisible (c); for (auto* t : { &master, &stems, &guide }) t->setToggleState (true, juce::dontSendNotification); for (auto* t : { &master, &stems, &guide, &report }) t->onClick = [this] { refresh(); repaint(); }; bits.setSelectedIndex (1, juce::dontSendNotification); bits.onChange = [this] (int) { repaint(); };
        run.onClick = [this] { if (onExport) onExport (options()); }; reveal.onClick = [this] { if (! ws.exported.isEmpty()) ws.exported[0].revealToUser(); };
    }
    Workspace::ExportOptions ExportPage::options() const { Workspace::ExportOptions o; o.master = master.getToggleState(); o.stems = stems.getToggleState(); o.guide = guide.getToggleState(); o.report = report.getToggleState(); const int b[] { 16, 24, 32 }; o.bits = b[juce::jlimit (0, 2, bits.getSelectedIndex())]; return o; }
    void ExportPage::refresh() { const auto o = options(); run.setEnabled (ws.arrangement() != nullptr && (o.master || o.stems || o.guide || o.report)); bits.setEnabled (o.master || o.stems); reveal.setVisible (! ws.exported.isEmpty()); }
    void ExportPage::resized()
    {
        panels.clear(); auto area = getLocalBounds(); auto r = panel (area.removeFromLeft (juce::jmax (420, area.getWidth() / 2 - 6)), "What to export"); for (auto* t : { &master, &stems, &guide, &report }) { t->setBounds (r.removeFromTop (30)); r.removeFromTop (4); } r.removeFromTop (12); quality = r.removeFromTop (18); bits.setBounds (r.removeFromTop (30).withWidth (juce::jmin (380, r.getWidth()))); r.removeFromTop (16); run.setBounds (r.removeFromBottom (36).withWidth (200)); facts = r; area.removeFromLeft (12); result = panel (area, "Exported"); reveal.setBounds (result.removeFromBottom (32).withWidth (160));
    }
    void ExportPage::paint (juce::Graphics& g)
    {
        Page::paint (g); const auto& p = paletteFor (*this); g.setColour (p.textMuted); g.setFont (captionFont (9)); g.drawText ("AUDIO QUALITY, WAV " + number (ws.project->rate / 1000, std::fmod (ws.project->rate, 1000.0) > 0 ? 1 : 0) + " KHZ", quality, juce::Justification::centredLeft, false);
        if (auto* a = ws.arrangement()) { const auto o = options(); std::set<juce::String> lanes; for (auto& c : a->clips) lanes.insert (c.lane); const double bytes = a->beats (ws.project->beatsPerBar) * ws.project->framesPerBeat() * 2 * (o.bits / 8) * ((o.master ? 1 : 0) + (o.stems ? (double) lanes.size() : 0)); int y = facts.getY(); y += paintText (&g, a->name + ", " + DjsAnalysisStyle::timeText (a->beats (ws.project->beatsPerBar) * 60 / ws.project->bpm) + ", " + juce::String ((int) lanes.size()) + " tracks" + (bytes > 0 ? ", about " + juce::File::descriptionOfSizeInBytes ((juce::int64) bytes) : juce::String()), boldFont (13), p.textPrimary, facts.getX(), y, facts.getWidth()) + 8; juce::String note = "What you hear is what is written. The separate tracks, added together, give the whole mix exactly. Nothing is mastered: the loudest moment stops at " + number (ceilingDb) + " dB."; for (auto& [id, l] : ws.project->lanes) if (l.mute || l.solo) { note << "\n\nMute and solo count in the whole mix; the separate tracks are all written."; break; } paintText (&g, note, bodyFont (12), p.textSecondary, facts.getX(), y, facts.getWidth()); }
        auto r = result.withTrimmedBottom (10); if (ws.exported.isEmpty()) { g.setColour (p.textMuted); g.setFont (bodyFont (13)); g.drawText ("Nothing yet", r, juce::Justification::centred, false); return; }
        g.setColour (p.textMuted); g.setFont (bodyFont (11.5f)); const auto root = ws.exported[0].getParentDirectory().getFileName() == "Stems" ? ws.exported[0].getParentDirectory().getParentDirectory() : ws.exported[0].getParentDirectory(); g.drawText (root.getFileName(), r.removeFromTop (22), juce::Justification::centredLeft, true);
        for (auto& f : ws.exported) { if (r.getHeight() < 26) break; auto row = r.removeFromTop (26); g.setColour (p.borderSubtle); g.fillRect (row.withTop (row.getBottom() - 1)); g.setColour (p.statusPositive); g.fillEllipse (row.removeFromLeft (16).toFloat().withSizeKeepingCentre (6, 6)); g.setColour (p.textMuted); g.setFont (numericFont (11)); g.drawText (juce::File::descriptionOfSizeInBytes (f.getSize()), row.removeFromRight (80), juce::Justification::centredRight, false); g.setColour (p.textPrimary); g.setFont (bodyFont (12)); g.drawText (f.getRelativePathFrom (root), row, juce::Justification::centredLeft, true); }
    }
}
