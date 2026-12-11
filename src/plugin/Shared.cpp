// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later

#include "Shared.h"
#include "skyloom/BuiltinLevels.h"

using namespace juce;

namespace skyloom
{
namespace
{
const char* const kFolderName = "Skyloom7";

PropertiesFile::Options settingsOptions()
{
    PropertiesFile::Options o;
    o.applicationName = "Skyloom 7";
    o.filenameSuffix = ".settings";
    o.folderName = kFolderName;
    o.osxLibrarySubFolder = "Application Support";
    o.commonToAllUsers = false;
    o.storageFormat = PropertiesFile::storeAsXML;
    return o;
}
}

bool Shared::looksLikeLibrary (const File& folder)
{
    if (! folder.isDirectory()) return false;
    for (const auto& entry : RangedDirectoryIterator (folder, false, "* - *.flac", File::findFiles))
    {
        ignoreUnused (entry);
        return true;
    }
    return false;
}

Array<File> Shared::irLocations()
{
    Array<File> c;
    if (const auto env = SystemStats::getEnvironmentVariable ("SKYLOOM7_IR", {}); env.isNotEmpty())
        c.add (File (env));

    const auto binary = File::getSpecialLocation (File::currentExecutableFile);
    for (auto dir = binary.getParentDirectory(); dir.exists() && dir != dir.getParentDirectory(); dir = dir.getParentDirectory())
    {
        if (dir.getFileName() == "Contents")
            c.add (dir.getChildFile ("Resources"));
        if (dir.getFileName().endsWithIgnoreCase (".vst3") || dir.getFileName().endsWithIgnoreCase (".clap")
            || dir.getFileName().endsWithIgnoreCase (".component"))
        {
            c.add (dir.getChildFile ("Contents/Resources"));
            c.add (dir.getParentDirectory());
            c.add (dir.getParentDirectory().getChildFile ("Skyloom7 IR"));
            break;
        }
        if (dir == binary.getParentDirectory())
        {
            c.add (dir);
            c.add (dir.getChildFile ("Skyloom7 IR"));
        }
    }

   #if JUCE_MAC
    const Array<File> roots { File ("~/Library/Application Support"), File ("/Library/Application Support") };
   #elif JUCE_WINDOWS
    const Array<File> roots { File::getSpecialLocation (File::userApplicationDataDirectory),
                              File::getSpecialLocation (File::commonApplicationDataDirectory) };
   #else
    const auto xdg = SystemStats::getEnvironmentVariable ("XDG_DATA_HOME", {});
    const Array<File> roots { xdg.isNotEmpty() ? File (xdg) : File ("~/.local/share"), File ("/usr/local/share"), File ("/usr/share") };
   #endif
    for (const auto& r : roots) c.add (r.getChildFile (kFolderName));
   #ifdef SKYLOOM7_DEV_IR_DIR
    c.add (File (SKYLOOM7_DEV_IR_DIR));
   #endif
    return c;
}

File Shared::loadLibrary (Library& library)
{
    for (const auto& c : irLocations())
    {
        if (c.existsAsFile() && library.scanPack (c)) return c;
        if (! c.isDirectory()) continue;
        const auto pack = c.getChildFile (kPackFileName);
        if (pack.existsAsFile() && library.scanPack (pack)) return pack;
        for (const auto& dir : { c, c.getChildFile ("IR") })
            if (looksLikeLibrary (dir))
            {
                library.scan (dir);
                if (! library.getPrograms().empty()) return dir;
            }
    }
    return {};
}

File Shared::findCaptures (const File& saved)
{
    const auto env = SystemStats::getEnvironmentVariable ("SKYLOOM7_LS", {});
    if (env.equalsIgnoreCase ("off")) return {};
    if (env.isNotEmpty()) return Library::looksLikeCaptures (File (env)) ? File (env) : File();
    if (Library::looksLikeCaptures (saved)) return saved;

    Array<File> bases;
    for (const auto& c : irLocations())
        if (c.isDirectory()) bases.addIfNotAlreadyThere (c);
    for (auto kind : { File::userHomeDirectory, File::userMusicDirectory, File::userDocumentsDirectory })
    {
        auto f = File::getSpecialLocation (kind);
        if (kind == File::userHomeDirectory) f = f.getChildFile ("Downloads");
        if (f.isDirectory()) bases.addIfNotAlreadyThere (f);
    }
    auto named = [] (const File& f) {
        const auto n = f.getFileName();
        return n.containsIgnoreCase ("Bricasti") || n.containsIgnoreCase ("LiquidSonics") || n.containsIgnoreCase ("Fusion-IR");
    };
    for (const auto& base : bases)
        for (const auto& e : RangedDirectoryIterator (base, false, "*", File::findDirectories))
        {
            const auto f = e.getFile();
            if (! named (f)) continue;
            if (Library::looksLikeCaptures (f)) return f;
            for (const auto& inner : RangedDirectoryIterator (f, false, "*", File::findDirectories))
                if (Library::looksLikeCaptures (inner.getFile())) return inner.getFile();
        }
    return {};
}

Shared::Shared()
{
    levelsOn = ! SystemStats::getEnvironmentVariable ("SKYLOOM7_LEVELS", {}).equalsIgnoreCase ("off");
    irFolder = loadLibrary (library);
    settings = std::make_unique<PropertiesFile> (settingsOptions());
    const auto folder = findCaptures (File (settings->getValue ("capturesFolder")));
    if (folder != File())
    {
        captures.useCaptures (folder);
        capturesReady = captures.usesCaptures();
        if (capturesReady && SystemStats::getEnvironmentVariable ("SKYLOOM7_LS", {}).isEmpty())
        {
            settings->setValue ("capturesFolder", folder.getFullPathName());
            settings->saveIfNeeded();
        }
    }
}

bool Shared::addCaptures (const File& folder)
{
    if (hasCaptures()) return true;
    Library found;
    found.useCaptures (folder);
    if (! found.usesCaptures()) return false;
    captures = std::move (found);
    capturesReady.store (true, std::memory_order_release);
    std::lock_guard<std::mutex> lk (lock);
    settings->setValue ("capturesFolder", folder.getFullPathName());
    settings->saveIfNeeded();
    return true;
}

const CaptureLevels* Shared::levelsFor (const Program& program) const
{
    if (! levelsOn || ! program.hasCaptures()) return nullptr;
    const auto& table = builtinLevels();
    const auto it = table.find (levelKey (program));
    return it == table.end() ? nullptr : &it->second;
}

int Shared::numLevelPrograms() const
{
    if (! hasCaptures()) return 0;
    int n = 0;
    for (const auto& p : captures.getPrograms())
        if (levelsFor (p) != nullptr) ++n;
    return n;
}

String Shared::getDefaultProgramId (bool useCaptures) const
{
    const auto& lib = getLibrary (useCaptures);
    for (const auto* id : { "LS/Halls1/16 Amsterdam Hall", "Halls/Amsterdam Hall" })
        if (lib.find (id) != nullptr) return id;
    return lib.getPrograms().empty() ? String() : lib.getPrograms().front().id;
}

String Shared::getErPatternProgramId (int pattern, bool useCaptures) const
{
    const auto& lib = getLibrary (useCaptures);
    const auto& list = lib.getErPatternPrograms();
    if (pattern < 1 || pattern > (int) list.size()) return {};
    return lib.getPrograms()[(size_t) list[(size_t) (pattern - 1)]].id;
}

concert7::GroupMask Shared::getKeptGroups() const
{
    std::lock_guard<std::mutex> lk (lock);
    return (concert7::GroupMask) settings->getIntValue ("keptGroups", (int) concert7::groupBit (concert7::ParamGroup::Output));
}

void Shared::setKeptGroups (concert7::GroupMask mask)
{
    std::lock_guard<std::mutex> lk (lock);
    settings->setValue ("keptGroups", (int) mask);
    settings->saveIfNeeded();
}
}
