#pragma once

#include "../Shared/SliceProcessor.h"
#include "BatchNote.h"
#include "Generator.h"

/** PromptSlice: type what the sound should be, get several takes, keep the one
    that works.

    Everything after a wav exists is SliceProcessor's — playing, markers, the
    selection, cutting. What is here is the asking.
*/
class PromptProcessor final : public SliceProcessor
{
public:
    PromptProcessor();

    void generate (const juce::String& prompt, int count,
                   double durationSeconds, double promptInfluence);

    bool isGenerating() const { return maker.isBusy(); }

    /** The key lives in this plugin's settings file and nowhere else — never in
        a project, never in the repository. */
    juce::String apiKey() const;
    void setApiKey (const juce::String& key);
    void cancelGeneration();

    /** Which model answers, and at what rate the wav is written. Both are
        settled once rather than chosen per prompt, so they live in the settings
        file beside the key. */
    Generator::Model model() const;
    void setModel (Generator::Model);
    int outputRate() const;
    void setOutputRate (int rate);

    /** How many files the current batch has in it — takes as they arrive, and
        everything already there when one is opened, cuts included. A count
        rather than a "still generating" flag: the last take is announced and
        the batch ends in the same breath, so anything watching a flag misses
        it. What reads this wants to know that the row changed, not what it
        changed to. */
    int filesLanded() const { return landed; }

    /** What the batch has cost so far, as the service counted it. */
    int creditsSpent() const { return spent; }

    /** What the account has left, when the key is allowed to ask. */
    const Generator::Balance& balance() const { return accountBalance; }
    void refreshBalance();

    /** Opens a batch made earlier: its takes come back in the row and the
        settings that produced them come back on the controls, out of the note
        written beside them. */
    void loadBatch (const juce::File& dir);

    /** Lets go of the current batch — the prompt and the row, not the files,
        which stay where they are and are reachable through loadBatch. The
        settings are deliberately left standing: clearing what you are working
        with is not what "start another one" means. */
    void newBatch();

    /** The folder the current batch of takes is in. Cut pieces go in beside
        them, so one row shows everything a person can drag out. */
    juce::File takesDir() const { return batchDir; }

    /** What the current batch was asked for. The window reads its controls
        back from this whenever the batch changes under it. */
    const BatchNote& batch() const { return note; }
    juce::String lastPrompt() const { return note.prompt; }

    const juce::String getName() const override { return "PromptSlice"; }

    /** Defined in PluginEntry.cpp, beside the plugin's own entry point, so the
        processor does not have to know the window to be built. */
    juce::AudioProcessorEditor* createEditor() override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

private:
    void takeLanded (const juce::File& take, int index, int total, int credits);
    void batchFinished (bool ok, juce::String message);

    Generator maker;
    juce::File batchDir;
    BatchNote note;

    int landed = 0;
    int spent = 0;
    Generator::Balance accountBalance;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PromptProcessor)
};
