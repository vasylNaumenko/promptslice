#pragma once

#include <juce_core/juce_core.h>

/** Settings read from a JSON file when a plugin instance is created.

    The download folder is the one setting declared here: everything a run
    produces lands in a subfolder of it, so a project never keeps media of its
    own. Everything else is declared by the processor that reads it, with
    ensure(), so the file holds exactly the keys something actually reads.

    Each plugin instance holds its own copy. Two instances that both change a
    setting will overwrite each other, which is the honest behaviour for a file
    a person is also free to edit by hand.

    Not thread safe, and it does not need to be: work that leaves the message
    thread takes a copy of what it needs with it.
*/
class Config
{
public:
    /** appName picks the folder the settings file lives in. */
    explicit Config (const juce::String& appName);

    /** Declares a key the plugin uses, writing the default if the file does
        not already carry it. */
    void ensure (const juce::String& key, const juce::var& defaultValue);

    /** Drops everything that was not declared. Called by the owner once its own
        ensure() calls are done, because only the owner knows when that is.

        This file outlives the code that wrote it, and a plugin that stops
        reading a setting would otherwise leave it sitting there looking live. */
    void prune();

    juce::var get (const juce::String& key) const;
    void set (const juce::String& key, const juce::var& value);

    /** Convenience for the common case: a trimmed string, empty when unset. */
    juce::String text (const juce::String& key) const;

    juce::File downloadDir() const;
    void setDownloadDir (const juce::File& dir);

    juce::File configFile() const;

    /** What went wrong reading the file, or empty. A file that is there but is
        not JSON is moved aside before defaults are written in its place, so a
        typo made by hand costs a fix rather than the key it held. */
    juce::String problem() const { return readProblem; }

    void save() const;

private:
    juce::DynamicObject::Ptr settings;
    juce::String name;
    juce::String readProblem;

    /** Every key ensure() has been told about, which is the whole of what this
        plugin reads. */
    juce::StringArray declared;
};
