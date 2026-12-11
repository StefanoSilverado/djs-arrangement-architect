#pragma once
#include "Panels.h"

namespace arch::app
{
    /** What goes in: audio files, the DAW, what each track is. */
    class MaterialPage : public Page, private juce::ListBoxModel
    {
    public:
        explicit MaterialPage (Workspace&);
        ~MaterialPage() override { list.setModel (nullptr); }
        void resized() override; void paint (juce::Graphics&) override; void refresh() override;
        std::function<void()> onAdd; std::function<void (juce::String)> onFind;
        void showCapture() { attention = juce::Time::getMillisecondCounter(); repaint(); }
    private:
        struct Row : juce::Component
        {
            Row (Workspace&); void show (const juce::String& id); void resized() override; void paint (juce::Graphics&) override;
            Workspace& ws; juce::String id; DjsButton listen { ">", DjsButton::Variant::Compact }, more { "...", DjsButton::Variant::Compact }; DjsSelector role, use; std::function<void (juce::String)> onFind;
            static void columns (juce::Rectangle<int>, std::array<juce::Rectangle<int>, 8>&);
        };
        void captureChanged() override; void selectionChanged() override { if (isVisible()) refresh(); }
        int getNumRows() override { return (int) shown.size(); } void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {} juce::Component* refreshComponentForRow (int, bool, juce::Component*) override;
        void startCapture();
        std::vector<juce::String> shown; juce::ListBox list; DjsButton add { "ADD AUDIO..." }, generate { "GENERATE THE ARRANGEMENT", DjsButton::Variant::Primary }, setTempo { "SET" }, arm { "IMPORT FROM THE DAW", DjsButton::Variant::Primary }, stop { "STOP" }, cancel { "CANCEL" }; DjsTextField tempo { "BPM" };
        djs::ui::DjsStatusBadge badge; juce::Rectangle<int> heads, facts, tempoLabel, capture; Bridge::Status status; juce::uint32 attention = 0;
    };

    /** The workspace: settings, timeline, inspector. */
    class ArrangePage : public Page
    {
    public:
        explicit ArrangePage (Workspace&);
        void resized() override; void refresh() override; void paint (juce::Graphics&) override;
        ArrangementView timeline; GenerationPanel panelLeft; Inspector inspector;
    private:
        void selectionChanged() override { refresh(); } void arrangementChanged() override { if (isVisible()) { refresh(); repaint(); } }
        DjsButton left { "SETTINGS", DjsButton::Variant::Chip }, right { "DETAILS", DjsButton::Variant::Chip }, fit { "WHOLE" }, split { "SPLIT" }, duplicate { "DUPLICATE" }, variant { "VARIANT" }, remove { "DELETE" }, section { "NEW SECTION" }; DjsSelector snap, version; bool updating = false;
    };

    /** A finished song whose structure can be followed. */
    class ReferencePage : public Page
    {
    public:
        explicit ReferencePage (Workspace&);
        void resized() override; void paint (juce::Graphics&) override; void refresh() override;
        std::function<void()> onAdd, onUse;
    private:
        DjsButton add { "CHOOSE A SONG...", DjsButton::Variant::Primary }, use { "USE THIS STRUCTURE", DjsButton::Variant::Primary }, other { "ADD SONGS..." }, remove { "REMOVE" }; juce::OwnedArray<DjsSelector> types; juce::Viewport viewport; struct Body : juce::Component { ReferencePage* owner = nullptr; void paint (juce::Graphics& g) override { owner->paintTable (g); } } body; void paintTable (juce::Graphics&);
        juce::Rectangle<int> picture, facts, songLabel; DjsSelector song;
    };

    class VersionsPage : public Page, private juce::ListBoxModel
    {
    public:
        explicit VersionsPage (Workspace&);
        ~VersionsPage() override { list.setModel (nullptr); }
        void resized() override; void paint (juce::Graphics&) override; void refresh() override;
        std::function<void()> onOpen;
    private:
        void mixChanged() override { if (isVisible()) { refresh(); repaint(); } }
        int getNumRows() override { return (int) ws.project->versions.size(); } void paintListBoxItem (int, juce::Graphics&, int, int, bool) override; void selectedRowsChanged (int) override { refreshButtons(); } void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { ws.showVersion (row); if (onOpen) onOpen(); }
        void refreshButtons();
        juce::ListBox list; DjsButton open { "OPEN", DjsButton::Variant::Primary }, compare { "COMPARE" }, rename { "RENAME" }, duplicate { "DUPLICATE" }, erase { "DELETE" }; juce::Rectangle<int> right;
    };

    /** How to make it again in a DAW. */
    class GuidePage : public Page, private juce::ListBoxModel
    {
    public:
        explicit GuidePage (Workspace&);
        ~GuidePage() override { list.setModel (nullptr); }
        void resized() override; void paint (juce::Graphics&) override; void refresh() override;
        std::function<void()> onPdf; std::function<void()> onShow;
    private:
        void arrangementChanged() override { if (isVisible()) { refresh(); repaint(); } } void selectionChanged() override { if (isVisible() && ! updating) refresh(); }
        int getNumRows() override { return (int) rows.size(); } void paintListBoxItem (int, juce::Graphics&, int, int, bool) override; void selectedRowsChanged (int) override;
        Guide guide; struct Line { int entry = -1; juce::String head; }; std::vector<Line> rows; juce::ListBox list; DjsSegmentedControl by { { "BY TRACK", "BY SECTION" } }; DjsButton show { "SHOW IT IN THE TIMELINE" }, hear { "HEAR IT" }, pdf { "SAVE AS PDF...", DjsButton::Variant::Primary }; struct Body : juce::Component { GuidePage* owner = nullptr; void paint (juce::Graphics& g) override { owner->paintEntry (&g, getWidth()); } } body; juce::Viewport viewport; int paintEntry (juce::Graphics*, int); bool updating = false;
    };

    class ExportPage : public Page
    {
    public:
        explicit ExportPage (Workspace&);
        void resized() override; void paint (juce::Graphics&) override; void refresh() override;
        std::function<void (Workspace::ExportOptions)> onExport;
    private:
        Workspace::ExportOptions options() const;
        void arrangementChanged() override { if (isVisible()) { refresh(); repaint(); } }
        DjsToggle master { "The whole mix, one stereo file" }, stems { "One file for each track, all from bar 1" }, guide { "The guide to rebuild it in a DAW (PDF and text)" }, report { "The list of operations for other programs (JSON)" }; DjsSegmentedControl bits { { "16 BIT", "24 BIT", "32 BIT FLOAT" } }; DjsButton run { "EXPORT...", DjsButton::Variant::Primary }, reveal { "SHOW IN FINDER" }; juce::Rectangle<int> result, facts, quality;
    };
}
