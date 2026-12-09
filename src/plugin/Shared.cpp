// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later

#include "Shared.h"

using namespace juce;

namespace skyloom
{
namespace
{
const char* const kFolderName = "Skyloom 7";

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
            c.add (dir.getParentDirectory().getChildFile ("Skyloom 7 IR"));
            break;
        }
        if (dir == binary.getParentDirectory())
        {
            c.add (dir);
            c.add (dir.getChildFile ("Skyloom 7 IR"));
        }
    }

   #if JUCE_MAC
    c.add (File ("~/Library/Application Support").getChildFile (kFolderName));
    c.add (File ("/Library/Application Support").getChildFile (kFolderName));
   #elif JUCE_WINDOWS
    c.add (File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile (kFolderName));
    c.add (File::getSpecialLocation (File::commonApplicationDataDirectory).getChildFile (kFolderName));
   #else
    const auto xdg = SystemStats::getEnvironmentVariable ("XDG_DATA_HOME", {});
    c.add ((xdg.isNotEmpty() ? File (xdg) : File ("~/.local/share")).getChildFile (kFolderName));
    c.add (File ("/usr/local/share").getChildFile (kFolderName));
    c.add (File ("/usr/share").getChildFile (kFolderName));
   #endif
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

Shared::Shared()
{
    irFolder = loadLibrary (library);
    settings = std::make_unique<PropertiesFile> (settingsOptions());
}

String Shared::getDefaultProgramId() const
{
    if (library.find ("Halls/Amsterdam Hall") != nullptr) return "Halls/Amsterdam Hall";
    return library.getPrograms().empty() ? String() : library.getPrograms().front().id;
}

String Shared::getErPatternProgramId (int pattern) const
{
    const auto& list = library.getErPatternPrograms();
    if (pattern < 1 || pattern > (int) list.size()) return {};
    return library.getPrograms()[(size_t) list[(size_t) (pattern - 1)]].id;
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
