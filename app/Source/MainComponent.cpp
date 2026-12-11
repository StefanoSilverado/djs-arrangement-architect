#include "MainComponent.h"

namespace arch::app
{
    using Icon = djs::ui::DjsNavigationRail::Icon;

    MainComponent::MainComponent() : arrangePage (ws), materialPage (ws), guidePage (ws), referencePage (ws), versionsPage (ws), exportPage (ws), audioSettings (ws),
        rail ({ { Icon::Project, "Material", "The loop and what it is made of  (1)" }, { Icon::Arrange, "Arrange", "The timeline  (2)" }, { Icon::Compare, "Reference", "A song whose structure to follow  (3)" }, { Icon::History, "Versions", "Every arrangement, side by side  (4)" }, { Icon::Guide, "Rebuild", "How to make it in your DAW  (5)" }, { Icon::Export, "Export", "Audio files and guide  (6)" } }),
        transport (ws), welcome (ws), overlay (ws)
    {
        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel); setLookAndFeel (&lookAndFeel);
        header.setProductName ("djs-arrangement-architect"); header.setSubtitle ("From a loop to an arrangement");
        header.addAction (audio, 72); header.addAction (file, 72); header.addAction (exportButton, 80); header.addAction (redo, 62); header.addAction (undo, 62); header.addAction (status, 118);
        footer.setInfo ("djs-arrangement-architect", "DJ Silverado Music", ARCH_VERSION);
        undo.onClick = [this] { ws.undo(); }; redo.onClick = [this] { ws.redo(); }; file.onClick = [this] { fileMenu(); }; audio.onClick = [this] { audioSettings.open(); }; exportButton.onClick = [this] { showPage (exporting); }; audio.setTooltip ("Output device");
        rail.onChange = [this] (int i) { showPage (i); };
        welcome.onImport = materialPage.onAdd = [this] { addAudio(); }; welcome.onOpen = [this] { open(); }; welcome.onCapture = [this] { capturing = true; projectChanged(); materialPage.showCapture(); };
        materialPage.onFind = [this] (juce::String id) { choose ("Find the file", false, [this, id] (auto f) { ws.relink (id, f[0]); }); };
        arrangePage.panelLeft.onAddReference = referencePage.onAdd = [this] { addReference(); }; referencePage.onUse = [this] { showPage (arrange); ws.tell ("Press Generate: the new version follows " + ws.project->reference->name); }; versionsPage.onOpen = guidePage.onShow = [this] { showPage (arrange); }; exportPage.onExport = [this] (auto o) { exportTo (o); }; guidePage.onPdf = [this] { savePdf(); }; ws.onGenerated = [this] { showPage (arrange); };
        for (auto* c : std::initializer_list<juce::Component*> { &header, &footer, &rail, &transport }) content.addAndMakeVisible (c); for (auto* p : pages) content.addChildComponent (p); content.addAndMakeVisible (welcome); content.addChildComponent (overlay); content.addChildComponent (audioSettings);
        container.setFillMode (true); addAndMakeVisible (container); ws.add (this); setSize (referenceWidth, referenceHeight); projectChanged();
    }
    MainComponent::~MainComponent() { ws.remove (this); ws.player.play (false); setLookAndFeel (nullptr); juce::LookAndFeel::setDefaultLookAndFeel (nullptr); }

    void MainComponent::updateHeader()
    {
        undo.setEnabled (ws.canUndo() && ! ws.busy()); redo.setEnabled (ws.canRedo() && ! ws.busy()); undo.setTooltip (ws.canUndo() ? "Undo: " + ws.undoName() : juce::String()); exportButton.setEnabled (ws.arrangement() != nullptr);
        status.setText (ws.dirty() ? "Not saved" : ws.project->file != juce::File() ? "Saved" : "New"); status.setStatus (ws.dirty() ? djs::ui::DjsStatusBadge::Status::Warning : djs::ui::DjsStatusBadge::Status::Positive);
        int unsure = 0; for (auto& s : ws.project->sources) unsure += ! s.hidden && ! s.roleByHand && s.roleConfidence < 0.5f; rail.setCount (material, unsure);
    }
    void MainComponent::projectChanged()
    {
        if (! ws.isEmpty()) capturing = false;
        const bool empty = ws.isEmpty() && ! capturing; if (ws.isEmpty()) current = material;
        header.setBadge (ws.isEmpty() ? juce::String() : ws.project->name.substring (0, 28).trim().toUpperCase()); for (auto* c : std::initializer_list<juce::Component*> { &status, &undo, &redo, &exportButton }) c->setVisible (! empty); updateHeader();
        welcome.setVisible (empty); if (empty) welcome.refresh(); rail.setVisible (! empty); transport.setVisible (! empty);
        for (size_t i = 0; i < pages.size(); ++i) { const bool on = ! empty && (int) i == current; if (pages[i]->isVisible() != on) pages[i]->setVisible (on); } rail.setSelectedIndex (current); layout();
    }
    void MainComponent::showPage (int i) { if (ws.isEmpty()) return; current = juce::jlimit (0, (int) numPages - 1, i); rail.setSelectedIndex (current); for (size_t k = 0; k < pages.size(); ++k) pages[k]->setVisible ((int) k == current); }
    void MainComponent::layout()
    {
        auto area = content.getLocalBounds(); header.setBounds (area.removeFromTop (64)); footer.setBounds (area.removeFromBottom (24)); welcome.setBounds (area); overlay.setBounds (area); audioSettings.setBounds (content.getLocalBounds());
        rail.setBounds (area.removeFromLeft (djs::ui::DjsNavigationRail::width)); transport.setBounds (area.removeFromBottom (48)); for (auto* p : pages) p->setBounds (area.reduced (14, 12));
    }

    // ---- files -------------------------------------------------------------------------------------
    void MainComponent::choose (const juce::String& title, bool multiple, std::function<void (juce::Array<juce::File>)> done, const juce::String& kinds)
    {
        chooser = std::make_unique<juce::FileChooser> (title, juce::File(), kinds); chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | (multiple ? juce::FileBrowserComponent::canSelectMultipleItems : 0), [done] (const juce::FileChooser& c) { if (! c.getResults().isEmpty()) done (c.getResults()); });
    }
    void MainComponent::addAudio() { choose ("Choose a loop, or its tracks", true, [this] (auto f) { ws.importFiles (f); }); }
    void MainComponent::addReference() { choose ("Choose one or more finished songs", true, [this] (auto f) { ws.importReferences (f); }); }
    void MainComponent::open() { askToSave ([this] { choose ("Open a project", false, [this] (auto f) { ws.openProject (f[0]); }, "*.djsarch"); }); }
    void MainComponent::saveNow (std::function<void()> then) { if (ws.project->file == juce::File()) return saveAs (then); if (ws.save() && then) then(); updateHeader(); }
    void MainComponent::saveAs (std::function<void()> then)
    {
        auto folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("DJ Silverado Music/Arrangement Architect"); folder.createDirectory(); const auto start = ws.project->file != juce::File() ? ws.project->file : folder.getChildFile (juce::File::createLegalFileName (ws.project->name) + ".djsarch");
        chooser = std::make_unique<juce::FileChooser> ("Save the project", start, "*.djsarch"); chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this, then] (const juce::FileChooser& c) { if (c.getResult() != juce::File() && ws.saveProject (c.getResult().withFileExtension ("djsarch")) && then) then(); });
    }
    void MainComponent::askToSave (std::function<void()> then)
    {
        if (! ws.dirty() || ws.isEmpty()) return then();
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Save the changes to " + ws.project->name + "?").withMessage ("They will be lost if you do not save them.").withButton ("Save").withButton ("Don't save").withButton ("Cancel").withAssociatedComponent (this), [this, then] (int r) { if (r == 1) saveNow (then); else if (r == 2) { ws.discardRecovery(); then(); } });
    }
    void MainComponent::fileMenu()
    {
        juce::PopupMenu m, recent; const auto list = ws.recentProjects(); for (int i = 0; i < list.size(); ++i) recent.addItem (100 + i, juce::File (list[i]).getFileNameWithoutExtension()); const bool some = ! ws.isEmpty(), free = ! ws.busy();
        m.addItem (1, "New project", free); m.addItem (2, "Open...", free); m.addSubMenu ("Open recent", recent, free && ! list.isEmpty()); m.addSeparator(); m.addItem (3, "Save", some); m.addItem (4, "Save as...", some); m.addItem (5, "Copy the audio beside the project", some && free); m.addItem (6, "Check the project", some && free); m.addSeparator(); m.addItem (7, "Add audio...", free);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (file), [this, list] (int r)
        {
            if (r == 1) askToSave ([this] { ws.newProject(); }); if (r == 2) open(); if (r == 3) saveNow(); if (r == 4) saveAs(); if (r == 5) { if (ws.project->file == juce::File()) saveAs ([this] { ws.collect(); }); else ws.collect(); } if (r == 6) { const auto x = ws.verify(); ws.tell (x.isEmpty() ? "The project is in order" : x.joinIntoString (". "), ! x.isEmpty()); } if (r == 7) addAudio();
            if (r >= 100 && r - 100 < list.size()) { const juce::File f (list[r - 100]); askToSave ([this, f] { ws.openProject (f); }); }
        });
    }
    void MainComponent::exportTo (Workspace::ExportOptions o)
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose the folder for the export", juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this, o] (const juce::FileChooser& c)
        {
            const auto folder = c.getResult(); if (! folder.isDirectory() || ws.arrangement() == nullptr) return; const auto target = folder.getChildFile (juce::File::createLegalFileName (ws.project->name + " - " + ws.arrangement()->name)); if (! target.exists()) return ws.exportTo (folder, o);
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Replace what is there?").withMessage (target.getFileName() + " has been exported here before.").withButton ("Replace").withButton ("Cancel").withAssociatedComponent (this), [this, folder, o] (int r) { if (r == 1) ws.exportTo (folder, o); });
        });
    }
    void MainComponent::savePdf()
    {
        if (ws.arrangement() == nullptr) return; chooser = std::make_unique<juce::FileChooser> ("Save the guide", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (juce::File::createLegalFileName (ws.project->name) + " - how to rebuild it.pdf"), "*.pdf");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& c) { const auto f = c.getResult(); if (f == juce::File() || ws.arrangement() == nullptr) return; juce::String e; if (writeGuidePdf (f.withFileExtension ("pdf"), *ws.project, *ws.arrangement(), makeGuide (*ws.project, *ws.arrangement()), e)) ws.tell ("Saved " + f.getFileName()); else ws.tell (e, true); });
    }
    void MainComponent::receive (const juce::Array<juce::File>& list) { if (list.size() == 1 && list[0].hasFileExtension ("djsarch")) return askToSave ([this, f = list[0]] { ws.openProject (f); }); ws.importFiles (list); }
    void MainComponent::filesDropped (const juce::StringArray& files, int, int)
    {
        content.dropping = false; content.repaint(); juce::Array<juce::File> list; for (auto& f : files) list.add (juce::File (f)); if (! ws.isEmpty() && current == reference && ! list[0].hasFileExtension ("djsarch")) ws.importReferences (list); else receive (list);
    }

    bool MainComponent::keyPressed (const juce::KeyPress& key, juce::Component*)
    {
        if (dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr || juce::Component::getCurrentlyModalComponent() != nullptr) return false;
        const auto cmd = juce::ModifierKeys::commandModifier; const auto c = key.getTextCharacter(); const auto is = [&] (char k, int mods) { return key == juce::KeyPress (k, mods, 0); };
        if (ws.busy()) { if (key == juce::KeyPress::escapeKey) { ws.cancelJob(); return true; } return false; }
        if (audioSettings.isVisible()) return false;
        if (is ('o', cmd)) { open(); return true; } if (is ('n', cmd)) { askToSave ([this] { ws.newProject(); }); return true; } if (is ('i', cmd)) { addAudio(); return true; }
        if (ws.isEmpty()) return false;
        if (is ('s', cmd)) { saveNow(); return true; } if (is ('s', cmd | juce::ModifierKeys::shiftModifier)) { saveAs(); return true; } if (is ('z', cmd)) { ws.undo(); return true; } if (is ('z', cmd | juce::ModifierKeys::shiftModifier)) { ws.redo(); return true; } if (is ('e', cmd)) { showPage (exporting); return true; } if (is ('d', cmd)) { if (! ws.selection.empty()) ws.duplicateClips (ws.selection); return true; } if (is ('a', cmd) && current == arrange && ws.arrangement() != nullptr) { std::set<juce::String> all; for (auto& x : ws.arrangement()->clips) all.insert (x.id); ws.select (all); return true; }
        if (key.getModifiers().isCommandDown()) return false;
        if (key == juce::KeyPress::spaceKey) { ws.togglePlay(); return true; } if (key == juce::KeyPress::escapeKey) { ws.select ({}); return true; } if (key == juce::KeyPress::returnKey || key == juce::KeyPress::homeKey) { ws.seekBeat (0); return true; }
        if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey) { ws.deleteClips (ws.selection); return true; } const double bar = ws.project->beatsPerBar; if (key == juce::KeyPress::leftKey) { ws.seekBeat (ws.beat() - 4 * bar); return true; } if (key == juce::KeyPress::rightKey) { ws.seekBeat (ws.beat() + 4 * bar); return true; }
        if (c >= '1' && c <= '6') { showPage (c - '1'); return true; } if (c == 'l') { ws.setLoop (! ws.loop); return true; } if (c == 'z') { arrangePage.timeline.fit(); return true; } if (c == 's') { if (auto* k = ws.selectedClip()) ws.splitClip (k->id, ws.beat()); return true; } if (c == 'm') { if (auto* k = ws.selectedClip()) { const bool on = ! k->muted; ws.editClip (k->id, on ? "Mute" : "Unmute", [on] (Clip& x) { x.muted = on; }); } return true; } if (c == 'a') { ws.hear (0); return true; } if (c == 'b') { ws.hear (1); return true; }
        return false;
    }
}
