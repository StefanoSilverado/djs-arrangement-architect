#pragma once
#include <djs_shared_ui/djs_shared_ui.h>
#include "Analysis.h"
#include "Arranger.h"
#include "Bridge.h"
#include "Guide.h"
#include "Player.h"
#include <set>
#include <thread>

namespace arch::app
{
    using djs::ui::DjsAnalysisStyle; using djs::ui::DjsFormat; using djs::ui::DjsPanel; using djs::ui::DjsTokens; using djs::ui::GraphView;
    using djs::ui::DjsTypography; using djs::ui::DjsTypographyRole; using djs::ui::Palette; using djs::ui::paletteFor;
    using djs::ui::DjsButton; using djs::ui::DjsSelector; using djs::ui::DjsSegmentedControl; using djs::ui::DjsSlider; using djs::ui::DjsToggle; using djs::ui::DjsTextField;

    inline juce::Font bodyFont (float h = 12.0f) { return DjsTypography::get (DjsTypographyRole::Body).withHeight (h); }
    inline juce::Font boldFont (float h = 12.0f) { return bodyFont (h).boldened(); }
    inline juce::Font numericFont (float h = 11.0f) { return DjsTypography::get (DjsTypographyRole::Numeric).withHeight (h); }
    inline juce::Font captionFont (float h = 9.0f) { return DjsTypography::getTrackedUppercase (h, 4.0f); }
    inline juce::String number (double v, int decimals = 1) { return decimals <= 0 ? juce::String (juce::roundToInt (v)) : juce::String (std::abs (v) < 0.5 * std::pow (10.0, -decimals) ? 0.0 : v, decimals); }
    /** Text that wraps; returns its height. g == nullptr only measures. */
    int paintText (juce::Graphics* g, const juce::String& text, juce::Font font, juce::Colour colour, int x, int y, int width);
    juce::Colour sourceColour (const Project&, const juce::String& lane);
    juce::Colour sectionColour (SectionType);

    struct WorkspaceListener
    {
        virtual ~WorkspaceListener() = default;
        virtual void projectChanged() {}          // sources, settings, reference, versions
        virtual void arrangementChanged() {}      // sections and clips
        virtual void mixChanged() {}              // it can be heard and drawn
        virtual void selectionChanged() {}
        virtual void playheadMoved() {}
        virtual void statusChanged() {}
        virtual void captureChanged() {}
    };

    class Workspace : private juce::Timer
    {
    public:
        Workspace();
        ~Workspace() override;

        std::unique_ptr<Project> project;         // never null
        Player player;
        Bridge bridge;
        void add (WorkspaceListener* l) { listeners.add (l); }
        void remove (WorkspaceListener* l) { listeners.remove (l); }

        bool isEmpty() const { return project->sources.empty(); }
        Arrangement* arrangement() const { return project->arrangement(); }
        double totalBeats() const { return arrangement() != nullptr ? arrangement()->beats (project->beatsPerBar) : 0.0; }
        /** The arrangement as it is heard and drawn; null while there is none. */
        MixPtr mix() const { return player.mix (0); }
        RenderedPtr soundOf (const juce::String& clip) const { const auto i = sounds.find (clip); return i == sounds.end() ? nullptr : i->second; }
        bool mixing() const { return mixWanted != mixDone; }

        // ---- material
        void importFiles (const juce::Array<juce::File>&);
        void importCapture();
        void split (const juce::String& source);
        void unsplit (const juce::String& source);
        void removeSource (const juce::String& source);
        void relink (const juce::String& source, const juce::File&);
        void editSource (const juce::String& source, const juce::String& what, std::function<void (Source&)>);
        void setTempo (double bpm);                       // of the material: it is listened to again
        void setArrangementTempo (double bpm);            // of the arrangement: the material is stretched
        void audition (const juce::String& source);        // "" stops it
        juce::String auditioned() const { return auditioning; }
        juce::File captureFolder() const;

        // ---- arranging
        void generateVersion();
        void regenerate (Scope);
        void setSettings (const Settings&);
        /** Every change goes through here: it can be undone and is heard at once. Changes with the same key within a moment are one. */
        void edit (const juce::String& what, std::function<void (Project&)>, const juce::String& key = {});
        void undo(); void redo();
        bool canUndo() const { return ! past.empty(); } bool canRedo() const { return ! future.empty(); }
        juce::String undoName() const { return past.empty() ? juce::String() : past.back().what; }

        // ---- clips and sections
        std::set<juce::String> selection; juce::String selectedSection;
        Clip* selectedClip() const { return selection.size() == 1 && arrangement() != nullptr ? arrangement()->clip (*selection.begin()) : nullptr; }
        const Section* section() const;
        void select (std::set<juce::String> clips, const juce::String& sectionId = {});
        void editClip (const juce::String& id, const juce::String& what, std::function<void (Clip&)>, const juce::String& key = {});
        void moveClips (const std::set<juce::String>&, double beats, bool copy);
        void resizeClip (const juce::String&, double start, double end);
        void splitClip (const juce::String&, double beat);
        void deleteClips (const std::set<juce::String>&);
        void duplicateClips (const std::set<juce::String>&);
        void replaceWithVariant (const juce::String&);
        void addClip (const juce::String& source, double beat);
        void removeLane (const juce::String&);
        void editSection (const juce::String&, const juce::String& what, std::function<void (Section&)>);
        void duplicateSection (const juce::String&);
        void removeSection (const juce::String&);
        void editLane (const juce::String&, const juce::String& what, std::function<void (Lane&)>, const juce::String& key = {});
        double snap (double beat) const { return grid <= 0 ? beat : std::round (beat / grid) * grid; }
        double grid = 4;                          // beats; 0 = free
        void saveView() { settings->setValue ("grid", grid); }

        // ---- reference
        void importReferences (const juce::Array<juce::File>&);
        /** Looks at one of the songs opened; follow: the next arrangement has its structure and its length. */
        void chooseReference (int, bool follow);
        void removeReference();

        // ---- versions
        void showVersion (int); void duplicateVersion (int); void renameVersion (int, const juce::String&); void deleteVersion (int);
        void compareWith (int);                   // -1 = nothing
        void hear (int slot);                     // 0 = this version, 1 = the other
        int heard() const { return player.selected(); }

        // ---- files
        void newProject();
        void openProject (const juce::File&);
        bool saveProject (const juce::File&);
        bool save() { return project->file != juce::File() && saveProject (project->file); }
        void collect();                           // copies the audio beside the project
        juce::StringArray verify();               // what is wrong, after repairing what can be
        bool dirty() const { return changed; }
        juce::StringArray recentProjects() const;
        juce::File recovery() const;
        void restoreRecovery(); void discardRecovery();
        struct ExportOptions { bool master = true, stems = true, guide = true, report = false; int bits = 24; };
        void exportTo (const juce::File& folder, const ExportOptions&);
        juce::Array<juce::File> exported;

        // ---- playing
        double beat() const { return player.position() / project->framesPerBeat(); }
        void togglePlay(); void stop(); void seekBeat (double);
        void setLoop (bool); void setLoopRange (juce::Range<double> beats);
        bool loop = false; juce::Range<double> loopRange;
        void saveAudio();

        void tell (const juce::String& m, bool error = false) { message = m; messageIsError = error; messageAt = juce::Time::getMillisecondCounter(); listeners.call (&WorkspaceListener::statusChanged); }
        juce::String message; bool messageIsError = false;

        // ---- the background job
        bool busy() const { return jobRunning; }
        float jobValue() const { return value; }
        juce::String jobText() const { return text; }
        void cancelJob() { cancelled = true; }
        juce::PropertiesFile& preferences() { return *settings; }
        void touched() { changed = true; autosaveNeeded = true; }
        std::function<void()> onGenerated;        // a new version is ready: show it

    private:
        struct Step { juce::String what; std::unique_ptr<Project> state; };
        class Mixer;
        void timerCallback() override;
        void startJob (const juce::String& title, std::function<bool (const Progress&, juce::String& error)>, std::function<void()> after);
        void rebuild();
        void mixArrived (int number, MixPtr, bool final);
        void compareArrived (int number, MixPtr);
        void remember (const juce::String& what, const juce::String& key);
        void restore (std::vector<Step>& from, std::vector<Step>& to);
        void replaceProject (std::unique_ptr<Project>, const juce::String& path);
        void arrangementEdited();
        void updateLoop();
        void fitReference();
        void clearRoom (Arrangement&, const Clip&);
        void addRecent (const juce::File&);
        juce::File assets();

        juce::ListenerList<WorkspaceListener> listeners;
        std::unique_ptr<juce::PropertiesFile> settings;
        std::vector<Step> past, future; juce::String lastKey; juce::uint32 lastEdit = 0, messageAt = 0, lastAutosave = 0;
        bool changed = false, autosaveNeeded = false;
        RenderCache cache, otherCache; std::unique_ptr<Mixer> mixer; int mixWanted = 0, mixDone = 0; std::map<juce::String, RenderedPtr> sounds;
        juce::String auditioning;
        std::thread job; std::atomic<bool> jobRunning { false }, cancelled { false }; std::atomic<float> value { 0 }; juce::String text;
        juce::int64 lastPosition = -1; bool lastPlaying = false; juce::uint32 lastSlow = 0;
        std::shared_ptr<int> alive = std::make_shared<int> (0);
    };
}
