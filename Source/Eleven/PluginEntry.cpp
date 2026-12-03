#include "PromptEditor.h"
#include "PromptProcessor.h"

// The two places JUCE asks for a concrete class: the plugin itself and its
// window. Kept here, out of PromptProcessor.cpp, so the processor needs nothing
// from the window and the window is the only half that knows both.

juce::AudioProcessorEditor* PromptProcessor::createEditor()
{
    return new PromptEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PromptProcessor();
}
