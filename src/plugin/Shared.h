// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later

#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <mutex>
#include "Parameters.h"
#include "skyloom/Library.h"

namespace skyloom
{
class Shared
{
public:
    Shared();

    static juce::Array<juce::File> irLocations();
    static juce::File loadLibrary (Library& library);
    static bool looksLikeLibrary (const juce::File& folder);
    static juce::File findCaptures (const juce::File& saved);

    juce::File getIRFolder() const { return library.usesCaptures() ? library.getCapturesFolder() : irFolder; }
    bool hasLibrary() const { return ! library.getPrograms().empty(); }
    const Library& getLibrary() const { return library; }
    juce::String getDefaultProgramId() const;
    juce::String getErPatternProgramId (int pattern) const;

    concert7::GroupMask getKeptGroups() const;
    void setKeptGroups (concert7::GroupMask mask);
    bool isKept (concert7::ParamGroup g) const { return (getKeptGroups() & concert7::groupBit (g)) != 0; }

private:
    juce::File irFolder;
    Library library;
    std::unique_ptr<juce::PropertiesFile> settings;
    mutable std::mutex lock;
};
}
