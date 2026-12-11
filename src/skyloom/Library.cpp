// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later

#include "Library.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <atomic>
#include <future>
#include <thread>
#include <map>
#include <cstring>

using namespace juce;

namespace skyloom
{
int Library::categoryOrderOf (const String& category)
{
    static const char* const order[] = { "Halls", "Halls 2", "Plates", "Plates 2", "Rooms", "Rooms 2", "Chambers",
                                         "Ambiences", "Spaces", "Spaces 2", "Nonlin" };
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

// LiquidSonics Fusion-IR sources: "<Bank><n>/<NN Name>/head-<k>.flac" and "tail-<k>.flac"

namespace
{
String categoryOfBank (const String& bank)
{
    const auto base = bank.trimCharactersAtEnd ("0123456789");
    const int n = bank.substring (base.length()).getIntValue();
    String category = base == "Ambience" ? String ("Ambiences") : base;
    return n >= 2 ? category + " " + String (n) : category;
}

int lastTake (const File& folder, const String& prefix)
{
    int k = 0;
    while (folder.getChildFile (prefix + String (k + 1) + ".flac").existsAsFile()) ++k;
    return k;
}
}

std::vector<Captures> Library::scanCaptures (const File& root)
{
    std::vector<Captures> found;
    if (! root.isDirectory()) return found;
    for (const auto& b : RangedDirectoryIterator (root, false, "*", File::findDirectories))
    {
        const auto bank = b.getFile();
        for (const auto& e : RangedDirectoryIterator (bank, false, "*", File::findDirectories))
        {
            const auto dir = e.getFile();
            const auto folderName = dir.getFileName();
            const int n = std::min (lastTake (dir, "head-"), lastTake (dir, "tail-"));
            if (n == 0) continue;
            Captures c;
            c.folder = dir;
            c.bank = bank.getFileName();
            c.name = folderName.containsChar (' ') && folderName.upToFirstOccurrenceOf (" ", false, false).containsOnly ("0123456789")
                         ? folderName.fromFirstOccurrenceOf (" ", false, false).trim() : folderName;
            for (int k = 1; k <= n; ++k)
            {
                c.heads.push_back (dir.getChildFile ("head-" + String (k) + ".flac"));
                c.tails.push_back (dir.getChildFile ("tail-" + String (k) + ".flac"));
            }
            found.push_back (std::move (c));
        }
    }
    return found;
}

bool Library::looksLikeCaptures (const File& root)
{
    if (! root.isDirectory()) return false;
    for (const auto& b : RangedDirectoryIterator (root, false, "*", File::findDirectories))
        for (const auto& e : RangedDirectoryIterator (b.getFile(), false, "*", File::findDirectories))
            if (e.getFile().getChildFile ("head-1.flac").existsAsFile() && e.getFile().getChildFile ("tail-1.flac").existsAsFile())
                return true;
    return false;
}

void Library::useCaptures (const File& root)
{
    const auto sets = scanCaptures (root);
    if (sets.empty()) return;
    capturesFolder = root;
    programs.clear();
    erPatterns.clear();
    for (const auto& c : sets)
    {
        Program p;
        p.id = "LS/" + c.bank + "/" + c.folder.getFileName();
        p.category = categoryOfBank (c.bank);
        p.categoryOrder = categoryOrderOf (p.category);
        p.number = c.folder.getFileName().getIntValue();
        p.name = c.name;
        p.captures = c;
        programs.push_back (std::move (p));
    }
    std::sort (programs.begin(), programs.end(), [] (const Program& a, const Program& b) {
        if (a.categoryOrder != b.categoryOrder) return a.categoryOrder < b.categoryOrder;
        if (a.category != b.category) return a.category < b.category;
        if (a.number != b.number) return a.number < b.number;
        return a.name.compareNatural (b.name) < 0;
    });

    std::vector<std::pair<int64, int>> bySize;
    for (int i = 0; i < (int) programs.size(); ++i)
    {
        const auto& c = programs[(size_t) i].captures;
        bySize.push_back ({ c.heads[0].getSize() + c.tails[0].getSize(), i });
    }
    std::sort (bySize.begin(), bySize.end());
    const int count = (int) bySize.size();
    const int numPatterns = std::min (count, 32);
    for (int k = 0; k < numPatterns; ++k)
    {
        const int idx = numPatterns > 1 ? (int) std::lround ((double) k * (count - 1) / (numPatterns - 1)) : 0;
        erPatterns.push_back (bySize[(size_t) idx].second);
    }
}

int Library::numCapturePrograms() const
{
    int n = 0;
    for (const auto& p : programs) n += p.hasCaptures();
    return n;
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

namespace
{
using Channels = std::array<std::vector<float>, 4>;

size_t captureThreads()
{
    return std::max (1u, std::thread::hardware_concurrency() / 2);
}

bool readCapture (const File& f, Channels& ch, double& sampleRate, Routing routing, String& error)
{
    IRSource src;
    src.file = f;
    src.fileName = f.getParentDirectory().getFileName() + "/" + f.getFileName();
    if (! readProgramFile (src, ch, sampleRate, Routing::TrueStereo, error)) return false;
    if (routing == Routing::MonoToStereo)
    {
        for (size_t n = 0; n < ch[0].size(); ++n)
        {
            ch[0][n] = 0.5f * (ch[0][n] + ch[2][n]);
            ch[1][n] = 0.5f * (ch[1][n] + ch[3][n]);
        }
        ch[2] = ch[0];
        ch[3] = ch[1];
    }
    return true;
}

std::shared_ptr<concert7::SourceIR> loadCaptures (const Program& program, Routing routing, double hostRate, String& error,
                                                  bool all, const CaptureLevels* levels)
{
    const auto& c = program.captures;
    const size_t takes = all ? c.heads.size() : 1;
    struct Read
    {
        Channels ch;
        double sr = 0.0;
        String error;
        bool ok = false;
    };
    auto read = [routing] (File f) {
        Read r;
        r.ok = readCapture (f, r.ch, r.sr, routing, r.error);
        return r;
    };
    std::vector<Read> h (takes), t (takes);
    {
        std::atomic<size_t> next { 0 };
        std::vector<std::future<void>> pool;
        const size_t workers = std::min<size_t> (2 * takes, captureThreads());
        for (size_t w = 0; w < workers; ++w)
            pool.push_back (std::async (std::launch::async, [&] {
                for (size_t i; (i = next++) < 2 * takes;)
                    (i % 2 == 0 ? h : t)[i / 2] = read ((i % 2 == 0 ? c.heads : c.tails)[i / 2]);
            }));
        for (auto& f : pool) f.get();
    }
    if (! h[0].ok || ! t[0].ok)
    {
        error = h[0].ok ? t[0].error : h[0].error;
        return nullptr;
    }
    const double sr = h[0].sr;
    if (std::abs (t[0].sr - sr) > 0.5)
    {
        error = "Different sample rates in " + program.name;
        return nullptr;
    }
    if (levels != nullptr)
    {
        auto scale = [] (Channels& ch, float g) { for (auto& c : ch) for (auto& v : c) v *= g; };
        const float hg = levels->headGain(), tg = levels->tailGain();
        for (auto& r : h) if (r.ok) scale (r.ch, hg);
        for (auto& r : t) if (r.ok) scale (r.ch, tg);
    }
    auto src = concert7::makeSourceIR (std::move (h[0].ch), std::move (t[0].ch), {}, true, sr, hostRate, program.name);
    src->presetId = program.id + (routing == Routing::MonoToStereo ? String (" ms") : String());
    std::vector<Channels> early, late;
    for (size_t k = 1; k < takes; ++k)
        if (h[k].ok && t[k].ok && std::abs (h[k].sr - sr) < 0.5 && std::abs (t[k].sr - sr) < 0.5)
        {
            early.push_back (std::move (h[k].ch));
            late.push_back (std::move (t[k].ch));
        }
    {
        std::vector<Channels*> all;
        for (auto* group : { &early, &late })
            for (auto& take : *group) all.push_back (&take);
        std::atomic<size_t> next { 0 };
        std::vector<std::future<void>> pool;
        for (size_t w = 0; w < std::min (all.size(), captureThreads()); ++w)
            pool.push_back (std::async (std::launch::async, [&] {
                for (size_t i; (i = next++) < all.size();) concert7::prepareSourceTake (*all[i], *src);
            }));
        for (auto& f : pool) f.get();
    }
    src->earlyTakes = std::move (early);
    src->lateTakes = std::move (late);
    src->takesLoaded = all;
    return src;
}
}

String levelKey (const Program& program)
{
    return program.captures.bank + "/" + program.captures.folder.getFileName();
}

std::shared_ptr<concert7::SourceIR> loadProgram (const Program& program, Routing routing, double hostRate, String& error,
                                                 bool allCaptures, const CaptureLevels* levels)
{
    if (program.hasCaptures())
        return loadCaptures (program, routing, hostRate, error, allCaptures, levels);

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
