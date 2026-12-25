#pragma once
#include <string>
#include <vector>

// Compares the SDK this was built with against the running game, before anything is hooked
namespace SdkCheck
{
    enum class Result {
        Match,
        NotReady,   // The game's data isn't there (yet)
        Mismatch
    };

    // Problems explains a Mismatch or NotReady in plain words
    Result Run(std::vector<std::string>& Problems);
}
