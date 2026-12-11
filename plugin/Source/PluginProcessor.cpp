#include "PluginProcessor.h"
#include "PluginEditor.h"

ListenerProcessor::ListenerProcessor() : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)) { startTimerHz (5); }

bool ListenerProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet();
    return in == l.getMainOutputChannelSet() && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void ListenerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // the buffer is the output too: not touching it is what makes the plugin transparent
    const int n = buffer.getNumSamples(), channels = juce::jmin (2, getMainBusNumInputChannels(), buffer.getNumChannels());
    if (n == 0 || channels == 0) return;
    float top = 0; for (int c = 0; c < channels; ++c) top = juce::jmax (top, buffer.getMagnitude (c, 0, n));
    peak.store (juce::jmax (peak.load (std::memory_order_relaxed), top), std::memory_order_relaxed);
    archlink::Transport t;
    if (auto* head = getPlayHead())
        if (const auto p = head->getPosition())
        {
            t.playing = p->getIsPlaying(); t.looping = p->getIsLooping();
            if (const auto s = p->getTimeInSamples()) { t.samples = *s; t.hasTimeline = true; }
            if (const auto q = p->getPpqPosition()) t.beat = *q;
            if (const auto b = p->getBpm()) t.tempo = *b;
            if (const auto g = p->getTimeSignature()) t.beatsPerBar = g->denominator == 4 ? g->numerator : 4;
        }
    plays.store (t.playing, std::memory_order_relaxed);
    if (! writer.isSending() || isNonRealtime()) return;
    writer.write (buffer.getReadPointer (0), channels > 1 ? buffer.getReadPointer (1) : nullptr, n, rate.load (std::memory_order_relaxed), t);
}

void ListenerProcessor::timerCallback()
{
    if (! prepared) return;                   // a host only scanning its plugins is not a track
    if (! writer.isClaimed())
    {
        const juce::ScopedLock sl (lock);
        auto mine = id.toStdString();
        if (writer.claim (mine, juce::Uuid().toString().toStdString())) id = juce::String (mine);
    }
    juce::uint32 c; { const juce::ScopedLock sl (lock); c = colour; }
    writer.tick (shownName().toStdString(), c);
}

void ListenerProcessor::setTypedName (const juce::String& s)
{
    { const juce::ScopedLock sl (lock); if (name == s) return; name = s; }
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}
void ListenerProcessor::updateTrackProperties (const TrackProperties& p)
{
    const juce::ScopedLock sl (lock);
    if (p.name) fromHost = p.name->startsWith ("djs-listener/") ? p.name->fromFirstOccurrenceOf ("/", false, false) : *p.name;      // Ableton, Audio Unit: plugin/track
    if (p.colourARGB) colour = *p.colourARGB | 0xff000000u;
}
void ListenerProcessor::getStateInformation (juce::MemoryBlock& out)
{
    juce::XmlElement xml ("DjsListener"); xml.setAttribute ("version", 1);
    { const juce::ScopedLock sl (lock); xml.setAttribute ("identity", id); xml.setAttribute ("name", name); }
    copyXmlToBinary (xml, out);
}
void ListenerProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName ("DjsListener")) return;
    const juce::ScopedLock sl (lock);
    name = xml->getStringAttribute ("name").substring (0, 60);
    const auto saved = xml->getStringAttribute ("identity");
    if (saved.isNotEmpty() && saved.length() < 40 && ! writer.isClaimed()) id = saved;      // once linked, the identity in use stays: it may be the new one of a copied track
}
juce::AudioProcessorEditor* ListenerProcessor::createEditor() { return new ListenerEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ListenerProcessor(); }
