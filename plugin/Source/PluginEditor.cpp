#include "PluginEditor.h"
using namespace djs::ui;

ListenerEditor::ListenerEditor (ListenerProcessor& p) : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lookAndFeel);
    header.setProductName ("djs-listener"); header.addAction (badge, 132);
    footer.setInfo ("djs-listener", "DJ Silverado Music", LISTENER_VERSION);
    name.setText (p.typedName(), juce::dontSendNotification); name.setTitle ("Track name"); name.setTooltip ("How this track is called in Arrangement Architect");
    name.onTextChange = [this] { processor.setTypedName (name.getText().trim().substring (0, 60)); };
    name.onReturnKey = [this] { giveAwayKeyboardFocus(); };
    for (auto* c : std::initializer_list<juce::Component*> { &header, &footer, &name }) content.addAndMakeVisible (c);
    addAndMakeVisible (container);
    timerCallback(); startTimerHz (24);
    setResizable (true, true);
    DjsScalableContainer::applyConstraints (*getConstrainer(), referenceWidth, referenceHeight, 0.8f, 2.0f);
    setSize (referenceWidth, referenceHeight);
}

void ListenerEditor::paint (juce::Graphics& g) { g.fillAll (lookAndFeel.getTheme().palette().backgroundPrimary); }

void ListenerEditor::timerCallback()
{
    using State = archlink::Writer::State; using App = archlink::AppState;
    const auto state = processor.linkState(); const auto app = processor.appState();
    const bool armed = app == App::armed && processor.isSending(), recording = app == App::recording && processor.isSending();
    badge.setText (recording ? "Recording" : armed ? "Armed" : state == State::linked ? "Linked" : state == State::waitingForApp ? "Waiting" : state == State::noFreeSlot ? "No room" : state == State::blocked ? "Blocked" : "Idle");
    badge.setStatus (recording ? DjsStatusBadge::Status::Error : armed ? DjsStatusBadge::Status::Warning : state == State::linked ? DjsStatusBadge::Status::Positive : state == State::blocked ? DjsStatusBadge::Status::Error : DjsStatusBadge::Status::Neutral);
    const int n = processor.linkedCount(); const auto tracks = juce::String (n) + (n == 1 ? " track linked." : " tracks linked.");
    const auto now = recording ? juce::String ("Arrangement Architect is recording this track. Stop the DAW to finish.")
                   : armed ? juce::String ("Armed. Recording starts when you press Play in the DAW.")
                   : state == State::linked ? "Ready. Press Import in Arrangement Architect.  " + tracks
                   : state == State::waitingForApp ? "Open Arrangement Architect to record this track.  " + tracks
                   : state == State::noFreeSlot ? juce::String ("All 64 places are taken: remove a Listener from another track.")
                   : state == State::blocked ? juce::String ("This host does not let plugins share audio with other apps.")
                   : juce::String ("Waiting for the host to start the audio.");
    const auto placeholder = processor.hostName().isNotEmpty() ? processor.hostName() : juce::String ("Track name");
    if (name.getTextToShowWhenEmpty() != placeholder) name.setPlaceholder (placeholder);
    if (! name.hasKeyboardFocus (true) && name.getText() != processor.typedName()) name.setText (processor.typedName(), juce::dontSendNotification);
    if (text != now) { text = now; content.repaint (message); }
    level = juce::jmax (processor.takePeak(), level * 0.86f); content.repaint (meter);
}

void ListenerEditor::layout()
{
    const auto m = DjsTokens::metrics (Density::Compact); auto area = content.getLocalBounds();
    header.setBounds (area.removeFromTop (m.headerHeight)); footer.setBounds (area.removeFromBottom (m.footerHeight));
    panel = area.reduced (m.outerMargin, m.gap); auto inner = panel.reduced (m.panelPadding);
    auto row = inner.removeFromTop (m.controlHeight + 2); nameLabel = row.removeFromLeft (58); name.setBounds (row);
    inner.removeFromTop (m.gap); meter = inner.removeFromTop (10); inner.removeFromTop (m.gap - 2); message = inner;
}

void ListenerEditor::paintContent (juce::Graphics& g)
{
    const auto& p = paletteFor (*this);
    g.fillAll (p.backgroundPrimary); DjsPanel::paintPanel (g, panel.toFloat(), p);
    g.setColour (p.textSecondary); g.setFont (DjsTypography::getTrackedUppercase (9.5f, 4.0f)); g.drawText ("TRACK", nameLabel, juce::Justification::centredLeft, false);
    const auto bar = meter.toFloat().withSizeKeepingCentre ((float) meter.getWidth(), 6.0f);
    g.setColour (p.meterInactive); g.fillRoundedRectangle (bar, 2.0f);
    const float v = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (level, -60.0f) + 60.0f) / 60.0f);
    g.setColour (level > 1.0f ? p.meterClipping : level > 0.89f ? p.meterWarning : p.meterNormal); if (v > 0.005f) g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * v), 2.0f);
    g.setColour (p.textMuted); g.setFont (DjsTypography::get (DjsTypographyRole::Body).withHeight (11.5f)); g.drawFittedText (text, message, juce::Justification::topLeft, 2);
}
