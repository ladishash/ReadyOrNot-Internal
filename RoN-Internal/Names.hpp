#pragma once
#include <string>

// Turns the game's internal text into something readable. No SDK needed, so it can be tested alone.
namespace Names
{
    inline std::string Trim(const std::string& Text)
    {
        const char* Blank = " \t\r\n";
        const size_t First = Text.find_first_not_of(Blank);
        if (First == std::string::npos) return "";
        return Text.substr(First, Text.find_last_not_of(Blank) - First + 1);
    }

    // "BP_Weapon_AK47_V2_C" -> "AK47 V2"
    inline std::string FromClassName(std::string Name)
    {
        if (Name.size() > 2 && Name.ends_with("_C")) Name.resize(Name.size() - 2);
        for (const char* Prefix : { "BP_", "Weapon_", "Evidence_" })
        {
            const std::string P = Prefix;
            if (Name.size() > P.size() && Name.starts_with(P)) Name.erase(0, P.size());
        }
        for (char& C : Name) if (C == '_') C = ' ';
        return Trim(Name);
    }
}
