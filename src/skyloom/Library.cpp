// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later

#include "Library.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <map>
#include <cstring>

using namespace juce;

namespace skyloom
{
int Library::categoryOrderOf (const String& category)
{
    static const char* const order[] = { "Halls", "Plates", "Rooms", "Chambers", "Ambiences", "Spaces" };
    for (int i = 0; i < (int) std::size (order); ++i)
        if (category == order[i]) return i + 1;
    return 99;
}

void Library::scan (const File& f)
{
    folder = f;
    mapping.reset();
    std::vector<IRSource> sources;
    for (const auto& entry : RangedDirectoryIterator (folder, false, "*.flac", File::findFiles))
    {
        IRSource src;
        src.file = entry.getFile();
        src.fileName = src.file.getFileName();
        sources.push_back (src);
    }
    build (sources);
}

bool Library::scanPack (const File& pack)
{
    auto map = std::make_shared<MemoryMappedFile> (pack, MemoryMappedFile::readOnly);
    const auto* base = static_cast<const unsigned char*> (map->getData());
    const uint64 total = (uint64) map->getSize();
    if (base == nullptr || total < 16 || std::memcmp (base, "SK7IRPK1", 8) != 0) return false;
    auto get = [&] (uint64 at, int bytes) {
        uint64 v = 0;
        for (int i = 0; i < bytes; ++i) v |= (uint64) base[at + (uint64) i] << (8 * i);
        return v;
    };
    const auto count = get (8, 4);
    uint64 at = 16;
    std::vector<IRSource> sources;
    for (uint64 i = 0; i < count; ++i)
    {
        if (at + 2 > total) return false;
        const auto len = get (at, 2);
        if (at + 2 + len + 16 > total) return false;
        IRSource src;
        src.fileName = String::fromUTF8 (reinterpret_cast<const char*> (base + at + 2), (int) len);
        const auto offset = get (at + 2 + len, 8), size = get (at + 10 + len, 8);
        if (offset > total || size > total - offset) return false;
        src.data = base + offset;
        src.size = (size_t) size;
        src.file = pack;
        sources.push_back (src);
        at += 18 + len;
    }
    if (sources.empty()) return false;
    folder = pack;
    mapping = map;
    build (sources);
    return ! programs.empty();
}

void Library::build (const std::vector<IRSource>& sources)
{
    programs.clear();
    erPatterns.clear();

    std::map<String, Program> byId;
    for (const auto& source : sources)
    {
        auto stem = source.fileName.upToLastOccurrenceOf (".", false, false);
        if (! stem.contains (" - ")) continue;
        const bool ms = stem.endsWith (" ms");
        if (ms) stem = stem.dropLastCharacters (3);
        const auto category = stem.upToFirstOccurrenceOf (" - ", false, false).trim();
        const auto name = stem.fromFirstOccurrenceOf (" - ", false, false).trim();
        if (category.isEmpty() || name.isEmpty()) continue;

        const auto id = category + "/" + name;
        auto& p = byId[id];
        p.id = id;
        p.category = category;
        p.categoryOrder = categoryOrderOf (category);
        p.name = name;
        (ms ? p.monoToStereo : p.trueStereo) = source;
    }

    for (auto& [id, p] : byId)
        if (p.trueStereo.isValid() || p.monoToStereo.isValid())
            programs.push_back (p);

    std::sort (programs.begin(), programs.end(), [] (const Program& a, const Program& b) {
        if (a.categoryOrder != b.categoryOrder) return a.categoryOrder < b.categoryOrder;
        if (a.category != b.category) return a.category < b.category;
        return a.name.compareNatural (b.name) < 0;
    });

    String lastCategory;
    int n = 0;
    for (auto& p : programs)
    {
        if (p.category != lastCategory) { lastCategory = p.category; n = 0; }
        p.number = ++n;
    }

    std::vector<std::pair<int64, int>> bySize;
    for (int i = 0; i < (int) programs.size(); ++i)
        if (programs[(size_t) i].trueStereo.isValid())
            bySize.push_back ({ programs[(size_t) i].trueStereo.bytes(), i });
    std::sort (bySize.begin(), bySize.end());
    const int count = (int) bySize.size();
    const int numPatterns = std::min (count, 32);
    for (int k = 0; k < numPatterns; ++k)
    {
        const int idx = numPatterns > 1 ? (int) std::lround ((double) k * (count - 1) / (numPatterns - 1)) : 0;
        erPatterns.push_back (bySize[(size_t) idx].second);
    }
}

const Program* Library::find (const String& id) const
{
    const int i = indexOf (id);
    return i >= 0 ? &programs[(size_t) i] : nullptr;
}

int Library::indexOf (const String& id) const
{
    for (int i = 0; i < (int) programs.size(); ++i)
        if (programs[(size_t) i].id == id) return i;
    return -1;
}

StringArray Library::getCategories() const
{
    StringArray cats;
    for (const auto& p : programs) cats.addIfNotAlreadyThere (p.category);
    return cats;
}

bool readProgramFile (const IRSource& source, std::array<std::vector<float>, 4>& ch, double& sampleRate, Routing routing,
                      String& error)
{
    std::unique_ptr<AudioFormatReader> reader;
    if (source.data != nullptr)
    {
        FlacAudioFormat flac;
        reader.reset (flac.createReaderFor (new MemoryInputStream (source.data, source.size, false), true));
    }
    else
    {
        AudioFormatManager fm;
        fm.registerBasicFormats();
        reader.reset (fm.createReaderFor (source.file));
    }
    if (reader == nullptr || reader->lengthInSamples <= 0)
    {
        error = "Cannot read " + source.fileName;
        return false;
    }
    const auto maxSamples = (int64) (concert7::kMaxIRSeconds * reader->sampleRate);
    AudioBuffer<float> buf ((int) reader->numChannels, (int) std::min (reader->lengthInSamples, maxSamples));
    reader->read (&buf, 0, buf.getNumSamples(), 0, true, true);
    sampleRate = reader->sampleRate;

    auto chan = [&] (int c) {
        const float* p = buf.getReadPointer (std::min (c, buf.getNumChannels() - 1));
        return std::vector<float> (p, p + buf.getNumSamples());
    };

    if (routing == Routing::TrueStereo)
    {
        if (buf.getNumChannels() < 4)
        {
            error = source.fileName + " is not a 4 channel true stereo file";
            return false;
        }
        for (int c = 0; c < 4; ++c) ch[(size_t) c] = chan (c);
    }
    else
    {
        ch[0] = chan (0);
        ch[1] = chan (1);
        ch[2] = ch[0];
        ch[3] = ch[1];
    }
    return true;
}

std::shared_ptr<concert7::SourceIR> loadProgram (const Program& program, Routing routing, double hostRate, String& error)
{
    const auto& file = routing == Routing::TrueStereo ? program.trueStereo : program.monoToStereo;
    if (! file.isValid())
    {
        error = program.name + ": no " + String (routing == Routing::TrueStereo ? "true stereo" : "mono to stereo") + " file";
        return nullptr;
    }
    std::array<std::vector<float>, 4> ch;
    double sr = 0.0;
    if (! readProgramFile (file, ch, sr, routing, error)) return nullptr;
    auto src = concert7::makeSourceIR (std::move (ch), true, sr, hostRate, program.name);
    src->presetId = program.id + (routing == Routing::MonoToStereo ? String (" ms") : String());
    return src;
}
}
