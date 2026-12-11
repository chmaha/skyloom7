// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later

#pragma once

#include <juce_core/juce_core.h>
#include <cmath>
#include <map>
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

struct Captures
{
    juce::File folder;
    juce::String bank;
    juce::String name;
    std::vector<juce::File> heads, tails;

    bool isValid() const { return ! heads.empty() && heads.size() == tails.size(); }
};

struct CaptureLevels
{
    float headDb = 0.0f, tailDb = 0.0f, masterDb = 0.0f;

    static float gain (float db) { return db <= -100.0f || db == -20.0f ? 0.0f : std::pow (10.0f, db * 0.05f); }
    float headGain() const { return gain (headDb) * gain (masterDb); }
    float tailGain() const { return gain (tailDb) * gain (masterDb); }
};

using LevelTable = std::map<juce::String, CaptureLevels>;

struct Program
{
    juce::String id;
    juce::String category;
    int categoryOrder = 99;
    int number = 0;
    juce::String name;
    IRSource trueStereo;
    IRSource monoToStereo;
    Captures captures;

    bool hasCaptures() const { return captures.isValid(); }
};

enum class Routing { TrueStereo = 0, MonoToStereo };

class Library
{
public:
    void scan (const juce::File& folder);
    bool scanPack (const juce::File& pack);
    bool isPack() const { return mapping != nullptr; }

    static std::vector<Captures> scanCaptures (const juce::File& root);
    static bool looksLikeCaptures (const juce::File& root);
    void useCaptures (const juce::File& root);
    bool usesCaptures() const { return capturesFolder != juce::File(); }
    juce::File getCapturesFolder() const { return capturesFolder; }
    int numCapturePrograms() const;

    const std::vector<Program>& getPrograms() const { return programs; }
    const Program* find (const juce::String& id) const;
    int indexOf (const juce::String& id) const;
    juce::StringArray getCategories() const;
    juce::File getFolder() const { return folder; }

    const std::vector<int>& getErPatternPrograms() const { return erPatterns; }

    static int categoryOrderOf (const juce::String& category);

private:
    void build (const std::vector<IRSource>& sources);

    juce::File folder, capturesFolder;
    std::shared_ptr<juce::MemoryMappedFile> mapping;
    std::vector<Program> programs;
    std::vector<int> erPatterns;
};

std::shared_ptr<concert7::SourceIR> loadProgram (const Program& program, Routing routing, double hostRate,
                                                 juce::String& error, bool allCaptures = true,
                                                 const CaptureLevels* levels = nullptr);

juce::String levelKey (const Program& program);

bool readProgramFile (const IRSource& source, std::array<std::vector<float>, 4>& channels, double& sampleRate,
                      Routing routing, juce::String& error);
}
