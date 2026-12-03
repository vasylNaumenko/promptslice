#pragma once

#include "Generator.h"

/** What a batch was asked for, written beside the takes it produced.

    A folder of wavs says what came out and nothing about what was wanted: the
    prompt that found a sound is exactly the thing worth having a week later,
    and it lived only in a text field that the next prompt overwrote. So it is
    written down where the sound is, and travels with it — copy the folder and
    the settings go too.

    It is read back to reopen a batch, which is why every field is validated on
    the way in: this file is beside a person's own samples, and they are free to
    edit it or to hand-assemble a folder that has no note at all.
*/
struct BatchNote
{
    juce::String prompt;
    int takes = Generator::defaultTakes;
    double lengthSeconds = 0;      ///< 0 means the service chose
    double promptInfluence = Generator::defaultInfluence;
    Generator::Model model = Generator::Model::automatic;
    int sampleRate = Generator::defaultSampleRate;

    /** What the batch cost, as the service counted it. Zero until it finishes. */
    int credits = 0;

    /** The request this note describes. What is not the note's business — the
        key, and which folder it lands in — is left to the caller, so there is
        one place that turns settings into a request and no field copied by
        hand between two structs that mean the same things. */
    Generator::Request asRequest() const;

    static juce::File fileIn (const juce::File& batchDir);

    /** The folder a batch asked for at `when` goes in: "<prompt> <stamp>",
        named after the prompt so a person can find it, and stamped so asking the
        same thing twice does not overwrite the first answer. The prompt is
        cleaned on the way: no separators, no control characters, no leading
        dot, at most sixty characters. */
    static juce::File folderFor (const juce::File& root, const juce::String& prompt,
                                 juce::Time when = juce::Time::getCurrentTime());

    /** The best a folder with no note can offer: its own name, with the stamp
        taken off the end. Folders are named by folderFor, so the name
        is a lossy copy of the prompt — cut to sixty characters and stripped of
        whatever the file system refused — but the stamp is not part of it and
        has no business in a field somebody may press Generate on.

        Left alone when the tail is not a stamp, because then the name is
        somebody's own and all of it is meant. */
    static juce::String promptFromFolderName (const juce::String& folderName);

    /** Replaces everything with what the note says, defaulting whatever it does
        not mention. False when there is no note to read, which is an ordinary
        answer: folders made before this existed have none. */
    bool readFrom (const juce::File& batchDir);

    /** False when it could not be written, which the caller has to say out
        loud: a batch whose note is missing looks exactly like a batch made
        before notes existed, and reopens with its folder name for a prompt. */
    bool writeTo (const juce::File& batchDir) const;
};
