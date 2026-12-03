#include "Config.h"

namespace
{
    constexpr auto keyDownloadDir = "download_dir";

    juce::File defaultDownloadDir (const juce::String& appName)
    {
        return juce::File::getSpecialLocation (juce::File::userMusicDirectory)
                   .getChildFile (appName);
    }
}

Config::Config (const juce::String& appName) : name (appName)
{
    const auto file = configFile();

    if (file.existsAsFile())
    {
        const auto text = file.loadFileAsString();

        // The parsed var has to outlive the assignment. Written as one
        // expression it does not: the temporary dies at the end of the
        // condition, taking the object with it, and the pointer that survives
        // into the body points at freed memory.
        const auto parsed = juce::JSON::parse (text);

        if (auto* obj = parsed.getDynamicObject())
        {
            settings = obj;
        }
        else if (text.trim().isNotEmpty())
        {
            // Moved aside rather than written over. The defaults below are about
            // to be saved, and a file somebody broke with one stray comma still
            // holds their key -- overwriting it would lose that in silence.
            const auto aside = file.getSiblingFile ("config.broken.json").getNonexistentSibling();
            file.moveFileTo (aside);
            readProblem = "The settings file could not be read, so it was kept as "
                              + aside.getFileName() + " and defaults were written in its place.";
        }
    }

    if (settings == nullptr)
        settings = new juce::DynamicObject();

    ensure (keyDownloadDir, defaultDownloadDir (appName).getFullPathName());
}

void Config::ensure (const juce::String& key, const juce::var& defaultValue)
{
    declared.addIfNotAlreadyThere (key);

    // Filling in what the file did not say, so a hand-edited config can carry
    // one key and still be complete.
    if (! settings->hasProperty (key))
    {
        settings->setProperty (key, defaultValue);
        save();
    }
}

void Config::prune()
{
    juce::StringArray dead;

    for (const auto& property : settings->getProperties())
        if (! declared.contains (property.name.toString()))
            dead.add (property.name.toString());

    if (dead.isEmpty())
        return;

    // Gathered first and removed after: removing while walking the same set
    // skips entries, and a key that survived a prune would come back next time
    // looking deliberate.
    for (const auto& key : dead)
        settings->removeProperty (key);

    save();
}

juce::var Config::get (const juce::String& key) const
{
    return settings->getProperty (key);
}

void Config::set (const juce::String& key, const juce::var& value)
{
    settings->setProperty (key, value);
    save();
}

juce::String Config::text (const juce::String& key) const
{
    return get (key).toString().trim();
}

juce::File Config::configFile() const
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);

   #if JUCE_MAC
    // On macOS that special location is ~/Library, and settings live one level
    // in from there. Everywhere else it already is the settings folder --
    // %APPDATA% on Windows, ~/.config on Linux -- so a segment named after
    // Apple's layout would be a folder nobody else has a reason to look in.
    dir = dir.getChildFile ("Application Support");
   #endif

    return dir.getChildFile (name).getChildFile ("config.json");
}

void Config::save() const
{
    const auto file = configFile();
    file.getParentDirectory().createDirectory();
    file.replaceWithText (juce::JSON::toString (juce::var (settings.get()), false));
}

juce::File Config::downloadDir() const
{
    const auto path = text (keyDownloadDir);
    return path.isNotEmpty() ? juce::File (path) : defaultDownloadDir (name);
}

void Config::setDownloadDir (const juce::File& dir)
{
    set (keyDownloadDir, dir.getFullPathName());
}
