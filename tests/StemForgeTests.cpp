#include <JuceHeader.h>
#include "../src/StemTypes.h"

int main()
{
    static_assert (stemforge::stemCount == 6);
    jassert (juce::String (stemforge::stemNames[0]) == "vocals");
    jassert (juce::String (stemforge::stemNames[5]) == "other");

    stemforge::StemMixState defaultState;
    jassert (defaultState.gain == 1.0f);
    jassert (! defaultState.muted);
    jassert (! defaultState.solo);

    for (std::size_t index = 0; index < stemforge::stemCount; ++index)
        jassert (stemforge::displayName (index).isNotEmpty());

    return 0;
}
