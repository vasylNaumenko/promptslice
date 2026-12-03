#include <juce_audio_formats/juce_audio_formats.h>

#include "Config.h"
#include "SliceExporter.h"

#if ! JUCE_WINDOWS
 #include <sys/stat.h>
#endif

// Checks the one piece of code that writes files a person keeps. Runs on a
// synthetic wav so it depends on nothing that was downloaded.

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        if (! ok)
            ++failures;

        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
    }

    void checkClose (double value, double expected, double tolerance, const juce::String& what)
    {
        check (std::abs (value - expected) <= tolerance,
               what + " (" + juce::String (value, 6) + " vs " + juce::String (expected, 6)
                   + " +/- " + juce::String (tolerance, 6) + ")");
    }

    constexpr double rate = 48000.0;
    constexpr double toneHz = 440.0;
    constexpr float amplitude = 0.5f;

    /** What every section works on: a two-second tone and a folder for cuts. */
    struct Bench
    {
        juce::AudioFormatManager formats;
        juce::File dir, source, slices;
    };

    juce::File writeTone (const juce::File& dir, double seconds)
    {
        const auto file = dir.getChildFile ("source.wav");
        const auto frames = (int) (seconds * rate);

        juce::AudioBuffer<float> buffer (2, frames);

        for (int i = 0; i < frames; ++i)
        {
            const auto v = amplitude * std::sin (2.0 * juce::MathConstants<double>::pi
                                                     * toneHz * (double) i / rate);
            buffer.setSample (0, i, (float) v);
            buffer.setSample (1, i, (float) v);
        }

        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);

        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                       .withSampleRate (rate)
                                                       .withNumChannels (2)
                                                       .withBitsPerSample (24));
        writer->writeFromAudioSampleBuffer (buffer, 0, frames);
        writer->flush();
        return file;
    }

    /** Both ends land on zero crossings and the tail fades. */
    void checkSnap (Bench& b)
    {
        // A start deliberately a quarter period past a crossing, so the requested
        // sample sits at the peak of the wave and a cut there would be a step.
        const double quarterPeriod = 0.25 / toneHz;
        const double askedStart = 0.5 + quarterPeriod;
        const double askedEnd = 1.2 + quarterPeriod;

        std::cout << "zero-crossing snap" << std::endl;
        const auto cut = SliceExporter::write (b.formats, b.source, b.slices, "tone 01", askedStart, askedEnd);
        check (cut.existsAsFile(), "slice was written");

        if (cut.existsAsFile())
        {
            std::unique_ptr<juce::AudioFormatReader> reader (b.formats.createReaderFor (cut));
            check (reader != nullptr, "slice can be read back");

            if (reader != nullptr)
            {
                const auto frames = (int) reader->lengthInSamples;
                juce::AudioBuffer<float> buffer (2, frames);
                reader->read (&buffer, 0, frames, 0, true, true);

                checkClose ((double) frames / rate, askedEnd - askedStart,
                            2.0 * SliceExporter::snapSeconds, "length is what was asked for");

                // One sample step of a 440 Hz wave is 0.058 rad, so a crossing can
                // be no further from zero than that times the amplitude.
                check (std::abs (buffer.getSample (0, 0)) < 0.05f,
                       "starts on a zero crossing, not mid-wave (first sample "
                           + juce::String (buffer.getSample (0, 0), 4) + ")");

                check (std::abs (buffer.getSample (0, frames - 1)) < 0.01f,
                       "ends silent after the fade (last sample "
                           + juce::String (buffer.getSample (0, frames - 1), 4) + ")");

                // The fade must not eat the slice: a millisecond out of seven
                // hundred is nothing. Measured as a peak over the middle third,
                // because any one sample of a sine can sit at zero by chance.
                const auto third = juce::jmax (1, frames / 3);
                const auto peak = buffer.findMinMax (0, third, third).getLength();

                checkClose (peak, 2.0f * amplitude, 0.02f, "the body of the slice is untouched");
            }
        }
    }

    /** Shorter than the snap window still means a file. */
    void checkShortSlices (Bench& b)
    {
        // Started at a peak, as in the snap check, so each end has to move.
        const double askedStart = 0.5 + 0.25 / toneHz;

        // A slice shorter than twice the snap window: each end used to be free to
        // travel the full radius, so they crossed and the write was abandoned.
        std::cout << "slices shorter than the snap window" << std::endl;

        for (const double span : { 0.004, 0.010, 0.019 })
        {
            const auto shortCut = SliceExporter::write (b.formats, b.source, b.slices, "short",
                                                        askedStart, askedStart + span);
            check (shortCut.existsAsFile(), "a " + juce::String (span * 1000.0, 0) + " ms slice is written");

            if (shortCut.existsAsFile())
            {
                std::unique_ptr<juce::AudioFormatReader> reader (b.formats.createReaderFor (shortCut));

                if (reader != nullptr)
                    checkClose ((double) reader->lengthInSamples / rate, span,
                                2.0 * SliceExporter::snapSeconds,
                                "  and it is about the length asked for");
            }

            shortCut.deleteFile();
        }
    }

    /** A second Cut continues the sequence instead of colliding. */
    void checkNumbering (Bench& b)
    {
        std::cout << "numbering" << std::endl;
        check (SliceExporter::nextIndexIn (b.slices, "tone") == 2,
               "continues after the slice already there");

        SliceExporter::write (b.formats, b.source, b.slices, "tone 02", 0.1, 0.2);
        SliceExporter::write (b.formats, b.source, b.slices, "tone 03", 0.3, 0.4);
        check (SliceExporter::nextIndexIn (b.slices, "tone") == 4, "continues after three");
        check (SliceExporter::nextIndexIn (b.slices, "other") == 1, "an unused name starts at one");

        check (! b.slices.getChildFile ("tone 01 (2).wav").existsAsFile(),
               "no collision-renamed duplicates");
    }

    /** Nothing is written for a range that is not one, or where no name is free. */
    void checkRefusals (Bench& b)
    {
        std::cout << "refusals" << std::endl;
        check (SliceExporter::write (b.formats, b.source, b.slices, "bad", 1.0, 1.0) == juce::File(),
               "an empty range writes nothing");
        check (SliceExporter::write (b.formats, b.source, b.slices, "bad", 1.5, 0.5) == juce::File(),
               "a reversed range writes nothing");


        std::cout << "a folder with no free name left" << std::endl;

        const auto full = b.dir.getChildFile ("full");
        full.createDirectory();
        full.getChildFile ("cut.wav").replaceWithText ("somebody's own file");

        for (int n = 2; n < 1000; ++n)
            full.getChildFile ("cut (" + juce::String (n) + ").wav").create();

        check (SliceExporter::write (b.formats, b.source, full, "cut", 0.1, 0.2) == juce::File(),
               "every name taken: nothing is written");
        check (full.getChildFile ("cut (999).wav").getSize() == 0
                   && full.getChildFile ("cut.wav").loadFileAsString() == "somebody's own file",
               "and nothing that was there is written over");
    }

    /** A cut is told apart by its whole first word. */
    void checkNaming (Bench& b)
    {
        std::cout << "naming" << std::endl;
        check (SliceExporter::isNamed (b.slices.getChildFile ("tone 01.wav"), "tone"),
               "a file written under a name is recognised by it");
        check (SliceExporter::isNamed (b.slices.getChildFile ("tone.wav"), "tone"),
               "and so is the bare name");
        check (! SliceExporter::isNamed (b.slices.getChildFile ("tonearm loop.wav"), "tone"),
               "a name that merely starts the same is not");
    }

    /** What Cut makes out of markers. */
    void checkStretches()
    {
        std::cout << "stretches between markers" << std::endl;

        check (SliceExporter::stretchesBetween ({}).isEmpty()
                   && SliceExporter::stretchesBetween ({ 0.4 }).isEmpty(),
               "fewer than two markers make no piece");

        const auto three = SliceExporter::stretchesBetween ({ 0.1, 0.5, 0.9 });
        check (three.size() == 2
                   && three[0] == juce::Range<double> (0.1, 0.5)
                   && three[1] == juce::Range<double> (0.5, 0.9),
               "three markers make two pieces, edge to edge");

        const auto twin = SliceExporter::stretchesBetween ({ 0.1, 0.5, 0.5 + SliceExporter::minCutSeconds / 2, 0.9 });
        check (twin.size() == 2 && twin[1].getEnd() > 0.89,
               "two markers closer than the minimum are not a piece of their own");
    }

    /** The row puts the newest at the end, whatever the names say. */
    void checkOrder (Bench& b)
    {
        std::cout << "order" << std::endl;
        {
            const auto ordered = b.dir.getChildFile ("ordered");
            ordered.createDirectory();

            // Written oldest first with the alphabet against it: "take" sorts after
            // "cut", so a listing that came back in this order can only have used
            // the clock. A whole second apart because that is the resolution the
            // file system stamps a birth time at.
            SliceExporter::write (b.formats, b.source, ordered, "take 01", 0.0, 0.1);
            juce::Thread::sleep (1100);
            SliceExporter::write (b.formats, b.source, ordered, "cut 01", 0.2, 0.3);

            const auto files = SliceExporter::wavsInOrder (ordered);

            check (files.size() == 2, "both are listed");
            check (files.size() == 2
                       && files[0].getFileNameWithoutExtension() == "take 01"
                       && files[1].getFileNameWithoutExtension() == "cut 01",
                   "oldest first, so the newer one is at the end even though it sorts first");

            check (SliceExporter::wavsInOrder (b.dir.getChildFile ("nowhere")).isEmpty(),
                   "a folder that is not there lists nothing");
        }
    }

    /** The settings file: prune, and a file broken by hand. */
    void checkSettings()
    {
        std::cout << "settings" << std::endl;
        {
            // Its own name under Application Support, so this cannot touch the
            // settings of an installed plugin.
            const juce::String appName { "PromptSliceSelfTest" };

            // Somewhere that exists on every platform, so the check below is about
            // the setting travelling rather than about path syntax.
            const auto marker = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                    .getChildFile ("promptslice-download-dir");

            {
                Config first (appName);
                first.set ("stale", "left over from a version that read it");
                first.setDownloadDir (marker);
            }

            Config second (appName);
            check (second.text ("stale").isNotEmpty(), "an undeclared key survives until pruned");

            second.ensure ("declared", 7);
            second.prune();

            check (second.text ("stale").isEmpty(), "prune drops what was never declared");
            check ((int) second.get ("declared") == 7, "and keeps what was");
            // Compared as files rather than as strings. "/tmp/..." is not an
            // absolute path on Windows, so juce::File resolves it against the
            // current drive and hands back "C:\tmp\..." -- which is the file
            // system being reasonable and the assertion being written on a Mac.
            check (second.downloadDir() == marker,
                   "including the key the settings class declares for itself");

            // Read back from disk rather than from memory: prune has to have
            // written, or the keys come back on the next launch.
            Config reread (appName);
            check (reread.text ("stale").isEmpty(), "and the file on disk agrees");

            second.configFile().getParentDirectory().deleteRecursively();
        }

        std::cout << "who may read the settings file" << std::endl;
       #if ! JUCE_WINDOWS
        {
            const juce::String appName { "PromptSliceSelfTest" };
            const auto file = Config (appName).configFile();

            struct stat info {};
            check (::stat (file.getFullPathName().toRawUTF8(), &info) == 0
                       && (info.st_mode & 0777) == 0600,
                   "only its owner, because the key is in it");

            // One left readable by an older version is tightened on reading,
            // since a file nothing changes is never saved again.
            ::chmod (file.getFullPathName().toRawUTF8(), 0644);
            Config reread (appName);
            check (::stat (file.getFullPathName().toRawUTF8(), &info) == 0
                       && (info.st_mode & 0777) == 0600,
                   "and a file an older version left readable is tightened when read");

            file.getParentDirectory().deleteRecursively();
        }
       #endif

        std::cout << "a settings file that is not JSON" << std::endl;
        {
            const juce::String appName { "PromptSliceSelfTest" };
            const auto file = Config (appName).configFile();
            const auto aside = file.getSiblingFile ("config.broken.json");
            aside.deleteFile();

            file.replaceWithText (R"({"api_key": "kept", "download_dir": )");

            Config reread (appName);
            check (reread.problem().isNotEmpty(), "it says so: " + reread.problem());
            check (aside.loadFileAsString().contains ("kept"), "the broken file is kept aside, key and all");
            check (juce::JSON::parse (file.loadFileAsString()).getDynamicObject() != nullptr,
                   "and the file in its place reads as JSON again");

            // Valid, but far past anything a settings file is: not loaded, and
            // kept aside like a broken one rather than written over.
            aside.deleteFile();
            file.replaceWithText ("{\"api_key\": \"kept\", \"pad\": \""
                                      + juce::String::repeatedString ("x", 70000) + "\"}");

            Config oversized (appName);
            check (oversized.problem().isNotEmpty() && aside.existsAsFile(),
                   "an oversized settings file is set aside too");

            file.getParentDirectory().deleteRecursively();
        }
    }
}

int main()
{
    Bench b;
    b.formats.registerBasicFormats();

    b.dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("promptslice-slice-test");
    b.dir.deleteRecursively();
    b.dir.createDirectory();

    b.source = writeTone (b.dir, 2.0);
    b.slices = b.dir.getChildFile ("slices");

    // In this order: numbering counts on the cut the snap check leaves behind.
    checkSnap (b);
    checkShortSlices (b);
    checkNumbering (b);
    checkRefusals (b);
    checkNaming (b);
    checkStretches();
    checkOrder (b);
    checkSettings();

    b.dir.deleteRecursively();

    std::cout << (failures == 0 ? "ALL PASS" : juce::String (failures) + " FAILED") << std::endl;
    return failures;
}
