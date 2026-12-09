// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later

#pragma once

#include <juce_core/juce_core.h>
#include <memory>
#include <vector>
#include "dsp/IRDesigner.h"

namespace skyloom
{
inline constexpr const char* kPackFileName = "Skyloom7.irpack";

struct IRSource
{
    juce::File file;
    const unsigned char* data = nullptr;
    size_t size = 0;
    juce::String fileName;

    bool isValid() const { return data != nullptr || file != juce::File(); }
    juce::int64 bytes() const { return data != nullptr ? (juce::int64) size : file.getSize(); }
};

struct Program
{
    juce::String id;
    juce::String category;
    int categoryOrder = 99;
    int number = 0;
    juce::String name;
    IRSource trueStereo;
    IRSource monoToStereo;
};

enum class Routing { TrueStereo = 0, MonoToStereo };

class Library
{
public:
    void scan (const juce::File& folder);
    bool scanPack (const juce::File& pack);
    bool isPack() const { return mapping != nullptr; }

    const std::vector<Program>& getPrograms() const { return programs; }
    const Program* find (const juce::String& id) const;
    int indexOf (const juce::String& id) const;
    juce::StringArray getCategories() const;
    juce::File getFolder() const { return folder; }

    const std::vector<int>& getErPatternPrograms() const { return erPatterns; }

    static int categoryOrderOf (const juce::String& category);

private:
    void build (const std::vector<IRSource>& sources);

    juce::File folder;
    std::shared_ptr<juce::MemoryMappedFile> mapping;
    std::vector<Program> programs;
    std::vector<int> erPatterns;
};

std::shared_ptr<concert7::SourceIR> loadProgram (const Program& program, Routing routing, double hostRate,
                                                 juce::String& error);

bool readProgramFile (const IRSource& source, std::array<std::vector<float>, 4>& channels, double& sampleRate,
                      Routing routing, juce::String& error);
}
