#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include "BatchNote.h"
#include "Generator.h"

// Makes one real request to ElevenLabs and checks that what comes back is a wav
// the rest of the tool can open. Skips with a reason when there is no key, the
// way an integration test should -- the key belongs in the environment and
// never in the repository:
//
//   ELEVENLABS_API_KEY=... ./GenTest

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        if (! ok)
            ++failures;

        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
    }

    /** These go through JSON as text and come back as doubles, so they are
        compared as measurements rather than as bit patterns -- which is also
        what the float-equal warning is asking for. */
    bool near (double a, double b) { return std::abs (a - b) < 1.0e-9; }

    /** The note beside the takes: no key and no network needed. */
    void checkBatchNote (const juce::File& dir)
    {
        // The note goes first and runs whatever else happens: it needs no key and
        // no network, and it is the piece that fails quietly -- a field that stops
        // travelling reopens a batch with somebody else's settings and says
        // nothing about it.
        std::cout << "the batch note" << std::endl;

        {
            BatchNote missing;
            check (! missing.readFrom (dir), "a folder with no note says so");
        }

        {
            BatchNote written;
            written.prompt = "metal door slam";
            written.takes = 4;
            written.lengthSeconds = 2.5;
            written.promptInfluence = 0.75;
            written.model = Generator::Model::v3;
            written.sampleRate = 44100;
            written.credits = 80;
            written.writeTo (dir);

            BatchNote read;
            check (read.readFrom (dir), "a note that was written is read back");
            check (read.prompt == written.prompt, "the prompt survives: " + read.prompt);
            check (read.takes == 4 && read.credits == 80, "the counts survive");
            check (near (read.lengthSeconds, written.lengthSeconds)
                       && near (read.promptInfluence, written.promptInfluence),
                   "the two fractions survive");
            check (read.model == Generator::Model::v3, "the model survives");
            check (read.sampleRate == 44100, "the rate survives");
        }

        {
            // Auto is the empty string on the wire and in the note, which is the
            // one value that could be mistaken for "no answer" on the way back.
            BatchNote automatic;
            automatic.model = Generator::Model::automatic;
            automatic.writeTo (dir);

            BatchNote read;
            read.model = Generator::Model::v2;      // so a failure to read shows
            check (read.readFrom (dir) && read.model == Generator::Model::automatic,
                   "Auto reopens as Auto rather than as a model");
        }

        {
            // A note somebody edited by hand, which is the point of it being plain
            // text beside their samples.
            BatchNote::fileIn (dir).replaceWithText (R"({"prompt": "half a note",)"
                                                     R"( "takes": 99, "sample_rate": 12345})");

            BatchNote read;
            read.credits = 7;                       // must be cleared by the read
            check (read.readFrom (dir), "a hand-edited note is still a note");
            check (read.prompt == "half a note", "what it does say is taken");
            check (read.takes == Generator::maxTakes, "a count past the limit is clamped, not obeyed");
            check (read.sampleRate == Generator::defaultSampleRate, "a rate the endpoint has no name for is refused");
            check (near (read.promptInfluence, Generator::defaultInfluence) && read.credits == 0,
                   "and what it leaves out comes back as the default");
        }

        {
            // A note far larger than any note is not read: it sits in folders a
            // person may have been handed, and reading it would mean loading it.
            BatchNote::fileIn (dir).replaceWithText ("{\"prompt\": \"" + juce::String::repeatedString ("x", 70000) + "\"}");

            BatchNote read;
            check (! read.readFrom (dir), "an oversized note is refused rather than loaded");
            BatchNote::fileIn (dir).deleteFile();
        }

        {
            // The folder a batch lands in is named from the prompt, which is text
            // anybody can type or put in a note.
            const juce::Time when (2026, 7, 15, 13, 29, 33);    // months count from zero

            check (BatchNote::folderFor (dir, "metal door slam", when).getFileName()
                       == "metal door slam 2026-08-15 132933",
                   "a folder is named after its prompt and stamped");

            check (BatchNote::folderFor (dir, "../../up/and\\out", when).getParentDirectory() == dir,
                   "no prompt reaches outside the folder it is given");

            check (BatchNote::folderFor (dir, "tab\there\nand\rthere", when).getFileName()
                       == "tab here and there 2026-08-15 132933",
                   "control characters become spaces");

            check (BatchNote::folderFor (dir, "..hidden", when).getFileName()
                       == "hidden 2026-08-15 132933",
                   "a leading dot is dropped, so the folder is not hidden");

            check (BatchNote::folderFor (dir, "///", when).getFileName() == "prompt 2026-08-15 132933",
                   "a prompt with nothing legal in it still gets a name");

            check (BatchNote::promptFromFolderName (BatchNote::folderFor (dir, "glass shatter", when).getFileName())
                       == "glass shatter",
                   "and the name reads back as the prompt");
        }

        {
            // What a folder made before notes existed has to fall back to.
            check (BatchNote::promptFromFolderName ("metal door slam 2026-08-15 132933")
                       == "metal door slam",
                   "a folder name gives its prompt back without the stamp");

            check (BatchNote::promptFromFolderName ("2026 tape loops")
                       == "2026 tape loops",
                   "a name that only looks numeric is left whole");

            check (BatchNote::promptFromFolderName ("drums 2026-08-15 13293")
                       == "drums 2026-08-15 13293",
                   "a tail that is nearly a stamp is not one");

            check (BatchNote::promptFromFolderName ("2026-08-15 132933")
                       == "2026-08-15 132933",
                   "a name that is only a stamp keeps it, rather than becoming nothing");
        }
    }

    /** What a take looks like on disk: a wav at the rate asked for. */
    void checkTakeFile (const juce::File& file, int askedRate)
    {
        check (file.existsAsFile(), "the file is on disk");

        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        check (reader != nullptr, "the wav header we wrote is readable");

        if (reader != nullptr)
        {
            // Compared as a whole number: a rate is one, and comparing the
            // double directly is what the float-equal warning is about.
            check ((int) reader->sampleRate == askedRate,
                   "written at the rate that was asked for (" + juce::String (reader->sampleRate) + ")");
            check (reader->numChannels == 2,
                   "stereo (" + juce::String ((int) reader->numChannels) + ")");
            check (reader->bitsPerSample == 16,
                   "16-bit (" + juce::String ((int) reader->bitsPerSample) + ")");

            const auto seconds = (double) reader->lengthInSamples / reader->sampleRate;
            check (seconds > 0.2 && seconds < 1.5,
                   "about the length asked for (" + juce::String (seconds, 3) + " s)");

            juce::AudioBuffer<float> buffer (2, (int) reader->lengthInSamples);
            reader->read (&buffer, 0, (int) reader->lengthInSamples, 0, true, true);

            // The question is whether anything came back at all, not whether it
            // was loud: the service returns whatever it thinks the prompt asks
            // for, and a genuinely quiet one-shot has measured 0.0010 here --
            // which is where this threshold used to sit, so it nearly failed on
            // a take that was perfectly good.
            const auto peak = buffer.getMagnitude (0, buffer.getNumSamples());
            check (peak > 1.0e-5f,
                   "there is sound in it, not silence (peak " + juce::String (peak, 5) + ")");
        }
    }

    /** One real request, half a second long. */
    void checkOneTake (const juce::String& key, const juce::File& dir)
    {
        // Declared before the generator on purpose: the callbacks capture these by
        // reference, and ~Generator runs last, after a request that is still in the
        // air. The other order lets a late callback write into destroyed locals.
        juce::Array<juce::File> takes;
        bool finished = false, ok = false;
        int spent = 0;
        juce::String message;

        Generator maker;

        maker.onTake = [&] (juce::File take, int, int, int credits)
        {
            takes.add (take);
            spent += credits;
        };

        maker.onFinished = [&] (bool good, juce::String text)
        {
            ok = good;
            message = text;
            finished = true;
        };

        // Asked at a rate that is not the one the wav writer used to be nailed to,
        // so a quality setting that quietly stopped travelling shows up as a file
        // at the wrong rate rather than as nothing at all.
        const auto askedRate = 44100;

        Generator::Request request;
        request.prompt = "short soft ui click";
        request.apiKey = key;
        request.dir = dir;
        request.count = 1;
        request.durationSeconds = 0.5;
        request.promptInfluence = 0.3;
        request.model = Generator::Model::v2;
        request.sampleRate = askedRate;

        std::cout << "one take, half a second" << std::endl;
        maker.start (request);

        // The hi-res counter is a double and does not wrap; the 32-bit one does,
        // roughly every 49 days of uptime, and a deadline computed across the wrap
        // is already in the past.
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + 120000.0;

        while (! finished && juce::Time::getMillisecondCounterHiRes() < deadline)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

        check (finished, "the request finished inside two minutes");
        check (ok, "it succeeded" + juce::String (ok ? "" : ": " + message));
        check (takes.size() == 1, "one take was announced");

        // The service reports the cost per request; without it the plugin would be
        // guessing at a price list, so an absent header has to fail here.
        check (spent > 0, "the take reported what it cost (" + juce::String (spent) + " credits)");
        check (message.contains (juce::String (spent)),
               "and the finished message names it: " + message);

        if (! takes.isEmpty())
            checkTakeFile (takes[0], askedRate);
    }

    /** The account question, answered one way or another. */
    void checkBalance (const juce::String& key)
    {
        // What a key is allowed to read differs per key, so this checks that the
        // question is answered rather than which answer comes back: a figure, or a
        // reason there is none. Silence is the only failure.
        std::cout << "the balance" << std::endl;

        // Declared before the generator, for the same reason as in the take check.
        Generator::Balance balance;
        auto answered = false;

        Generator maker;
        maker.onBalance = [&] (Generator::Balance b) { balance = std::move (b); answered = true; };
        maker.refreshBalance (key);

        const auto balanceDeadline = juce::Time::getMillisecondCounterHiRes() + 40000.0;

        while (! answered && juce::Time::getMillisecondCounterHiRes() < balanceDeadline)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

        check (answered, "the question was answered");

        using Kind = Generator::Balance::Kind;

        // Which answer came back is printed, the figures in it are not: this
        // runs in CI on a public repository, where anybody can read the log,
        // and an account's balance is nobody else's business.
        if (balance.kind == Kind::remaining)
            check (balance.limit > 0, "the account says what is left");
        else if (balance.kind == Kind::spent)
            check (balance.days > 0, "the account is closed to this key, so it says what it spent");
        else
            check (balance.note.isNotEmpty(), "nothing readable, and it says why: " + balance.note);
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("promptslice-gen-test");
    dir.deleteRecursively();
    dir.createDirectory();

    checkBatchNote (dir);
    dir.deleteRecursively();

    const auto key = juce::SystemStats::getEnvironmentVariable ("ELEVENLABS_API_KEY", {}).trim();

    if (key.isEmpty())
    {
        std::cout << "SKIP the rest: no ELEVENLABS_API_KEY in the environment" << std::endl;
    }
    else
    {
        checkOneTake (key, dir);
        dir.deleteRecursively();
        checkBalance (key);
    }

    std::cout << (failures == 0 ? "ALL PASS" : juce::String (failures) + " FAILED") << std::endl;
    return failures;
}
