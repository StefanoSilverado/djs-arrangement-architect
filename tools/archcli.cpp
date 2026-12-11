// archcli <audio>... [--minutes n] [--profile 0|1|2] [--shape 0|1|2|3] [--seed n] [--bpm n] [--reference file] [--split] [--out folder]
// The whole engine without the interface: analysis, arrangement, render, guide.
#include "Analysis.h"
#include "Arranger.h"
#include "Guide.h"
#include <iostream>
using namespace arch;

int main (int argc, char** argv)
{
    Project p; juce::File out; juce::String error, reference; bool split = false, keepTempo = false; juce::Array<juce::File> files;
    const auto path = [] (const char* s) { return juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (s)); };
    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]); const auto next = [&] { return ++i < argc ? argv[i] : ""; };
        if (a == "--minutes") p.settings.minutes = juce::String (next()).getDoubleValue(); else if (a == "--profile") p.settings.profile = juce::String (next()).getIntValue(); else if (a == "--shape") p.settings.shape = juce::String (next()).getIntValue();
        else if (a == "--seed") p.settings.seed = (juce::uint32) juce::String (next()).getIntValue(); else if (a == "--bpm") { p.sourceBpm = p.bpm = juce::String (next()).getDoubleValue(); keepTempo = true; } else if (a == "--reference") reference = path (next()).getFullPathName();
        else if (a == "--split") split = true; else if (a == "--out") out = path (next()); else files.add (path (argv[i]));
    }
    if (files.isEmpty()) { std::cerr << "archcli <audio>... [--minutes n] [--profile 0-2] [--shape 0-3] [--seed n] [--bpm n] [--reference file] [--split] [--out folder]\n"; return 2; }
    const auto t0 = juce::Time::getMillisecondCounterHiRes(); const auto took = [&] (const char* what) { std::cout << "  [" << what << " " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000, 2) << " s]\n"; };
    for (auto& f : files)
    {
        Source s; s.id = newId(); s.name = f.getFileNameWithoutExtension(); s.file = f; s.origin = "file"; s.audio = loadAudio (f, p.sources.empty() ? 0 : p.rate, error);
        if (s.audio == nullptr) { std::cerr << error << "\n"; return 1; }
        if (p.sources.empty()) p.rate = s.audio->rate;
        p.sources.push_back (s);
    }
    p.name = files[0].getFileNameWithoutExtension(); analyseProject (p, keepTempo, {});
    if (split)
    {
        const auto whole = p.sources[0]; p.sources[0].hidden = true;
        auto parts = splitLoop (whole.audio->audio, p.rate, {});
        int k = 0; for (auto* b : { &parts->low, &parts->hits, &parts->music }) { Source s; const char* names[] { "Low end", "Hits", "Music" }; const Role roles[] { Role::bass, Role::percussion, Role::chords }; s.id = newId(); s.name = names[k]; s.parent = whole.id; s.origin = "split of " + whole.name; s.role = roles[k]; s.roleByHand = true; s.bpm = whole.bpm; s.firstBeat = whole.firstBeat; auto a = std::make_shared<AudioData>(); a->rate = p.rate; a->audio = *b; s.audio = a; p.sources.push_back (s); ++k; }
        analyseProject (p, true, {});
    }
    std::cout << juce::String (p.bpm, 2) << " BPM (" << juce::String (p.bpmConfidence, 2) << ")  " << p.key << " (" << juce::String (p.keyConfidence, 2) << ")  loop " << p.loopBars << " bars at " << p.loopStart << "  chords: "; for (auto& c : p.chords) std::cout << (c.isEmpty() ? juce::String ("-") : c) << " "; std::cout << "\n";
    for (auto& s : p.sources) std::cout << "  " << s.name.paddedRight (' ', 42) << " " << juce::String (roleName (s.role)).paddedRight (' ', 14) << juce::String (s.roleConfidence, 2) << "  bars " << s.analysis->bars << " pattern " << s.analysis->patternBars << "  hits " << s.analysis->hits.size() << "  low/mid/high " << juce::String (s.analysis->low, 2) << "/" << juce::String (s.analysis->mid, 2) << "/" << juce::String (s.analysis->high, 2) << "  perc " << juce::String (s.analysis->percussive, 2) << " tonal " << juce::String (s.analysis->tonal, 2) << "  " << juce::String (s.analysis->loudness, 1) << " dB\n";
    took ("analysis");
    if (reference.isNotEmpty())
    {
        const juce::File f (reference); auto a = loadAudio (f, 0, error); if (a == nullptr) { std::cerr << error << "\n"; return 1; }
        p.reference = analyseReference (a->audio, a->rate, f.getFileNameWithoutExtension(), {}, error); if (p.reference == nullptr) { std::cerr << error << "\n"; return 1; }
        std::cout << "reference " << juce::String (p.reference->bpm, 1) << " BPM, " << p.reference->bars << " bars\n"; for (auto& s : p.reference->sections) std::cout << "  bar " << juce::String (s.startBar + 1).paddedLeft (' ', 4) << "  " << juce::String (s.bars).paddedLeft (' ', 3) << "  " << juce::String (sectionName (s.type)).paddedRight (' ', 12) << juce::String (s.energy, 2) << "\n"; took ("reference");
    }
    auto a = generate (p, p.settings, {}); if (a == nullptr) { std::cerr << "nothing to arrange\n"; return 1; }
    a->name = "Version 1"; const auto& q = a->quality;
    std::cout << a->bars() << " bars, " << a->clips.size() << " clips   quality " << juce::String (q.total(), 3) << "  energy " << juce::String (q.energyFit, 2) << " development " << juce::String (q.development, 2) << " variety " << juce::String (q.variety, 2) << " identity " << juce::String (q.identity, 2) << " transitions " << juce::String (q.transitions, 2) << " rhythm " << juce::String (q.rhythm, 2) << "\n";
    for (auto& s : a->sections) std::cout << "  bar " << juce::String (s.startBar + 1).paddedLeft (' ', 4) << "  " << juce::String (s.bars).paddedLeft (' ', 3) << "  " << s.title() << "  " << juce::String (s.energy, 2) << "\n";
    for (auto& lane : p.laneOrder (*a)) { juce::String row; for (int b = 0; b < a->bars(); b += 4) { juce::String mark ("."); for (auto& c : a->clips) if (c.lane == lane && c.start < (b + 4) * p.beatsPerBar && c.end() > b * p.beatsPerBar) mark = c.chain.size() > 1 || c.lane.startsWith ("fx") ? "#" : "="; row << mark; } std::cout << "  " << p.laneName (lane).substring (0, 26).paddedRight (' ', 27) << row << "\n"; }
    RenderCache cache; auto m = buildMix (p, *a, cache, {}); took ("render");
    std::cout << "  trim " << juce::String (juce::Decibels::gainToDecibels (m->trim), 1) << " dB, clips in memory " << cache.bytes() / 1000000 << " MB, energy: "; for (size_t i = 0; i < m->energy.size(); i += 4) std::cout << juce::roundToInt (m->energy[i] * 9); std::cout << "\n";
    if (out != juce::File())
    {
        out.createDirectory(); saveWav (out.getChildFile ("master.wav"), bounce (*m, -1), p.rate, 24, error);
        p.versions.push_back (*a); p.active = 0; p.save (out.getChildFile ("project.djsarch"), error);
        const auto g = makeGuide (p, *a); out.getChildFile ("guide.txt").replaceWithText (guideText (p, *a, g)); writeGuidePdf (out.getChildFile ("guide.pdf"), p, *a, g, error); out.getChildFile ("operations.json").replaceWithText (juce::JSON::toString (operationsReport (p, *a)));
        took ("files");
    }
    return 0;
}
