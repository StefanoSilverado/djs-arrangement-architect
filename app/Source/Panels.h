#pragma once
#include "Timeline.h"

namespace arch::app
{
    /** A caption, its value and a slider under them. */
    class SliderRow : public juce::Component
    {
    public:
        SliderRow (const juce::String& caption, double low, double high, double step, std::function<juce::String (double)> text);
        DjsSlider slider; std::function<void (double)> onChange;
        void set (double v) { if (! slider.isMouseButtonDown()) { slider.setValue (v, juce::dontSendNotification); repaint(); } }
        void paint (juce::Graphics&) override; void resized() override { slider.setBounds (getLocalBounds().withTrimmedTop (15)); }
        static constexpr int height = 38;
    private:
        juce::String caption; std::function<juce::String (double)> text;
    };

    /** Base of every page: panels with headers, painted by the page. */
    class Page : public juce::Component, protected WorkspaceListener
    {
    public:
        explicit Page (Workspace& w) : ws (w) { ws.add (this); }
        ~Page() override { ws.remove (this); }
        void paint (juce::Graphics&) override;
        void visibilityChanged() override { if (isVisible()) { resized(); refresh(); } }
        virtual void refresh() {}
    protected:
        juce::Rectangle<int> panel (juce::Rectangle<int>, const juce::String& title, const juce::String& detail = {});
        void projectChanged() override { if (isVisible()) { resized(); refresh(); repaint(); } }
        Workspace& ws; struct Panel { juce::Rectangle<int> area; juce::String title, detail; }; std::vector<Panel> panels;
    };

    class GenerationPanel : public juce::Component, private WorkspaceListener
    {
    public:
        explicit GenerationPanel (Workspace&);
        ~GenerationPanel() override { ws.remove (this); }
        void resized() override; void paint (juce::Graphics&) override;
        void refresh();
        std::function<void()> onAddReference;
        void setAdvanced (bool on) { advanced.setToggleState (on, juce::dontSendNotification); resized(); }
    private:
        void projectChanged() override { refresh(); } void arrangementChanged() override { refresh(); } void statusChanged() override { refresh(); }
        void change (std::function<void (Settings&)>);
        Workspace& ws;
        struct Body : juce::Component { GenerationPanel* owner = nullptr; void paint (juce::Graphics& g) override { owner->paintBody (g); } } body; juce::Viewport viewport; void paintBody (juce::Graphics&);
        DjsSegmentedControl profile { { "SAFE", "PROGRESSIVE", "CREATIVE" } }, breaks { { "NONE", "AUTO", "MORE" } }; DjsSelector shape;
        SliderRow minutes, bpm, density, variation, fidelity, complexity, transforms, drums, bass, music, vocals;
        DjsButton advanced { "ADVANCED", DjsButton::Variant::Chip }, generate { "GENERATE", DjsButton::Variant::Primary }, again { "REGENERATE" }; DjsToggle buildUps { "Build-ups before the drops" };
        std::vector<std::pair<juce::Rectangle<int>, juce::String>> captions; juce::StringArray shownSongs;
    };

    /** Everything about what is selected: a clip, a section, or the arrangement. */
    class Inspector : public juce::Component, private WorkspaceListener
    {
    public:
        explicit Inspector (Workspace&);
        ~Inspector() override { ws.remove (this); }
        void resized() override; void paint (juce::Graphics&) override;
    private:
        void arrangementChanged() override { refresh(); } void selectionChanged() override { refresh(); } void projectChanged() override { refresh(); } void mixChanged() override { refresh(); }
        void refresh(); void build(); void update();
        struct Body : juce::Component { Inspector* owner = nullptr; void paint (juce::Graphics& g) override { owner->paintBody (g); } };
        void paintBody (juce::Graphics&);
        struct Text { juce::Rectangle<int> area; juce::String text; int kind = 0; float value = 0; };      // 0 body, 1 heading, 2 caption, 3 muted, 4 a bar
        void say (const juce::String&, int kind = 0); void add (juce::Component*, int height); void row (std::vector<juce::Component*>, int height); void gap (int h) { y += h; }
        DjsButton* button (const juce::String&, std::function<void()>, DjsButton::Variant = DjsButton::Variant::Secondary);
        SliderRow* slider (const juce::String&, double, double, double, std::function<juce::String (double)>, std::function<double()>, std::function<void (double)>, bool log = false);
        Workspace& ws; Body body; juce::Viewport viewport; juce::OwnedArray<juce::Component> items; std::vector<Text> texts; std::vector<std::function<void()>> updates; juce::String signature; int y = 0;
    };

    class TransportBar : public juce::Component, private WorkspaceListener
    {
    public:
        explicit TransportBar (Workspace&);
        ~TransportBar() override { ws.remove (this); }
        void resized() override; void paint (juce::Graphics&) override;
    private:
        void projectChanged() override { refresh(); } void mixChanged() override { refresh(); } void selectionChanged() override { refresh(); } void statusChanged() override { repaint(); } void playheadMoved() override;
        void refresh();
        Workspace& ws; DjsButton start { "|<" }, play { "PLAY", DjsButton::Variant::Primary }, stop { "STOP" }, loop { "LOOP", DjsButton::Variant::Chip }; DjsSegmentedControl ab { { "A", "B" } }; DjsSlider volume;
        juce::Rectangle<int> timeArea, meterArea, messageArea; std::array<float, 2> level {};
    };

    class ProgressOverlay : public juce::Component, private WorkspaceListener
    {
    public:
        explicit ProgressOverlay (Workspace&);
        ~ProgressOverlay() override { ws.remove (this); }
        void resized() override; void paint (juce::Graphics&) override;
    private:
        void statusChanged() override; Workspace& ws; DjsButton cancel { "CANCEL" }; float shown = 0;
    };

    class Welcome : public juce::Component
    {
    public:
        explicit Welcome (Workspace&);
        std::function<void()> onImport, onOpen, onCapture;
        void refresh(); void resized() override; void paint (juce::Graphics&) override; void mouseMove (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override;
    private:
        Workspace& ws; DjsButton import { "CHOOSE AUDIO...", DjsButton::Variant::Primary }, capture { "RECORD FROM THE DAW..." }, open { "OPEN PROJECT..." }, restore { "RESTORE UNSAVED WORK" }, discard { "DISCARD", DjsButton::Variant::Ghost };
        juce::StringArray recent; juce::Rectangle<int> box; std::vector<juce::Rectangle<int>> rows; int hover = -1;
    };

    class AudioSettings : public juce::Component, private juce::ChangeListener
    {
    public:
        explicit AudioSettings (Workspace&);
        ~AudioSettings() override;
        void open (bool device = true); void close() { setVisible (false); }
        void paint (juce::Graphics&) override; void resized() override;
        void mouseUp (const juce::MouseEvent& e) override { if (! box.contains (e.getPosition())) close(); }
        bool keyPressed (const juce::KeyPress& k) override { if (k == juce::KeyPress::escapeKey) { close(); return true; } return false; }
    private:
        void changeListenerCallback (juce::ChangeBroadcaster*) override { if (isVisible()) refresh(); }
        void refresh(); void apply();
        Workspace& ws; DjsSelector output, channels, rate, buffer; DjsButton test { "TEST TONE" }, done { "DONE", DjsButton::Variant::Primary };
        std::vector<double> rates; std::vector<int> buffers; juce::Rectangle<int> box; std::array<juce::Rectangle<int>, 4> labels; juce::String error; bool updating = false;
    };

    void askName (juce::Component& over, const juce::String& title, const juce::String& initial, std::function<void (juce::String)>);
    /** A whole arrangement in a small space: its sections, and who plays where. */
    void paintMap (juce::Graphics&, juce::Rectangle<float>, const Palette&, const Project&, const Arrangement&);
}
