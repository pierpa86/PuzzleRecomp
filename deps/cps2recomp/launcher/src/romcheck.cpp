// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of cps2recomp.
//
// The check of the `roms` folder, as tools/validate_cps2_roms.py does it: every zip, 7z or rar is read the way the games read
// a set (machine/romset.cpp), its files looked up by CRC32 in the zip chosen and then in the zips of the set, its
// parent and its other regions beside it; the region read is the one the zip is named for, else the set's own,
// else the first other region whose files are all there. Files of a zip that no region of its game uses are
// reported as extras (the game ignores them); nothing is ever removed or rewritten. The folder is only read.
#include "romcheck.h"

#include "archive.h"

#include <zlib.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <set>

namespace romcheck {

namespace {

std::string Lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// A file's name inside a zip, without the folders it is in
std::string BaseName(const std::string& inside) {
    const size_t slash = inside.find_last_of("/\\");
    return slash == std::string::npos ? inside : inside.substr(slash + 1);
}

// A file's name without its folders and its .zip, .7z or .rar ("roms/msh.7z" is "msh")
std::string Stem(const std::string& path) {
    return recomp::WithoutArchiveEnding(BaseName(path));
}

using Entry = recomp::Archive::Entry;

// An archive (.zip, .7z or .rar): its list of files (read once) and, when a set needs one, the file unpacked
struct Zip {
    std::string path, name;
    recomp::Archive archive;
    std::vector<Entry> entries;
    bool ok = false;
    std::string error;

    bool Open(const std::string& file) {
        path = file;
        name = BaseName(file);
        if (FILE* f = std::fopen(file.c_str(), "rb")) {
            std::fclose(f);
        } else {
            error = "cannot be opened";
            return false;
        }
        if (!archive.Open(file)) {
            error = "is not a zip, 7z or rar file, or is damaged (or a rar with encrypted names, or in parts)";
            return false;
        }
        entries = archive.entries;
        // (a 7z may leave a file's CRC32 out: it is worked out, so that the set's files are still found by it)
        for (Entry& entry : entries) {
            if (!entry.hasCrc) {
                std::vector<uint8_t> data;
                if (archive.Read(entry, data)) {
                    entry.crc = static_cast<uint32_t>(::crc32(0, data.data(), static_cast<uInt>(data.size())));
                    entry.hasCrc = true;
                }
            }
        }
        ok = true;
        return true;
    }

    // The file unpacks and is what the archive says ("" when it does; else why not)
    std::string Verify(const Entry& entry) const {
        std::vector<uint8_t> data;
        if (!archive.Read(entry, data)) {
            return "cannot be unpacked, is corrupt, or uses a method the launcher cannot read (re-pack it as a zip or 7z with Deflate, Store or LZMA; a rar's file may be encrypted)";
        }
        if (data.size() != entry.size) {
            return "is corrupt (its size is not the archive's)";
        }
        archive.Forget();
        return {};
    }
};

// A zip of the folder, opened once and kept (a set may be read from several)
Zip* Opened(const std::string& path, std::map<std::string, Zip>& cache) {
    auto found = cache.find(path);
    if (found != cache.end()) {
        return found->second.ok ? &found->second : nullptr;
    }
    Zip& zip = cache[path];
    zip.Open(path);
    return zip.ok ? &zip : nullptr;
}

std::string ZipError(const std::string& path, std::map<std::string, Zip>& cache) {
    auto found = cache.find(path);
    return found == cache.end() ? std::string("cannot be read") : found->second.error;
}

// Every file of one region looked up by CRC32 in the zips of `chain`; the zips it was found in (`used`) when all of
// them are there. Every file found is unpacked too, as the game will.
std::vector<std::string> CheckFiles(const Region& region, const std::vector<const Zip*>& chain, std::vector<std::string>& used) {
    std::vector<std::string> problems;
    struct Hit {
        const Zip* zip = nullptr;
        const Entry* entry = nullptr;
    };
    std::vector<Hit> hits;
    for (const Need& need : region.files) {
        Hit hit;
        for (const Zip* zip : chain) {
            for (const Entry& entry : zip->entries) {
                if (entry.crc == need.crc) {
                    hit = {zip, &entry};
                    break;
                }
            }
            if (hit.entry) {
                break;
            }
        }
        if (!hit.entry) {
            // (a file of that name with another checksum is another version of the game: say so)
            const Entry* near = nullptr;
            for (const Zip* zip : chain) {
                for (const Entry& entry : zip->entries) {
                    if (Lower(BaseName(entry.name)) == Lower(need.name)) {
                        near = &entry;
                        break;
                    }
                }
                if (near) {
                    break;
                }
            }
            char expected[16], found[16];
            std::snprintf(expected, sizeof expected, "%08x", need.crc);
            if (near) {
                std::snprintf(found, sizeof found, "%08x", near->crc);
                problems.push_back(need.name + ": wrong CRC32 (the set has " + found + ", " + expected + " is expected)");
            } else {
                problems.push_back(need.name + ": missing (CRC32 " + expected + ")");
            }
            continue;
        }
        hits.push_back(hit);
    }
    if (!problems.empty()) {
        return problems;
    }
    for (size_t n = 0; n < hits.size(); n++) {
        const std::string why = hits[n].zip->Verify(*hits[n].entry);
        if (!why.empty()) {
            problems.push_back(region.files[n].name + ": " + BaseName(hits[n].entry->name) + " in " + hits[n].zip->name + " " + why);
        }
    }
    if (problems.empty()) {
        for (const Hit& hit : hits) {
            if (std::find(used.begin(), used.end(), hit.zip->name) == used.end()) {
                used.push_back(hit.zip->name);
            }
        }
    }
    return problems;
}

// One zip tried as a game's set, as cps2recomp::LoadRomSet would read it
struct Candidate {
    bool ok = false;
    std::string region;                 // which region of the game was read
    std::vector<std::string> problems;  // why none could be (the first region tried)
    std::vector<std::string> extras;    // files of the zip no region of the game uses
    std::vector<std::string> used;      // the zips the files were found in
};

Candidate CheckCandidate(const std::string& path, const Game& game, const std::map<std::string, std::string>& listing,
                         std::map<std::string, Zip>& cache) {
    Candidate out;
    const std::string name = BaseName(path);
    const Zip* first = Opened(path, cache);
    if (!first) {
        out.problems.push_back(name + " " + ZipError(path, cache));
        return out;
    }
    // (the set's zip, its parent's and its other regions': a collection keeps the files a set shares there)
    std::vector<const Zip*> chain = {first};
    std::vector<std::string> beside = {game.set, game.parent};
    for (const Region& region : game.regions) {
        beside.push_back(region.id);
    }
    for (const std::string& one : beside) {
        if (one.empty()) {
            continue;
        }
        auto found = listing.find(Lower(one));
        if (found == listing.end()) {
            continue;
        }
        const Zip* other = Opened(found->second, cache);
        if (other && std::find(chain.begin(), chain.end(), other) == chain.end()) {
            chain.push_back(other);
        }
    }
    // (the region the zip is named for is read first, then the set's own, then the rest)
    const std::string chosen = Lower(Stem(path));
    std::vector<size_t> order;
    for (size_t n = 1; n < game.regions.size(); n++) {
        if (Lower(game.regions[n].id) == chosen) {
            order.push_back(n);
        }
    }
    if (!game.regions.empty()) {
        order.push_back(0);
    }
    for (size_t n = 1; n < game.regions.size(); n++) {
        if (Lower(game.regions[n].id) != chosen) {
            order.push_back(n);
        }
    }
    // (the other regions' own files are not extras: they are ROMs the game plays too)
    std::set<uint32_t> known;
    for (const Region& region : game.regions) {
        for (const Need& need : region.files) {
            known.insert(need.crc);
        }
    }
    for (const Entry& entry : first->entries) {
        if (!known.count(entry.crc)) {
            out.extras.push_back(BaseName(entry.name));
        }
    }
    for (const size_t index : order) {
        std::vector<std::string> used;
        std::vector<std::string> problems = CheckFiles(game.regions[index], chain, used);
        if (problems.empty()) {
            out.ok = true;
            out.region = game.regions[index].name;
            out.used = used;
            out.problems.clear();
            return out;
        }
        if (out.problems.empty()) {
            out.problems = problems;
        }
    }
    return out;
}

}  // namespace

namespace {

// scan's work, so that one zip the launcher cannot look into is a report and not the end of the launcher
void ScanInto(Report& report, const std::filesystem::path& folder, const std::vector<Game>& games) {
    std::error_code error;
    report.present = std::filesystem::is_directory(folder, error);
    if (!report.present) {
        return;
    }
    std::map<std::string, std::string> listing;  // (the set's name, in lowercase, and the zip's path)
    std::vector<std::string> names;              // (the zips' names, as they are on disk)
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder, error)) {
        if (error || !entry.is_regular_file(error)) {
            continue;
        }
        if (!recomp::HasArchiveEnding(entry.path().filename().u8string())) {
            continue;
        }
        // (a path with / for its folders on every system: it is kept as the game's file, and the games read it;
        // a set in both forms is read from its .zip)
        const std::string key = Lower(Stem(entry.path().filename().u8string()));
        if (!listing.count(key) || Lower(entry.path().extension().u8string()) == ".zip") {
            listing[key] = entry.path().generic_u8string();
        }
        names.push_back(entry.path().filename().u8string());
    }
    std::sort(names.begin(), names.end());
    report.empty = names.empty();
    std::map<std::string, Zip> cache;
    std::set<std::string> used;  // (the zips a game's set was read from)
    for (const Game& game : games) {
        Result result;
        result.id = game.id;
        result.game = game.name;
        // (the zips that can hold it, by the set's name, then any other: a renamed zip is still found by its files)
        std::vector<std::string> tried;
        auto add = [&](const std::string& one) {
            if (one.empty()) {
                return;
            }
            const std::string key = Lower(one);
            if (listing.count(key) && std::find(tried.begin(), tried.end(), key) == tried.end()) {
                tried.push_back(key);
            }
        };
        add(game.set);
        add(game.parent);
        for (const Region& region : game.regions) {
            add(region.id);
        }
        for (const std::string& one : names) {
            add(Stem(one));
        }
        if (tried.empty()) {
            result.problems.push_back("no " + game.set + ".zip, .7z or .rar in this folder");
        }
        for (const std::string& key : tried) {
            Candidate candidate = CheckCandidate(listing[key], game, listing, cache);
            if (candidate.ok) {
                result.ok = true;
                result.zip = BaseName(listing[key]);
                result.path = listing[key];
                result.region = candidate.region;
                result.extras = candidate.extras;
                for (const std::string& one : candidate.used) {
                    used.insert(Lower(Stem(one)));
                }
                result.problems.clear();
                break;
            }
            if (result.problems.empty()) {
                result.problems = candidate.problems;
            }
        }
        if (result.ok) {
            report.ok++;
        } else {
            report.failed++;
        }
        report.games.push_back(std::move(result));
    }
    // (a zip that is named for no game's set, and that no game's set was read from: another game's, or something
    // else altogether. A zip named for a game's set is not one of these, even when it could not be read)
    std::set<std::string> known_names;
    for (const Game& game : games) {
        for (const std::string& one : {game.set, game.parent}) {
            if (!one.empty()) {
                known_names.insert(Lower(one));
            }
        }
        for (const Region& region : game.regions) {
            known_names.insert(Lower(region.id));
        }
    }
    for (const std::string& one : names) {
        const std::string key = Lower(Stem(one));
        if (!used.count(key) && !known_names.count(key)) {
            report.unused.push_back(one);
        }
    }
}

}  // namespace

namespace {

// The files of a set by CRC32 and by name: a zip's, 7z's or rar's list, or a folder's files read
struct Files {
    std::set<uint32_t> crcs;
    std::set<std::string> names;  // (lowercase, without folders)
    bool any = false;
    bool keyFile = false;         // (a .key file of any name: a set with another set's key)

    void Add(const std::string& name, uint32_t crc) {
        crcs.insert(crc);
        names.insert(Lower(BaseName(name)));
        any = true;
        const std::string lower = Lower(name);
        keyFile = keyFile || (lower.size() > 4 && lower.compare(lower.size() - 4, 4, ".key") == 0);
    }
    void AddArchive(const std::string& path) {
        Zip zip;
        if (zip.Open(path)) {
            for (const Entry& entry : zip.entries) {
                if (entry.hasCrc) {
                    Add(entry.name, entry.crc);
                }
            }
        }
    }
    void AddFolder(const std::filesystem::path& folder) {
        std::error_code error;
        for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder, error)) {
            if (error || !entry.is_regular_file(error) || entry.file_size(error) > (64u << 20)) {
                continue;
            }
            std::vector<uint8_t> data;
            if (FILE* f = std::fopen(entry.path().u8string().c_str(), "rb")) {
                data.resize(static_cast<size_t>(entry.file_size(error)));
                data.resize(std::fread(data.data(), 1, data.size(), f));
                std::fclose(f);
                Add(entry.path().filename().u8string(), static_cast<uint32_t>(::crc32(0, data.data(), static_cast<uInt>(data.size()))));
            }
        }
    }
};

// An archive or folder named `stem` in `folder` ("" when there is none)
std::string Beside(const std::filesystem::path& folder, const std::string& stem) {
    std::error_code error;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder, error)) {
        const std::string name = entry.path().filename().u8string();
        const bool archive = recomp::HasArchiveEnding(name);
        if ((archive || entry.is_directory(error)) && Lower(archive ? Stem(name) : name) == Lower(stem)) {
            return entry.path().u8string();
        }
    }
    return {};
}

bool AllThere(const std::vector<Need>& files, Part part, const Files& have) {
    bool none = true;
    for (const Need& need : files) {
        if (need.part == part) {
            none = false;
            if (!have.crcs.count(need.crc)) {
                return false;
            }
        }
    }
    return !none;
}

}  // namespace

std::string explain(const std::filesystem::path& set, const Game& game, const std::vector<Game>& all) {
    std::error_code error;
    const bool folder = std::filesystem::is_directory(set, error);
    Files have;
    if (folder) {
        have.AddFolder(set);
    } else {
        have.AddArchive(set.u8string());
    }
    if (!have.any) {
        return {};
    }
    // (the zips a collection of split sets keeps beside it: its parent's and its regions', as the game reads them)
    const std::filesystem::path where = set.parent_path();
    std::vector<std::string> beside = {game.set, game.parent};
    for (const Region& region : game.regions) {
        beside.push_back(region.id);
    }
    for (const std::string& one : beside) {
        const std::string path = one.empty() ? std::string() : Beside(where, one);
        if (path.empty() || std::filesystem::equivalent(std::filesystem::u8path(path), set, error)) {
            continue;
        }
        if (std::filesystem::is_directory(std::filesystem::u8path(path), error)) {
            have.AddFolder(std::filesystem::u8path(path));
        } else {
            have.AddArchive(path);
        }
    }

    // (the region whose program is most there: the one the player meant)
    const Region* best = nullptr;
    size_t bestFound = 0, bestTotal = 0;
    bool anyOfGame = false, sameNames = false;
    for (const Region& region : game.regions) {
        size_t found = 0, total = 0;
        for (const Need& need : region.files) {
            anyOfGame = anyOfGame || have.crcs.count(need.crc);
            sameNames = sameNames || (need.part == Part::Program && have.names.count(Lower(need.name)));
            if (need.part == Part::Program) {
                total++;
                found += have.crcs.count(need.crc);
            }
        }
        if (!best || found > bestFound) {
            best = &region, bestFound = found, bestTotal = total;
        }
    }
    if (!best) {
        return {};
    }

    if (!anyOfGame && !sameNames) {
        for (const Game& other : all) {
            for (const Region& region : other.regions) {
                if (other.id != game.id && AllThere(region.files, Part::Program, have)) {
                    return "It is another game's set: " + other.name + " (" + region.id + "), not " + game.name + ".";
                }
            }
        }
        return "None of its files belong to " + game.name + ": it is another game's set, or not a ROM set.";
    }
    // (what is not there of the region meant: missing altogether, or there by its name with another checksum)
    std::vector<std::string> missing;
    bool program = false, key = false, differ = false;
    for (const Need& need : best->files) {
        if (!have.crcs.count(need.crc)) {
            missing.push_back(need.name);
            program = program || need.part == Part::Program;
            key = key || need.part == Part::Key;
            differ = differ || (need.part != Part::Key && have.names.count(Lower(need.name)));
        }
    }
    if (missing.empty()) {
        return {};
    }
    // (a split set keeps only what is its own: the files it shares are in its parent's zip, the set's parent, or for
    // another region of the game the set itself, which ROM collections make that region's parent)
    const std::string parent = best == &game.regions[0] || !game.parent.empty() ? game.parent : game.set;
    const bool split = !differ && bestFound > 0 && !parent.empty() && Beside(where, parent).empty() &&
                       std::any_of(missing.begin(), missing.end(), [&](const std::string& name) {
                           for (const Need& need : best->files) {
                               if (need.name == name) {
                                   return need.part != Part::Key;
                               }
                           }
                           return false;
                       });
    if (split) {
        return "It is a split set: the files it shares are in its parent set, " + parent +
               ".zip, which must be in the same folder (or use a non-merged set, which has every file).";
    }
    if (program) {
        return "Its program files are not this port's (" + std::to_string(bestFound) + " of " + std::to_string(bestTotal) +
               " match): it is another version of the game (another revision or region), a hack of it or a bad dump. "
               "The game is translated from one exact program, so only the versions named here run.";
    }
    if (key && missing.size() == 1) {
        const std::string& name = missing.front();
        return have.keyFile ? "Its key file is another set's: " + name + " is the one " + best->id + " needs."
                            : "It has no key file (" + name + "): it is an old set, from a MAME version that left "
                              "the CPS-2 keys out. A newer " + best->id + " set has it.";
    }
    std::string list;
    for (size_t n = 0; n < missing.size() && n < 3; n++) {
        list += (n ? ", " : "") + missing[n];
    }
    if (missing.size() > 3) {
        list += " and " + std::to_string(missing.size() - 3) + " more";
    }
    return "Some of its files are missing or differ (" + list + "): the set is incomplete or a bad dump.";
}

Report scan(const std::filesystem::path& folder, const std::vector<Game>& games) {
    Report report;
    report.folder = folder;
    try {
        ScanInto(report, folder, games);
    } catch (...) {
        // (a zip whose list of files is not what a zip's is, a name the system will not take: said, not thrown out of
        // the launcher's window)
        report.unreadable = true;
    }
    return report;
}

}  // namespace romcheck
