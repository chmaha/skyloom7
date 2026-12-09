// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace
{
void put16 (std::string& s, uint16_t v)
{
    for (int i = 0; i < 2; ++i) s.push_back ((char) ((v >> (8 * i)) & 0xff));
}

void put32 (std::string& s, uint32_t v)
{
    for (int i = 0; i < 4; ++i) s.push_back ((char) ((v >> (8 * i)) & 0xff));
}

void put64 (std::string& s, uint64_t v)
{
    for (int i = 0; i < 8; ++i) s.push_back ((char) ((v >> (8 * i)) & 0xff));
}

uint64_t align16 (uint64_t v) { return (v + 15) & ~(uint64_t) 15; }
}

int main (int argc, char** argv)
{
    if (argc != 3)
    {
        std::fprintf (stderr, "usage: Skyloom7Pack <folder of FLAC files> <output.irpack>\n");
        return 1;
    }
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator (argv[1]))
        if (e.is_regular_file() && e.path().extension() == ".flac")
            files.push_back (e.path());
    std::sort (files.begin(), files.end());
    if (files.empty())
    {
        std::fprintf (stderr, "no FLAC files in %s\n", argv[1]);
        return 1;
    }

    std::vector<std::string> names;
    std::vector<uint64_t> sizes;
    uint64_t indexBytes = 16;
    for (const auto& f : files)
    {
        names.push_back (f.filename().u8string());
        sizes.push_back ((uint64_t) fs::file_size (f));
        indexBytes += 2 + names.back().size() + 16;
    }

    std::string header ("SK7IRPK1", 8);
    put32 (header, (uint32_t) files.size());
    put32 (header, 0);
    uint64_t offset = align16 (indexBytes);
    std::vector<uint64_t> offsets;
    for (size_t i = 0; i < files.size(); ++i)
    {
        put16 (header, (uint16_t) names[i].size());
        header += names[i];
        put64 (header, offset);
        put64 (header, sizes[i]);
        offsets.push_back (offset);
        offset = align16 (offset + sizes[i]);
    }

    const fs::path out (argv[2]);
    const fs::path tmp = out.string() + ".tmp";
    std::ofstream os (tmp, std::ios::binary | std::ios::trunc);
    os.write (header.data(), (std::streamsize) header.size());
    uint64_t pos = header.size();
    for (size_t i = 0; i < files.size(); ++i)
    {
        const std::string pad ((size_t) (offsets[i] - pos), '\0');
        os.write (pad.data(), (std::streamsize) pad.size());
        std::ifstream is (files[i], std::ios::binary);
        std::vector<char> data ((std::istreambuf_iterator<char> (is)), std::istreambuf_iterator<char>());
        if (data.size() != sizes[i])
        {
            std::fprintf (stderr, "could not read %s\n", files[i].string().c_str());
            return 1;
        }
        os.write (data.data(), (std::streamsize) data.size());
        pos = offsets[i] + sizes[i];
    }
    os.close();
    if (! os)
    {
        std::fprintf (stderr, "could not write %s\n", tmp.string().c_str());
        return 1;
    }
    fs::rename (tmp, out);
    std::printf ("%s: %zu impulse responses, %llu bytes\n", out.string().c_str(), files.size(), (unsigned long long) pos);
    return 0;
}
