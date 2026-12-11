#pragma once
#include <djs_shared_ui/djs_shared_ui.h>
#include "PluginProcessor.h"

class ListenerEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int referenceWidth = 440, referenceHeight = 196;
    explicit ListenerEditor (ListenerProcessor&);
    ~ListenerEditor() override { stopTimer(); setLookAndFeel (nullptr); }
    void paint (juce::Graphics&) override;
    void tick() { timerCallback(); }      // for tests
    void resized() override { container.setBounds (getLocalBounds()); }
private:
    void timerCallback() override;
    struct Content : juce::Component { explicit Content (ListenerEditor& e) : owner (e) {} void resized() override { owner.layout(); } void paint (juce::Graphics& g) override { owner.paintContent (g); } ListenerEditor& owner; };
    void layout(); void paintContent (juce::Graphics&);
    djs::ui::DjsLookAndFeel lookAndFeel;
    ListenerProcessor& processor;
    Content content { *this };
    djs::ui::DjsScalableContainer container { content, referenceWidth, referenceHeight };
    djs::ui::DjsHeaderBar header { djs::ui::Density::Compact }; djs::ui::DjsFooterBar footer; djs::ui::DjsStatusBadge badge; djs::ui::DjsTextField name { "Track name" };
    juce::Rectangle<int> panel, nameLabel, meter, message; juce::String text; float level = 0;
};
