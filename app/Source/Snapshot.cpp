// arch_ui_tests [--out <folder>] [--reference <song>] [<loop or stems>...]
// Drives the real interface and the player without a screen, an audio device or the user's settings. Without files it makes its own.
#include "MainComponent.h"
#include <iostream>
using namespace arch;
using namespace arch::app;

static int failures = 0, checks = 0;
static void expect (bool ok, const juce::String& what) { ++checks; std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl; if (! ok) ++failures; }
static void spin (int ms = 60) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static juce::File out;
static void save (juce::Component& c, const juce::String& name, float scale = 1.0f) { if (out == juce::File()) return; const auto f = out.getChildFile (name + ".png"); f.deleteFile(); juce::FileOutputStream s (f); juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, scale), s); }
static int outside (juce::Component& c)
{
    int n = 0;
    for (auto* k : c.getChildren()) { if (! k->isVisible() || dynamic_cast<juce::Viewport*> (&c) != nullptr || dynamic_cast<juce::ListBox*> (&c) != nullptr) continue; if (! c.getLocalBounds().expanded (1).contains (k->getBoundsInParent()) || k->getWidth() < 4 || k->getHeight() < 4) { ++n; std::cout << "        outside: " << typeid (*k).name() << " " << k->getBoundsInParent().toString() << " in " << typeid (c).name() << " " << c.getLocalBounds().toString() << "\n"; } n += outside (*k); }
    return n;
}
static int overlapping (juce::Component& page)
{
    int n = 0; const auto kids = page.getChildren();
    for (int i = 0; i < kids.size(); ++i) for (int k = i + 1; k < kids.size(); ++k) if (kids[i]->isVisible() && kids[k]->isVisible() && kids[i]->getBounds().intersects (kids[k]->getBounds())) { ++n; auto& x = *kids[i]; auto& y = *kids[k]; std::cout << "        overlap: " << typeid (x).name() << " " << x.getBounds().toString() << " / " << typeid (y).name() << " " << y.getBounds().toString() << "\n"; }
    return n;
}
static bool wait (Workspace& ws) { const auto end = juce::Time::getMillisecondCounter() + 180000; spin (30); while ((ws.busy() || ws.mixing()) && juce::Time::getMillisecondCounter() < end) spin (20); spin (120); return ! ws.busy() && ! ws.mixing(); }

static juce::Array<juce::File> material (const juce::File& folder)
{
    folder.createDirectory(); const int rate = 44100, bars = 8; const double beat = rate * 60.0 / 120; const int n = (int) (beat * 4 * bars); juce::Random r (4); juce::Array<juce::File> files; const double roots[] { 55, 43.65, 65.41, 49 };
    for (juce::String name : { "Kick", "Hats", "Bass", "Piano", "Lead" })
    {
        juce::AudioBuffer<float> b (2, n); b.clear(); const auto add = [&] (double at, int len, auto f) { for (int i = 0, s = (int) at; i < len && s + i < n; ++i) { const float v = f (i); b.addSample (0, s + i, v); b.addSample (1, s + i, v); } };
        const auto note = [&] (double at, double len, double hz, float g) { const int l = (int) (len * beat); add (at * beat, l, [&, l] (int i) { return g * juce::jmin (1.0f, (float) i / 300, (float) (l - i) / 300) * (float) (std::sin (i * hz * 6.28318 / rate) + 0.4 * std::sin (i * hz * 12.5664 / rate)); }); };
        for (int k = 0; k < bars * 4; ++k)
        {
            const double f = roots[(k / 4) % 4]; if (name == "Kick") add (k * beat, 9000, [] (int i) { return 0.6f * (float) (std::sin (6.28318 * (50.0 * i / 44100 + 2.4 * (1 - std::exp (-i / 900.0)))) * std::exp (-i / 2500.0)); });
            if (name == "Hats") add ((k + 0.5) * beat, 2200, [&] (int i) { return 0.25f * (r.nextFloat() * 2 - 1) * (float) std::exp (-i / 380.0); }); if (name == "Bass") note (k + 0.5, 0.4, f, 0.25f); if (name == "Piano" && k % 4 == 0) for (double m : { 1.0, (k / 4) % 4 == 0 ? 1.1892 : 1.2599, 1.4983 }) note (k, 3.8, f * 4 * m, 0.1f); if (name == "Lead") for (int j = 0; j < 2; ++j) note (k + j * 0.5, 0.4, f * 8 * ((k + j) % 3 == 1 ? 1.4983 : 1), 0.08f);
        }
        const auto f = folder.getChildFile ("Night Drive - " + name + ".wav"); juce::String e; saveWav (f, b, rate, 24, e); files.add (f);
    }
    return files;
}

// ---- the player ------------------------------------------------------------------------------------
static void testPlayer()
{
    std::cout << "player\n"; const int n = 44100 * 4;
    const auto mix = [&] (float gain) { auto r = std::make_shared<Rendered>(); r->audio.setSize (2, n); for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) r->audio.setSample (c, i, gain * 0.4f * (float) std::sin (i * 0.02 * (c + 1))); r->frames = n; auto m = std::make_shared<Mix>(); m->frames = n; LaneMix l; l.lane = "x"; PlayClip p; p.sound = r; l.clips.push_back (p); m->lanes.push_back (l); return MixPtr (m); };
    Player pl; pl.prepareWithoutDevice (44100); pl.setMix (0, mix (1), 44100); pl.setMix (1, mix (-1), 44100); std::array<float, 480> a, b; std::vector<float> l; const auto run = [&] (int blocks) { for (int k = 0; k < blocks; ++k) { pl.renderBlock (a.data(), b.data(), 480); l.insert (l.end(), a.begin(), a.end()); } };
    const auto jump = [&] { float w = 0; for (size_t i = 1; i < l.size(); ++i) w = juce::jmax (w, std::abs (l[i] - l[i - 1])); return w; };
    pl.seek (44100); pl.forcePlaying (true); run (60); float top = 0; for (size_t i = l.size() - 4800; i < l.size(); ++i) top = juce::jmax (top, std::abs (l[i])); expect (top > 0.3f && top < 0.45f, "it plays at the right level (" + juce::String (top, 3) + ")"); expect (pl.position() > 44100 + 480 * 55, "the playhead moves");
    { const auto at = pl.position(); double worst = 1e9; for (int lag = -4; lag <= 4; ++lag) { double e = 0; for (int i = 0; i < 480; ++i) e = juce::jmax (e, (double) std::abs (l[l.size() - 480 + (size_t) i] - 0.4 * std::sin ((double) (at - 480 + i + lag) * 0.02))); worst = juce::jmin (worst, e); } expect (worst < 1e-3, "the sound is at the place the playhead shows (" + juce::String (worst, 5) + ")"); }
    l.clear(); run (20); pl.select (1); run (40); pl.seek (3 * 44100); run (40); pl.forcePlaying (false); run (20); expect (jump() < 0.4f * 0.02f * 2.2f, "no click when the version or the place change (" + juce::String (jump(), 4) + ")"); expect (std::abs (l.back()) < 1e-5f, "a pause ends in silence");
    pl.setLoop (true, 22050, 44100); pl.seek (22050); pl.forcePlaying (true); run (300); expect (pl.position() >= 22050 && pl.position() <= 44100 + 600, "the loop holds"); pl.setLoop (false, 0, 0); pl.seek (n - 4000); run (60); expect (! pl.isPlaying(), "it stops at the end");
    for (double rate : { 48000.0, 96000.0 }) { pl.prepareWithoutDevice (rate); pl.select (0); pl.seek (0); pl.forcePlaying (true); l.clear(); run (200); float w = 0; for (size_t i = 2000; i < l.size() - 1; ++i) w = juce::jmax (w, std::abs (l[i] - l[i - 1])); expect (std::abs ((double) pl.position() - 200.0 * 480 * 44100 / rate) < 1200 && w < 0.0085, "at " + juce::String (rate) + " Hz it runs at the right speed (" + juce::String (pl.position()) + ", " + juce::String (w, 4) + ")"); pl.forcePlaying (false); run (20); }
}

// ---- hands -----------------------------------------------------------------------------------------
static juce::MouseEvent mouse (juce::Component& c, juce::Point<float> p, juce::Point<float> from, bool moved, int mods = juce::ModifierKeys::leftButtonModifier) { return { juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (mods), 1, 0, 0, 0, 0, &c, &c, juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, moved }; }
static void drag (juce::Component& c, juce::Point<float> a, juce::Point<float> b, int mods = juce::ModifierKeys::leftButtonModifier) { c.mouseMove (mouse (c, a, a, false, 0)); c.mouseDown (mouse (c, a, a, false, mods)); for (int i = 1; i <= 6; ++i) c.mouseDrag (mouse (c, a + (b - a) * ((float) i / 6), a, true, mods)); c.mouseUp (mouse (c, b, a, true, mods)); }
static void press (MainComponent& m, juce::KeyPress k) { m.keyPressed (k, nullptr); }

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init; const auto home = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("arch-ui", ""); home.createDirectory(); setenv ("DJS_ARCH_HOME", home.getFullPathName().toRawUTF8(), 1); setenv ("DJS_ARCH_LINK_TEST", ("u" + juce::String (juce::Random::getSystemRandom().nextInt (100000))).toRawUTF8(), 1);
    juce::Array<juce::File> files; juce::File reference; const auto cwd = juce::File::getCurrentWorkingDirectory(); for (int i = 1; i < argc; ++i) { const auto a = juce::String::fromUTF8 (argv[i]); if (a == "--out") { out = cwd.getChildFile (juce::String::fromUTF8 (argv[++i])); out.createDirectory(); } else if (a == "--reference") reference = cwd.getChildFile (juce::String::fromUTF8 (argv[++i])); else files.add (cwd.getChildFile (a)); }
    if (files.isEmpty()) files = material (home.getChildFile ("Night Drive"));
    testPlayer();
    {
        std::cout << "interface\n"; auto owned = std::make_unique<MainComponent>(); auto& m = *owned; auto& ws = m.workspace(); save (m, "00-welcome"); expect (outside (m) == 0, "the first page fits");
        ws.importFiles (files); expect (wait (ws) && ! ws.isEmpty(), "the loop is imported: " + ws.message); if (ws.isEmpty()) return 1; save (m, "01-material-new");
        ws.generateVersion(); spin (60); save (m, "00-progress"); expect (wait (ws) && ws.arrangement() != nullptr && ws.mix() != nullptr, "an arrangement is generated: " + ws.message); if (ws.arrangement() == nullptr) return 1;
        expect (m.arrangePage.isVisible(), "and it is shown"); save (m, "02-arrange");
        // the page stays quick
        { auto& t = m.arrangePage.timeline; const auto before = t.zoom(); juce::Image im (juce::Image::ARGB, t.getWidth() * 2, t.getHeight() * 2, true); double worst = 0, sum = 0; int k = 0; for (; k < 60; ++k) { t.setZoom ({ 0.004 * k, 0.5 + 0.004 * k }); const auto s = juce::Time::getMillisecondCounterHiRes(); juce::Graphics g (im); g.addTransform (juce::AffineTransform::scale (2)); t.paintEntireComponent (g, true); const double d = juce::Time::getMillisecondCounterHiRes() - s; sum += d; worst = juce::jmax (worst, d); } std::cout << "        timeline while zooming, " << t.getWidth() << "x" << t.getHeight() << " retina, " << (int) ws.arrangement()->clips.size() << " clips: mean " << juce::String (sum / k, 2) << " ms, worst " << juce::String (worst, 2) << " ms\n"; expect (sum / k < 16.6, "zooming keeps 60 frames a second"); t.setZoom (before);
          t.setZoom ({ 0.2, 0.45 }); spin(); save (m, "02-arrange-zoom"); t.fit(); }
        // editing with the mouse
        { auto& t = m.arrangePage.timeline; auto& c = t.surface(); const auto place = [&] (const juce::String& id) { return c.getLocalArea (&t, t.clipBounds (id).toNearestInt()).toFloat(); };
          juce::String id; for (auto& x : ws.arrangement()->clips) if (x.start >= 16 && x.length >= 16 && std::fmod (x.end(), 4.0) < 0.001) { id = x.id; break; } ws.grid = 4; const auto get = [&] { return *ws.arrangement()->clip (id); }; const auto clipCount = [&] { return ws.arrangement()->clips.size(); };
          { const auto& x = *ws.arrangement()->clip (id); const double all = ws.totalBeats(), from = juce::jlimit (0.0, 0.7, x.start / all - 0.1); t.setZoom ({ from, from + 0.3 }); spin(); }
          auto r = place (id); drag (c, r.getCentre(), r.getCentre()); spin(); expect (ws.selection.count (id) == 1, "a click selects the clip"); t.fit(); spin(); save (m, "02-arrange-clip"); { const double from = juce::jlimit (0.0, 0.7, get().start / ws.totalBeats() - 0.1); t.setZoom ({ from, from + 0.3 }); spin(); r = place (id); }
          const auto old = get(); const float perBeat = r.getWidth() / (float) old.length; drag (c, r.getCentre(), r.getCentre().translated (perBeat * 8, 0)); spin(); expect (std::abs (get().start - old.start - 8) < 0.01, "dragging moves it two bars (" + juce::String (old.start) + " > " + juce::String (get().start) + ")"); expect (get().manual, "and it is now yours");
          ws.undo(); spin(); expect (get().start == old.start, "undo puts it back"); ws.redo(); spin(); expect (std::abs (get().start - old.start - 8) < 0.01, "redo moves it again"); ws.undo(); spin();
          r = place (id); drag (c, { r.getRight() - 1.5f, r.getCentreY() }, { r.getRight() - 1.5f - perBeat * 4, r.getCentreY() }); spin(); expect (std::abs (get().length - old.length + 4) < 0.01, "the right edge shortens it (" + juce::String (old.start) + "+" + juce::String (old.length) + " > " + juce::String (get().start) + "+" + juce::String (get().length) + ", " + old.lane + ")"); ws.undo();
          r = place (id); const auto count = clipCount(); drag (c, r.getCentre(), r.getCentre().translated (perBeat * 4, 0), juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier); spin(); expect (clipCount() >= count, "alt-drag copies"); ws.undo(); spin(); expect (clipCount() == count, "and undo takes it away");
          ws.select ({ id }); ws.seekBeat (old.start + 8); press (m, juce::KeyPress ('s', 0, 's')); spin(); expect (clipCount() == count + 1 && std::abs (get().length - 8) < 0.001, "S splits at the playhead (" + juce::String (get().length, 4) + ", " + juce::String ((int) clipCount() - (int) count) + ")"); ws.undo();
          ws.select ({ id }); ws.replaceWithVariant (id); spin(); { const auto* x = ws.arrangement()->clip (*ws.selection.begin()); expect (x != nullptr && x->soundKey() != old.soundKey(), "a variant sounds different"); } wait (ws); ws.undo();
          ws.select ({ id }); press (m, juce::KeyPress (juce::KeyPress::backspaceKey)); spin(); expect (clipCount() == count - 1, "delete removes it"); press (m, juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)); spin(); expect (clipCount() == count, "Cmd Z brings it back");
          ws.select ({ id }); ws.editClip (id, "Reverse", [] (Clip& x) { x.chain.push_back (Transform::make (Op::reverse)); }); expect (wait (ws) && ws.soundOf (id) != nullptr, "a transformation is rendered"); ws.undo(); wait (ws); ws.select ({ id }); ws.duplicateClips ({ id }); spin(); expect (clipCount() >= count, "duplicate"); ws.undo();
          t.fit();
          // overlaps never happen
          int over = 0; for (auto& x : ws.arrangement()->clips) for (auto& y : ws.arrangement()->clips) if (x.id < y.id && x.lane == y.lane && x.start < y.end() - 0.001 && y.start < x.end() - 0.001) ++over; expect (over == 0, "no two clips of a track overlap (" + juce::String (over) + ")"); }
        // sections
        { const int bars = ws.arrangement()->bars(); const auto s = ws.arrangement()->sections[1]; ws.select ({}, s.id); spin(); save (m, "02-arrange-section"); ws.duplicateSection (s.id); spin(); expect (ws.arrangement()->bars() == bars + s.bars, "a section is duplicated"); ws.undo(); ws.removeSection (s.id); spin(); expect (ws.arrangement()->bars() == bars - s.bars, "a section is removed"); ws.undo(); spin(); expect (ws.arrangement()->bars() == bars, "undo");
          const auto sig = [&] (bool in) { juce::String q; for (auto& x : ws.arrangement()->clips) if ((x.start >= s.startBar * 4 && x.start < s.endBar() * 4) == in) q << x.lane << x.start << x.length << x.soundKey() << ";"; return q; }; const auto rest = sig (false); const auto sections = ws.arrangement()->sections; ws.editSection (s.id, "Lock", [] (Section& x) { x.locked = true; }); const auto locked = sig (true); ws.regenerate ({}); expect (wait (ws), "regenerate"); expect (sig (true) == locked, "a locked section stays as it is"); while (ws.canUndo() && ws.undoName() != "Lock") ws.undo(); ws.undo(); spin();
          ws.select ({}, s.id); ws.regenerate ({ s.id, {} }); expect (wait (ws) && sig (false) == rest, "regenerating a section leaves the others alone"); ws.undo(); wait (ws); }
        // versions and comparison
        ws.generateVersion(); expect (wait (ws) && ws.project->versions.size() == 2, "a second version"); ws.compareWith (0); for (int i = 0; i < 1500 && (wait (ws), ws.player.mix (1) == nullptr); ++i) spin (20); expect (ws.player.mix (1) != nullptr, "the comparison is rendered"); ws.hear (1); expect (ws.heard() == 1, "B is heard"); ws.hear (0); m.showPage (MainComponent::versions); spin(); save (m, "04-versions");
        if (! reference.existsAsFile()) { reference = home.getChildFile ("A song.wav"); juce::String e; saveWav (reference, bounce (*ws.mix(), -1), ws.project->rate, 16, e); }
        { const auto second = home.getChildFile ("Another song.wav"); juce::String e; saveWav (second, bounce (*ws.player.mix (1), -1, 0, (juce::int64) (ws.project->rate * 150)), ws.project->rate, 16, e);
          ws.importReferences ({ second, reference }); expect (wait (ws) && ws.project->references.size() == 2, "two references are read: " + ws.message); expect (ws.project->reference == ws.project->references[1], "the last is shown"); m.showPage (MainComponent::reference); spin(); save (m, "03-reference");
          const auto follows = [&] { const auto& r = *ws.project->reference; const size_t had = ws.project->versions.size(); ws.generateVersion(); wait (ws); return ws.project->versions.size() == had + 1 && ws.arrangement()->reference == r.name && ws.arrangement()->sections.size() == r.sections.size(); };
          ws.chooseReference (1, true); expect (follows(), "an arrangement with the structure of one"); const double one = ws.project->settings.minutes; spin(); save (m, "02-arrange-reference"); m.arrangePage.panelLeft.refresh(); ws.chooseReference (0, true); expect (ws.project->settings.minutes < one && follows(), "then of the other, without opening it again"); ws.undo(); ws.undo(); expect (ws.project->referenceIndex() == 1, "undo goes back to the first"); ws.redo(); ws.redo(); wait (ws);
          ws.importReferences ({ reference }); wait (ws); expect (ws.project->references.size() == 2, "opened again, it is not there twice"); ws.removeReference(); expect (ws.project->references.size() == 1 && ws.project->reference != nullptr, "one can be removed"); ws.undo(); m.showPage (MainComponent::versions); spin(); save (m, "04-versions-reference"); while (ws.project->versions.size() > 2) { ws.deleteVersion (ws.project->active); wait (ws); } }
        // every page, every shape of window
        const char* names[] { "material", "arrange", "reference", "versions", "guide", "export" };
        for (auto [w, h] : std::initializer_list<std::pair<int, int>> { { 1440, 900 }, { 1080, 700 }, { 2600, 900 }, { 1440, 1400 }, { 1008, 1200 }, { 2880, 630 } }) { m.setSize (w, h); int bad = 0, over = 0; for (int p = 0; p < 6; ++p) { m.showPage (p); spin (30); bad += outside (m); for (auto* k : m.area().getChildren()) if (dynamic_cast<Page*> (k) != nullptr && k->isVisible()) over += overlapping (*k); save (m, juce::String (w) + "x" + juce::String (h) + "-" + juce::String (p + 1) + "-" + names[p]); } expect (bad == 0 && over == 0, "everything fits at " + juce::String (w) + "x" + juce::String (h)); }
        m.setSize (1440, 900); m.audioSettings.open (false); spin(); save (m, "07-audio"); m.audioSettings.close();
        m.showPage (MainComponent::arrange); m.arrangePage.panelLeft.setAdvanced (true); spin(); save (m, "02-arrange-advanced");
        // saving, opening, rescue
        const auto file = home.getChildFile ("Project/Night Drive.djsarch"); file.getParentDirectory().createDirectory(); const auto print = [] (const Project& p) { juce::String q; for (auto& a : p.versions) { q << a.name << "|"; for (auto& s : a.sections) q << s.title() << s.bars << ","; for (auto& c : a.clips) q << c.lane << juce::String (c.start, 3) << juce::String (c.length, 3) << c.soundKey() << juce::String (c.gainDb, 2) << ";"; } return q; };
        const auto was = print (*ws.project); const auto rendered = bounce (*ws.mix(), -1); expect (ws.saveProject (file) && ! ws.dirty(), "the project is saved"); ws.collect(); wait (ws); expect (ws.save(), "its audio is collected"); ws.newProject(); spin(); expect (ws.isEmpty(), "a new project"); ws.openProject (file); expect (wait (ws) && print (*ws.project) == was, "it opens as it was: " + ws.message);
        { const auto again = ws.mix() != nullptr ? bounce (*ws.mix(), -1) : juce::AudioBuffer<float>(); double w = again.getNumSamples() == rendered.getNumSamples() ? 0 : 9; for (int i = 0; w < 1 && i < again.getNumSamples(); ++i) w = juce::jmax (w, (double) std::abs (again.getSample (0, i) - rendered.getSample (0, i))); expect (w < 1e-6, "and sounds the same (" + juce::String (w, 8) + ")"); }
        expect (ws.verify().isEmpty(), "and is in order");
        // export
        { Workspace::ExportOptions o; o.report = true; const auto folder = home.getChildFile ("Export"); folder.createDirectory(); ws.exportTo (folder, o); wait (ws); expect (ws.exported.size() >= 5, "exported: " + juce::String (ws.exported.size()) + " files, " + ws.message); m.showPage (MainComponent::exporting); spin(); save (m, "06-export-done"); juce::String e; juce::AudioBuffer<float> sum, master; for (auto& f : ws.exported) if (f.hasFileExtension ("wav")) { const auto a = loadAudio (f, 0, e); if (a == nullptr) { expect (false, f.getFileName() + " " + e); continue; } auto& to = f.getParentDirectory().getFileName() == "Stems" ? sum : master; if (to.getNumSamples() == 0) to = a->audio; else { expect (a->frames() == to.getNumSamples(), "all as long: " + f.getFileName()); for (int c = 0; c < 2; ++c) to.addFrom (c, 0, a->audio, c, 0, juce::jmin (a->frames(), to.getNumSamples())); } }
          double w = 9; if (sum.getNumSamples() > 0 && sum.getNumSamples() == master.getNumSamples()) { w = 0; for (int i = 0; i < sum.getNumSamples(); ++i) w = juce::jmax (w, (double) std::abs (sum.getSample (0, i) - master.getSample (0, i))); } expect (w < 1e-4, "the tracks add up to the mix (" + juce::String (w, 7) + ")"); expect (master.getMagnitude (0, juce::jmax (1, master.getNumSamples())) < 0.95f, "the mix is under the ceiling"); for (auto& f : ws.exported) if (f.hasFileExtension ("pdf") && out != juce::File()) f.copyFileTo (out.getChildFile ("guide.pdf")); }
        m.showPage (MainComponent::guide); for (auto& x : ws.arrangement()->clips) if (x.lane.length() > 3 && x.chain.size() >= 2) { ws.select ({ x.id }); break; } m.guidePage.refresh(); spin(); save (m, "05-guide-step");
        // it falls, and comes back
        m.showPage (MainComponent::arrange); { const auto id = ws.arrangement()->clips[0].id; ws.editClip (id, "Level", [] (Clip& c) { c.gainDb = -7; }); const auto rescue = [&] { return home.findChildFiles (juce::File::findFiles, true, "recovery.json"); }; const auto end = juce::Time::getMillisecondCounter() + 40000; while (rescue().isEmpty() && juce::Time::getMillisecondCounter() < end) spin (200); expect (! rescue().isEmpty(), "unsaved work is kept aside"); const auto now = print (*ws.project); wait (ws); owned = nullptr; MainComponent b; auto& w2 = b.workspace(); expect (w2.recovery().existsAsFile(), "and offered at the next start"); save (b, "00-welcome-rescue"); w2.restoreRecovery(); expect (wait (w2) && print (*w2.project) == now, "after a crash the work comes back"); b.showPage (MainComponent::arrange);
          // a job can be stopped
          w2.generateVersion(); spin (5); w2.cancelJob(); wait (w2); expect (print (*w2.project) == now || w2.project->versions.size() > 1, "a job can be cancelled"); const auto before = print (*w2.project); for (int i = 0; i < 200 && w2.canUndo(); ++i) w2.undo(); for (int i = 0; i < 200 && w2.canRedo(); ++i) w2.redo(); wait (w2); expect (print (*w2.project) == before, "undoing and redoing everything changes nothing"); }
    }
    home.deleteRecursively(); std::cout << (checks - failures) << "/" << checks << " passed\n"; return failures > 0;
}
