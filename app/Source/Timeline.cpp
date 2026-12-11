#include "Timeline.h"

namespace arch::app
{
    using Rect = juce::Rectangle<float>;

    ArrangementView::ArrangementView (Workspace& w) : ws (w)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &canvas, &headers, &playhead, &bar }) addAndMakeVisible (c);
        Canvas::ZoomOptions o; o.zoomY = false; o.maxZoomX = 80; o.doubleClickResets = false; canvas.setZoomOptions (o);
        canvas.setBufferedToImage (true); canvas.onViewChanged = [this] (auto&) { playhead.repaint(); };
        canvas.setTitle ("Timeline"); headers.setTitle ("Tracks");
        bar.addListener (this); bar.setAutoHide (true);
        ws.add (this); refresh();
    }
    void ArrangementView::resized()
    {
        auto area = getLocalBounds(); headers.setBounds (area.removeFromLeft (headerWidth)); bar.setBounds (area.removeFromRight (9).withTrimmedTop (top));
        canvas.setBounds (area); playhead.setBounds (area); refresh();
    }
    void ArrangementView::paint (juce::Graphics& g) { g.fillAll (paletteFor (*this).backgroundInset); }
    void ArrangementView::refresh()
    {
        lanes.clear(); if (auto* a = ws.arrangement()) lanes = ws.project->laneOrder (*a);
        levels.resize (lanes.size(), 0.0f); const int view = juce::jmax (1, getHeight() - top), all = juce::jmax (1, (int) lanes.size() * rowHeight());
        scroll = juce::jlimit (0, juce::jmax (0, all - view), scroll);
        bar.setRangeLimits (0, all, juce::dontSendNotification); bar.setCurrentRange (scroll, view, juce::dontSendNotification); bar.setVisible (all > view);
        mixChanged(); headers.repaint(); playhead.repaint();
    }
    void ArrangementView::mixChanged()
    {
        peaks.assign (lanes.size(), 1e-4f);
        if (auto* a = ws.arrangement()) for (auto& c : a->clips) if (auto s = ws.soundOf (c.id)) for (size_t i = 0; i < lanes.size(); ++i) if (lanes[i] == c.lane) for (size_t k = 0; k < s->low.size(); ++k) peaks[i] = juce::jmax (peaks[i], -s->low[k], s->high[k]);
        canvas.repaint();
    }
    void ArrangementView::scrollBy (float d) { scroll += juce::roundToInt (d); refresh(); }

    // ---- places ------------------------------------------------------------------------------------
    float ArrangementView::xOf (double beat) const { return canvas.getView().toScreenX (beat / total(), canvas.getPlotArea()); }
    double ArrangementView::beatAt (float x) const { return juce::jlimit (0.0, total(), canvas.getView().toWorldX (x, canvas.getPlotArea()) * total()); }
    int ArrangementView::rowHeight() const { return juce::jlimit (34, 76, (getHeight() - top) / juce::jmax (1, (int) lanes.size())); }
    Rect ArrangementView::rowBounds (int i) const { return { 0.0f, (float) (top + i * rowHeight() - scroll), (float) canvas.getWidth(), (float) rowHeight() }; }
    int ArrangementView::laneAt (float y) const { if (y < top) return -1; const int i = ((int) y - top + scroll) / rowHeight(); return juce::isPositiveAndBelow (i, (int) lanes.size()) ? i : -1; }
    Rect ArrangementView::boundsOf (const Clip& c) const
    {
        int i = -1; for (int k = 0; k < (int) lanes.size(); ++k) if (lanes[(size_t) k] == c.lane) i = k;
        if (i < 0) return {};
        double from = c.start, to = c.end();
        if (dragged && ws.selection.contains (c.id)) { if (grab == Grab::move && ! copying) { from += shift; to += shift; } }
        if (dragged && c.id == grabbed) { if (grab == Grab::left) from = edge; if (grab == Grab::right) to = edge; }
        const auto r = rowBounds (i); return Rect::leftTopRightBottom (xOf (from), r.getY() + 2, juce::jmax (xOf (from) + 2, xOf (to) - 1), r.getBottom() - 2);
    }
    Rect ArrangementView::clipBounds (const juce::String& id) const { if (auto* a = ws.arrangement()) if (auto* c = a->clip (id)) return boundsOf (*c).translated ((float) canvas.getX(), 0); return {}; }
    const Clip* ArrangementView::clipAt (juce::Point<float> p, Grab* where) const
    {
        if (p.y < top || ws.arrangement() == nullptr) return nullptr;
        const Clip* found = nullptr; for (auto& c : ws.arrangement()->clips) if (boundsOf (c).contains (p)) found = &c;
        if (found != nullptr && where != nullptr)
        {
            const auto b = boundsOf (*found); const float grip = juce::jmin (7.0f, b.getWidth() / 4); *where = Grab::move;
            const double beat = total() * canvas.getView().x.getLength() / juce::jmax (1, canvas.getWidth());      // beats in a pixel
            const bool corner = p.y < b.getY() + 10 && b.getWidth() > 40;
            if (corner && std::abs (p.x - (b.getX() + (float) (found->fadeIn / beat))) < 8) *where = Grab::fadeIn; else if (corner && std::abs (p.x - (b.getRight() - (float) (found->fadeOut / beat))) < 8) *where = Grab::fadeOut;
            else if (p.x < b.getX() + grip) *where = Grab::left; else if (p.x > b.getRight() - grip) *where = Grab::right;
        }
        return found;
    }

    // ---- drawing -----------------------------------------------------------------------------------
    static void paintLock (juce::Graphics& g, Rect r) { g.fillRoundedRectangle (r.withTrimmedTop (r.getHeight() * 0.45f), 1); g.drawRoundedRectangle (r.withHeight (r.getHeight() * 0.8f).reduced (r.getWidth() * 0.2f, 0), r.getWidth() * 0.3f, 1.3f); }

    void ArrangementView::paintCanvas (juce::Graphics& g)
    {
        const auto& p = paletteFor (*this); const auto area = canvas.getLocalBounds().toFloat();
        g.fillAll (p.backgroundInset);
        auto* a = ws.arrangement(); if (a == nullptr) return;
        const int bpb = ws.project->beatsPerBar; const auto view = canvas.getView(); const double from = view.x.getStart() * total(), to = view.x.getEnd() * total();
        const double perBar = canvas.getWidth() / juce::jmax (1.0, (to - from) / bpb);

        // ---- rows, then bars
        {
            juce::Graphics::ScopedSaveState state (g); g.reduceClipRegion (canvas.getLocalBounds().withTrimmedTop (top));
            for (int i = 0; i < (int) lanes.size(); ++i) { const auto r = rowBounds (i); if (i % 2 == 0) { g.setColour (p.backgroundSecondary.withAlpha (0.55f)); g.fillRect (r); } g.setColour (p.borderSubtle.withAlpha (0.5f)); g.fillRect (r.withTop (r.getBottom() - 1)); }
        }
        int step = 1; while (perBar * step < 44) step *= 2; const int fine = perBar >= 60 ? 0 : juce::jmax (1, step / 4);
        for (int b = juce::jmax (0, (int) (from / bpb)); b <= (int) (to / bpb); ++b)
        {
            const float x = xOf (b * bpb);
            if (b % step == 0) { g.setColour (p.borderSubtle.withAlpha (0.75f)); g.fillRect (x, (float) (sectionsHeight + energyHeight), 1.0f, area.getHeight()); g.setColour (p.textMuted); g.setFont (numericFont (9.5f)); g.drawText (juce::String (b + 1), Rect (x + 4, (float) (sectionsHeight + energyHeight), 40, (float) barsHeight), juce::Justification::centredLeft, false); }
            else if (fine > 0 && b % fine == 0) { g.setColour (p.borderSubtle.withAlpha (0.3f)); g.fillRect (x, (float) top, 1.0f, area.getHeight()); }
            if (perBar >= 60) for (int k = 1; k < bpb; ++k) { g.setColour (p.borderSubtle.withAlpha (0.28f)); g.fillRect (xOf (b * bpb + k), (float) top, 1.0f, area.getHeight()); }
        }

        // ---- the time, in minutes and seconds
        {
            const double perSecond = canvas.getWidth() * ws.project->bpm / 60 / juce::jmax (0.001, to - from); int every = 600; for (int s : { 1, 2, 5, 10, 15, 30, 60, 120, 300 }) if (perSecond * s >= 46) { every = s; break; }
            const float y = (float) (sectionsHeight + energyHeight + barsHeight); g.setColour (p.borderSubtle.withAlpha (0.5f)); g.fillRect (0.0f, y, (float) canvas.getWidth(), 1.0f); g.setFont (numericFont (9));
            for (int s = (int) (from * 60 / ws.project->bpm) / every * every; s * ws.project->bpm / 60 <= juce::jmin (to, total()); s += every) { const float x = xOf (s * ws.project->bpm / 60); g.setColour (p.textMuted); g.fillRect (x, y, 1.0f, 4.0f); g.drawText (juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2), Rect (x + 4, y + 1, 44, (float) timeHeight - 1), juce::Justification::centredLeft, false); }
        }

        // ---- the loop
        if (! ws.loopRange.isEmpty()) { const float x0 = xOf (ws.loopRange.getStart()), x1 = xOf (ws.loopRange.getEnd()); g.setColour (p.accentPrimary.withAlpha (ws.loop ? 0.26f : 0.12f)); g.fillRect (x0, (float) (sectionsHeight + energyHeight), x1 - x0, (float) rulerHeight); g.setColour (p.accentPrimary.withAlpha (ws.loop ? 0.9f : 0.4f)); g.fillRect (x0, (float) (top - 2), x1 - x0, 2.0f); }

        // ---- sections
        for (auto& s : a->sections)
        {
            const auto c = sectionColour (s.type); const auto r = Rect::leftTopRightBottom (xOf (s.startBar * bpb) + 1, 2, xOf (s.endBar() * bpb) - 1, (float) sectionsHeight - 2); if (r.getRight() < 0 || r.getX() > area.getRight()) continue;
            const bool on = s.id == ws.selectedSection;
            g.setColour (c.withAlpha (on ? 0.5f : 0.24f)); g.fillRoundedRectangle (r, 3); g.setColour (c); g.fillRect (r.withWidth (3)); if (on) { g.setColour (p.textPrimary.withAlpha (0.8f)); g.drawRoundedRectangle (r.reduced (0.5f), 3, 1.2f); }
            auto t = r.reduced (9, 0).withLeft (juce::jmax (r.getX() + 9, 4.0f)); if (s.locked && t.getWidth() > 22) { g.setColour (p.textPrimary); paintLock (g, t.removeFromRight (9).withSizeKeepingCentre (9, 11)); t.removeFromRight (4); }
            g.setColour (p.textPrimary); g.setFont (boldFont (11.5f)); if (t.getWidth() > 18) g.drawText (s.title(), t, juce::Justification::centredLeft, true);
            g.setColour (c.withAlpha (0.28f)); g.fillRect (xOf (s.startBar * bpb), (float) top, 1.0f, area.getHeight());
            if (s.locked) { g.setColour (p.textPrimary.withAlpha (0.035f)); g.fillRect (Rect::leftTopRightBottom (r.getX(), (float) top, r.getRight(), area.getBottom())); }
        }

        // ---- energy: what was planned, what it became
        {
            const Rect e (0, (float) sectionsHeight + 4, area.getWidth(), (float) energyHeight - 8); const auto y = [&] (float v) { return e.getBottom() - juce::jlimit (0.0f, 1.0f, v) * e.getHeight(); };
            if (auto m = ws.mix(); m != nullptr && ! m->energy.empty())
            {
                juce::Path line; bool first = true; float lastX = 0;
                for (int b = 0; b < (int) m->energy.size(); ++b) { const float x = xOf ((b + 0.5) * bpb), v = y (m->energy[(size_t) b]); if (first) line.startNewSubPath (xOf (0), v); line.lineTo (x, v); first = false; lastX = xOf ((b + 1) * bpb); }
                line.lineTo (lastX, line.getCurrentPosition().y); juce::Path fill (line); fill.lineTo (lastX, e.getBottom()); fill.lineTo (xOf (0), e.getBottom()); fill.closeSubPath();
                g.setGradientFill (juce::ColourGradient (p.accentPrimary.withAlpha (0.42f), 0, e.getY(), p.accentPrimary.withAlpha (0.04f), 0, e.getBottom(), false)); g.fillPath (fill); g.setColour (p.accentPrimary); g.strokePath (line, juce::PathStrokeType (1.6f));
            }
            for (auto& s : a->sections) { g.setColour (p.textMuted.withAlpha (0.7f)); const float x0 = xOf (s.startBar * bpb), x1 = xOf (s.endBar() * bpb), v = y (s.energy); for (float x = x0 + 2; x < x1 - 2; x += 6) g.fillRect (x, v, juce::jmin (3.0f, x1 - 2 - x), 1.0f); }
        }

        // ---- clips
        juce::Graphics::ScopedSaveState state (g); g.reduceClipRegion (canvas.getLocalBounds().withTrimmedTop (top));
        for (auto& c : a->clips)
        {
            const auto r = boundsOf (c); if (r.isEmpty() || r.getRight() < 0 || r.getX() > area.getRight() || r.getBottom() < top || r.getY() > area.getBottom()) continue;
            const auto i = (size_t) laneAt (juce::jmax ((float) top, r.getCentreY())); paintClip (g, c, r, p, i < peaks.size() ? peaks[i] : 1.0f);
        }
        if (dragged && grab == Grab::move && copying) for (auto& c : a->clips) if (ws.selection.contains (c.id)) { const auto r = boundsOf (c).translated (xOf (c.start + shift) - xOf (c.start), 0); g.setColour (p.accentPrimary.withAlpha (0.35f)); g.fillRoundedRectangle (r, 3); g.setColour (p.accentPrimary); g.drawRoundedRectangle (r, 3, 1); }
    }

    void ArrangementView::paintClip (juce::Graphics& g, const Clip& c, Rect r, const Palette& p, float lanePeak)
    {
        const auto colour = sourceColour (*ws.project, c.lane); const bool on = ws.selection.contains (c.id); const float strength = c.muted ? 0.35f : 1.0f;
        g.setColour (colour.withAlpha ((on ? 0.36f : 0.20f) * strength)); g.fillRoundedRectangle (r, 3);
        const bool named = r.getHeight() > 30 && r.getWidth() > 26; auto wave = named ? r.withTrimmedTop (12) : r;
        if (const auto s = ws.soundOf (c.id); s != nullptr && ! s->low.empty() && r.getWidth() > 3)
        {
            // one column for each pixel: the highest and the lowest of the sound under it
            const float mid = wave.getCentreY(), half = wave.getHeight() * 0.47f / juce::jmax (1e-4f, lanePeak) * juce::Decibels::decibelsToGain (juce::jmin (0.0f, c.gainDb)); const double frames = c.length * ws.project->framesPerBeat() / r.getWidth(); const int pairs = (int) s->low.size(), loop = s->loop;
            const float x0 = juce::jmax (0.0f, std::floor (r.getX())), x1 = juce::jmin ((float) canvas.getWidth(), r.getRight()); juce::RectangleList<float> columns; columns.ensureStorageAllocated ((int) (x1 - x0) + 2);
            const double fadeIn = c.fadeIn / c.length * r.getWidth(), fadeOut = c.fadeOut / c.length * r.getWidth();
            for (float x = x0; x < x1; x += 1.0f)
            {
                double f0 = (x - r.getX()) * frames; if (f0 < 0) f0 = 0; double f1 = f0 + frames; float lo = 0, hi = 0;
                if (loop > 0) { if (f1 - f0 >= loop) { f0 = 0; f1 = loop; } else { const double k = std::floor (f0 / loop) * loop; f0 -= k; f1 -= k; } } else { f0 += s->preroll; f1 += s->preroll; }
                const int a = (int) (f0 / Rendered::peakStep), b = juce::jmax (a + 1, (int) (f1 / Rendered::peakStep));
                for (int k = a; k < b; ++k) { const int q = loop > 0 ? k % pairs : k; if (q >= pairs) break; lo = juce::jmin (lo, s->low[(size_t) q]); hi = juce::jmax (hi, s->high[(size_t) q]); }
                float shape = 1; const float d = x - r.getX(), e = r.getRight() - x; if (fadeIn > 1 && d < fadeIn) shape *= (float) (d / fadeIn); if (fadeOut > 1 && e < fadeOut) shape *= (float) (e / fadeOut);
                const float yTop = mid - hi * half * shape, h = juce::jmax (1.0f, (hi - lo) * half * shape); columns.addWithoutMerging ({ x, yTop, 1.0f, h });
            }
            g.setColour (colour.withAlpha (0.85f * strength)); g.saveState(); g.reduceClipRegion (r.toNearestInt()); g.fillRectList (columns); g.restoreState();
        }
        if (named)
        {
            auto t = r.withHeight (13).reduced (5, 0).withLeft (juce::jmax (r.getX() + 5, 3.0f)); g.setColour (colour.withAlpha ((on ? 0.6f : 0.32f) * strength)); g.fillRoundedRectangle (r.withHeight (13), 3);
            int changes = 0; for (auto& x : c.chain) changes += x.enabled && x.op != Op::repeat;
            if (t.getWidth() > 60) for (int k = 0; k < juce::jmin (4, changes); ++k) { g.setColour (p.textPrimary.withAlpha (0.8f * strength)); g.fillEllipse (t.removeFromRight (6).withSizeKeepingCentre (3.5f, 3.5f)); }
            g.setColour (p.textPrimary.withAlpha (strength)); g.setFont (bodyFont (9.5f)); juce::String text = c.name.fromFirstOccurrenceOf (" - ", false, false); if (text.isEmpty() || ws.project->arrangement()->sectionAt (c.start / ws.project->beatsPerBar) == nullptr) text = c.name; if (c.muted) text = "Muted - " + text;
            g.drawText (text, t, juce::Justification::centredLeft, true);
        }
        if (c.manual) { g.setColour (p.accentSecondary); juce::Path q; q.addTriangle (r.getRight(), r.getBottom(), r.getRight() - 6, r.getBottom(), r.getRight(), r.getBottom() - 6); g.fillPath (q); }
        g.setColour (on ? p.textPrimary : colour.withAlpha (0.55f * strength)); g.drawRoundedRectangle (r.reduced (0.5f), 3, on ? 1.5f : 0.8f);
        if (on && r.getWidth() > 40) for (bool in : { true, false }) { const float w = (float) ((in ? c.fadeIn : c.fadeOut) / c.length) * r.getWidth(), x = in ? r.getX() + w : r.getRight() - w; g.setColour (p.textPrimary.withAlpha (0.7f)); g.drawLine (in ? r.getX() : r.getRight(), r.getBottom(), x, r.getY(), w > 1 ? 1.0f : 0.0f); g.fillEllipse (Rect (7, 7).withCentre ({ x + (in ? 4.0f : -4.0f), r.getY() + 5 })); }
    }

    void ArrangementView::paintHeaders (juce::Graphics& g)
    {
        const auto& p = paletteFor (*this); g.fillAll (p.backgroundPanel); g.setColour (p.borderSubtle); g.fillRect (headers.getWidth() - 1, 0, 1, headers.getHeight());
        g.setColour (p.textMuted); g.setFont (captionFont (9)); g.drawText ("SECTIONS", 12, 0, 120, sectionsHeight, juce::Justification::centredLeft, false); g.drawText ("ENERGY", 12, sectionsHeight, 120, energyHeight, juce::Justification::centredLeft, false); g.drawText ("BARS", 12, sectionsHeight + energyHeight, 120, barsHeight, juce::Justification::centredLeft, false); g.drawText ("TIME", 12, sectionsHeight + energyHeight + barsHeight, 120, timeHeight, juce::Justification::centredLeft, false);
        juce::Graphics::ScopedSaveState state (g); g.reduceClipRegion (headers.getLocalBounds().withTrimmedTop (top));
        for (int i = 0; i < (int) lanes.size(); ++i)
        {
            const auto& id = lanes[(size_t) i]; auto r = rowBounds (i).withWidth ((float) headerWidth - 1); const auto it = ws.project->lanes.find (id); const Lane lane = it != ws.project->lanes.end() ? it->second : Lane { id };
            g.setColour (p.borderSubtle); g.fillRect (r.withTop (r.getBottom() - 1)); g.setColour (sourceColour (*ws.project, id)); g.fillRect (r.withWidth (4).reduced (0, 2));
            auto buttons = r.withTrimmedLeft (r.getWidth() - 52).withHeight (18).translated (0, 5);
            for (bool solo : { false, true }) { auto b = buttons.removeFromLeft (22); buttons.removeFromLeft (4); const bool on = solo ? lane.solo : lane.mute; g.setColour (on ? (solo ? p.meterWarning : p.meterClipping) : p.surfaceControl); g.fillRoundedRectangle (b, 3); g.setColour (on ? p.backgroundPrimary : p.textSecondary); g.setFont (boldFont (10)); g.drawText (solo ? "S" : "M", b, juce::Justification::centred, false); }
            g.setColour (lane.mute ? p.textDisabled : p.textPrimary); g.setFont (boldFont (11.5f)); g.drawText (ws.project->laneName (id), r.withTrimmedLeft (12).withTrimmedRight (58).withHeight (26), juce::Justification::centredLeft, true);
            // the level: a slider and, under it, what is playing
            const auto track = Rect (r.getX() + 12, r.getBottom() - 9, r.getWidth() - 62, 3); g.setColour (p.meterInactive); g.fillRoundedRectangle (track, 1.5f);
            const float v = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (levels[(size_t) i], -60.0f) + 48.0f) / 48.0f); if (v > 0.01f) { g.setColour (levels[(size_t) i] > 0.97f ? p.meterWarning : p.meterNormal); g.fillRoundedRectangle (track.withWidth (track.getWidth() * v), 1.5f); }
            const float pos = juce::jlimit (0.0f, 1.0f, (lane.gainDb + 36) / 42); g.setColour (p.controlThumb); g.fillRoundedRectangle (Rect (3, 9).withCentre ({ track.getX() + track.getWidth() * pos, track.getCentreY() }), 1.5f);
            g.setColour (p.textMuted); g.setFont (numericFont (9)); g.drawText (lane.gainDb > 0.05f ? "+" + number (lane.gainDb) : number (lane.gainDb), Rect (r.getRight() - 48, r.getBottom() - 15, 42, 12), juce::Justification::centredRight, false);
        }
    }

    void ArrangementView::paintPlayhead (juce::Graphics& g)
    {
        if (ws.arrangement() == nullptr || ws.auditioned().isNotEmpty()) return;
        const float x = xOf (ws.beat()); lastX = x; const auto& p = paletteFor (*this);
        g.setColour (p.textPrimary); g.fillRect (x - 0.75f, (float) (top - rulerHeight), 1.5f, (float) getHeight()); juce::Path t; t.addTriangle (x - 5, (float) (top - rulerHeight), x + 5, (float) (top - rulerHeight), x, (float) (top - rulerHeight) + 8); g.fillPath (t);
    }
    void ArrangementView::stripAt (float x) { playhead.repaint (juce::roundToInt (x) - 8, 0, 16, getHeight()); }
    void ArrangementView::playheadMoved()
    {
        if (! isShowing() && ! isVisible()) return;
        const float x = xOf (ws.beat()); stripAt (lastX); stripAt (x);
        if (ws.player.isPlaying() && ws.auditioned().isEmpty() && canvas.getView().isZoomed() && grab == Grab::none && (x > (float) canvas.getWidth() * 0.96f || x < 0)) { auto v = canvas.getView(); const double at = ws.beat() / total(); v.x = juce::Range<double> (0, 1).constrainRange (juce::Range<double> (at - v.x.getLength() * 0.05, at + v.x.getLength() * 0.95)); canvas.setView (v); }
        if (auto m = ws.mix())
            for (size_t i = 0; i < lanes.size(); ++i) { float now = 0; for (int k = 0; k < (int) m->lanes.size(); ++k) if (m->lanes[(size_t) k].lane == lanes[i]) now = ws.player.takeLanePeak (k); const float v = ws.player.isPlaying() ? juce::jmax (now, levels[i] * 0.86f) : 0; if (std::abs (v - levels[i]) > 1e-4f) { levels[i] = v; const auto r = rowBounds ((int) i); headers.repaint (0, (int) r.getBottom() - 16, headerWidth, 16); } }
    }

    // ---- the mouse ---------------------------------------------------------------------------------
    void ArrangementView::move (const juce::MouseEvent& e)
    {
        Grab w = Grab::none; tip = {}; auto cursor = juce::MouseCursor::NormalCursor;
        if (const auto* c = clipAt (e.position, &w)) { tip = c->name + (c->purpose.isNotEmpty() ? "\n" + c->purpose : juce::String()); for (auto& t : c->chain) if (t.enabled && t.op != Op::repeat) tip << "\n- " << t.text(); cursor = w == Grab::left || w == Grab::right ? juce::MouseCursor::LeftRightResizeCursor : w == Grab::move ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor; }
        else if (e.position.y < sectionsHeight) { if (auto* a = ws.arrangement()) if (auto* s = a->sectionAt (beatAt (e.position.x) / ws.project->beatsPerBar)) tip = s->title() + ": bars " + juce::String (s->startBar + 1) + " - " + juce::String (s->endBar()) + (s->locked ? ", locked" : ""); cursor = juce::MouseCursor::PointingHandCursor; }
        else if (e.position.y < top) { tip = e.position.y < sectionsHeight + energyHeight ? "The energy of each bar. Dashes: what was planned" : "Click to move there, drag to choose what to loop"; cursor = juce::MouseCursor::IBeamCursor; }
        canvas.setMouseCursor (cursor);
    }
    void ArrangementView::down (const juce::MouseEvent& e)
    {
        auto* a = ws.arrangement(); grab = Grab::none; dragged = false; copying = e.mods.isAltDown(); shift = 0; if (a == nullptr) return;
        const double beat = beatAt (e.position.x); grabBeat = beat;
        if (e.position.y < sectionsHeight) { if (auto* s = a->sectionAt (beat / ws.project->beatsPerBar)) { const auto id = s->id; ws.select ({}, id); if (e.mods.isPopupMenu()) sectionMenu (id); } grab = Grab::section; return; }
        if (e.position.y < top) { grab = Grab::seek; ws.seekBeat (ws.snap (beat) > beat + ws.grid * 0.5 ? beat : ws.grid > 0 ? std::floor (beat / ws.grid) * ws.grid : beat); return; }
        Grab w = Grab::none;
        if (const auto* c = clipAt (e.position, &w))
        {
            const auto id = c->id; grabbed = id; edge = w == Grab::left ? c->start : c->end();
            if (e.mods.isPopupMenu()) { if (! ws.selection.contains (id)) ws.select ({ id }); return clipMenu (id, beat); }
            if (e.mods.isShiftDown() || e.mods.isCommandDown()) { auto s = ws.selection; if (s.contains (id)) s.erase (id); else s.insert (id); ws.select (s); } else if (! ws.selection.contains (id)) ws.select ({ id });
            grab = w; return;
        }
        if (e.mods.isPopupMenu()) { if (const int i = laneAt (e.position.y); i >= 0) laneMenu (lanes[(size_t) i], beat); return; }
        grab = Grab::pan; canvas.DjsZoomableGraph::mouseDown (e);
    }
    void ArrangementView::drag (const juce::MouseEvent& e)
    {
        if (grab == Grab::none || grab == Grab::section || ws.busy()) return;
        if (grab == Grab::pan) { canvas.DjsZoomableGraph::mouseDrag (e); return; }
        if (! dragged && e.getDistanceFromDragStart() < 4) return;
        dragged = true; const double beat = beatAt (e.position.x); const bool free = e.mods.isCommandDown(); const auto snap = [&] (double b) { return free ? b : ws.snap (b); };
        if (grab == Grab::seek) { grab = Grab::loop; }
        if (grab == Grab::loop) { const double g = juce::jmax (1.0, ws.grid), lo = std::floor (juce::jmin (grabBeat, beat) / g) * g, hi = std::ceil (juce::jmax (grabBeat, beat) / g) * g; ws.setLoopRange ({ lo, juce::jmax (hi, lo + g) }); if (! ws.loop) ws.setLoop (true); return; }
        const auto* c = ws.arrangement()->clip (grabbed); if (c == nullptr) return;
        if (grab == Grab::move) { double first = 1e9; for (auto& id : ws.selection) if (auto* x = ws.arrangement()->clip (id)) first = juce::jmin (first, x->start); shift = snap (first + beat - grabBeat) - first; if (first + shift < 0) shift = -first; copying = e.mods.isAltDown(); }
        else if (grab == Grab::left) edge = juce::jlimit (0.0, c->end() - 0.25, snap (c->start + beat - grabBeat)); else if (grab == Grab::right) edge = juce::jmax (c->start + 0.25, snap (c->end() + beat - grabBeat));
        else { const bool in = grab == Grab::fadeIn; const double v = juce::jlimit (0.0, c->length, in ? beat - c->start : c->end() - beat); ws.editClip (grabbed, in ? "Fade in" : "Fade out", [in, v] (Clip& x) { (in ? x.fadeIn : x.fadeOut) = v < 0.1 ? 0 : v; }, "fade" + grabbed); }
        canvas.repaint();
    }
    void ArrangementView::up (const juce::MouseEvent& e)
    {
        const auto g = grab; const bool was = dragged; grab = Grab::none; dragged = false;
        if (g == Grab::pan) { canvas.DjsZoomableGraph::mouseUp (e); if (e.getDistanceFromDragStart() < 4) ws.select ({}); return; }
        if (! was || ws.busy()) { if (g == Grab::move && ! was && ! e.mods.isAnyModifierKeyDown() && ws.selection.size() > 1) ws.select ({ grabbed }); canvas.repaint(); return; }
        if (g == Grab::move && std::abs (shift) > 1e-6) ws.moveClips (ws.selection, shift, copying);
        else if (g == Grab::left) { if (auto* c = ws.arrangement()->clip (grabbed)) ws.resizeClip (grabbed, edge, c->end()); } else if (g == Grab::right) { if (auto* c = ws.arrangement()->clip (grabbed)) ws.resizeClip (grabbed, c->start, edge); }
        canvas.repaint();
    }
    void ArrangementView::doubleClick (const juce::MouseEvent& e)
    {
        if (e.position.y < sectionsHeight) { if (auto* a = ws.arrangement()) if (auto* s = a->sectionAt (beatAt (e.position.x) / ws.project->beatsPerBar)) { ws.setLoopRange ({ (double) s->startBar * ws.project->beatsPerBar, (double) s->endBar() * ws.project->beatsPerBar }); ws.setLoop (true); } return; }
        if (clipAt (e.position) != nullptr) { if (onEditClip) onEditClip(); }
        else if (const int i = laneAt (e.position.y); i >= 0 && ws.project->source (lanes[(size_t) i]) != nullptr) ws.addClip (lanes[(size_t) i], beatAt (e.position.x));
    }
    void ArrangementView::clipMenu (const juce::String& id, double beat)
    {
        const auto* c = ws.arrangement()->clip (id); if (c == nullptr) return; const bool one = ws.selection.size() == 1;
        juce::PopupMenu m; m.addItem (1, "Split here", one); m.addItem (2, "Duplicate"); m.addItem (3, c->muted ? "Hear it again" : "Mute"); m.addItem (4, "Replace with a variant", one); m.addSeparator(); m.addItem (5, "Loop it", one); m.addSeparator(); m.addItem (6, "Delete");
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer (this), id, beat] (int r)
        {
            if (safe == nullptr) return; auto& w = safe->ws; auto* k = w.arrangement() != nullptr ? w.arrangement()->clip (id) : nullptr; if (k == nullptr) return;
            if (r == 1) w.splitClip (id, w.snap (beat)); if (r == 2) w.duplicateClips (w.selection); if (r == 3) { const bool on = ! k->muted; w.editClip (id, on ? "Mute" : "Unmute", [on] (Clip& x) { x.muted = on; }); } if (r == 4) w.replaceWithVariant (id); if (r == 5) { w.setLoopRange ({ k->start, k->end() }); w.setLoop (true); } if (r == 6) w.deleteClips (w.selection);
        });
    }
    void ArrangementView::laneMenu (const juce::String& id, double beat)
    {
        const bool real = ws.project->source (id) != nullptr; const auto name = ws.project->laneName (id); juce::PopupMenu m; if (beat >= 0) { m.addItem (1, "Put " + name + " here", real); m.addSeparator(); } m.addItem (2, "Generate " + name + " again"); m.addItem (3, "Remove " + name + " from this version"); m.addSeparator(); m.addItem (4, "Level back to 0 dB");
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer (this), id, beat] (int r) { if (safe == nullptr) return; auto& w = safe->ws; if (r == 1) w.addClip (id, beat); if (r == 2) w.regenerate ({ {}, id }); if (r == 3) w.removeLane (id); if (r == 4) w.editLane (id, "Level", [] (Lane& l) { l.gainDb = 0; }); });
    }
    void ArrangementView::sectionMenu (const juce::String& id)
    {
        const auto* s = ws.section(); if (s == nullptr) return; juce::PopupMenu m; m.addItem (1, "Generate this section again", ! s->locked); m.addItem (2, s->locked ? "Unlock" : "Lock"); m.addSeparator(); m.addItem (3, "Loop it"); m.addItem (4, "Duplicate"); m.addItem (5, "Remove");
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer (this), id] (int r)
        {
            if (safe == nullptr) return; auto& w = safe->ws; const auto* x = w.section(); if (x == nullptr) return; const int bpb = w.project->beatsPerBar;
            if (r == 1) w.regenerate ({ id, {} }); if (r == 2) { const bool on = ! x->locked; w.editSection (id, on ? "Lock" : "Unlock", [on] (Section& q) { q.locked = on; }); } if (r == 3) { w.setLoopRange ({ (double) x->startBar * bpb, (double) x->endBar() * bpb }); w.setLoop (true); } if (r == 4) w.duplicateSection (id); if (r == 5) w.removeSection (id);
        });
    }
    void ArrangementView::headerDown (const juce::MouseEvent& e)
    {
        headLane = -1; const int i = laneAt (e.position.y); if (i < 0) return; const auto& id = lanes[(size_t) i]; const auto r = rowBounds (i);
        if (e.mods.isPopupMenu()) return laneMenu (id, -1);
        const float bx = (float) headerWidth - 1 - 52;
        if (e.position.y < r.getY() + 26 && e.position.x >= bx) { const bool solo = e.position.x >= bx + 25; ws.editLane (id, solo ? "Solo" : "Mute", [solo] (Lane& l) { (solo ? l.solo : l.mute) ^= true; }); return; }
        if (e.position.y > r.getBottom() - 18) { headLane = i; headerDrag (e); }
    }
    void ArrangementView::headerDrag (const juce::MouseEvent& e)
    {
        if (! juce::isPositiveAndBelow (headLane, (int) lanes.size())) return;
        const float db = juce::jlimit (-36.0f, 6.0f, (e.position.x - 12) / (float) (headerWidth - 63) * 42 - 36); const float v = std::abs (db) < 0.8f ? 0.0f : std::round (db * 2) / 2; const auto id = lanes[(size_t) headLane]; ws.editLane (id, "Level", [v] (Lane& l) { l.gainDb = v; }, "gain" + id);
    }
    void ArrangementView::headerReset (const juce::MouseEvent& e) { if (const int i = laneAt (e.position.y); i >= 0 && e.position.y > rowBounds (i).getBottom() - 18) ws.editLane (lanes[(size_t) i], "Level", [] (Lane& l) { l.gainDb = 0; }); }
}
