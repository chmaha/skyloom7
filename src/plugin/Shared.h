// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later

#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <atomic>
#include <mutex>
#include "Parameters.h"
#include "skyloom/Library.h"
#include "CapturesInstaller.h"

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

    juce::File getIRFolder (bool useCaptures) const { return useCaptures && hasCaptures() ? captures.getCapturesFolder() : irFolder; }
    bool hasCaptures() const { return capturesReady.load (std::memory_order_acquire); }
    bool addCaptures (const juce::File& folder);
    CapturesInstaller& getInstaller() { return installer; }
    const CaptureLevels* levelsFor (const Program& program) const;
    int numLevelPrograms() const;
    const Library& getLibrary (bool useCaptures) const { return useCaptures && hasCaptures() ? captures : library; }
    juce::String getDefaultProgramId (bool useCaptures) const;
    juce::String getErPatternProgramId (int pattern, bool useCaptures) const;

    concert7::GroupMask getKeptGroups() const;
    void setKeptGroups (concert7::GroupMask mask);
    bool isKept (concert7::ParamGroup g) const { return (getKeptGroups() & concert7::groupBit (g)) != 0; }

private:
    juce::File irFolder;
    Library library, captures;
    std::atomic<bool> capturesReady { false };
    bool levelsOn = true;
    CapturesInstaller installer;
    std::unique_ptr<juce::PropertiesFile> settings;
    mutable std::mutex lock;
};
}
