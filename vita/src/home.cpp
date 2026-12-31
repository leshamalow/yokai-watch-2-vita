#include "home.h"

#include "dump.h"
#include "frontend/games.h"
#include "log.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iterator>

namespace home {

std::filesystem::path now = "ux0:data/ykw2", before = "ux0:data/clockwork";

static bool there(const std::filesystem::path &p) {
    std::error_code ec;
    return std::filesystem::exists(p, ec);
}

std::filesystem::path place(const char *name) { return !there(now / name) && there(before / name) ? before / name : now / name; }

// Whether a file may be a copy of a cartridge: by its name, without its case. Of one cut in parts, the first counts for all
static bool may_be_dump(const std::filesystem::path &p) {
    std::string e = p.extension().string();
    for (char &c : e) c = char(std::tolower(uint8_t(c)));
    return e == ".3ds" || e == ".cci" || e == ".cxi" || e == ".cia" || e == ".app" || e == ".000";
}

Files find(const char *binary) {
    Files f;
    const std::string code = std::string(binary) + ".suprx";
    const std::filesystem::path folders[] = {now / "rom", now, now / "dump", before / "rom", before / "dump"};
    f.dump = now / "rom" / (std::string(binary) + ".3ds"), f.code = now / "rom" / code;
    for (const auto &folder : folders) {
        std::error_code ec;
        if (!f.has_code && there(folder / code)) f.code = folder / code, f.has_code = true;
        if (f.programs.empty() && there(folder / "programs.bin")) f.programs = folder / "programs.bin";
        std::vector<std::filesystem::path> all;
        if (!f.has_dump)
            for (auto &e : std::filesystem::directory_iterator(folder, ec))
                if (may_be_dump(e.path())) all.push_back(e.path());
        std::sort(all.begin(), all.end());
        for (const auto &p : all) {
            const auto id = peek_program_id(p);
            const frontend::KnownDump *d = id ? frontend::find_dump(*id) : nullptr;
            LOG("home: %s: %s", p.string().c_str(), d ? d->binary : id ? "not a game Clockwork knows" : "encrypted, cut short or something else");
            if (d && std::strcmp(d->binary, binary) == 0) {
                f.dump = p, f.has_dump = true;
                break;
            }
            // the nearest to what is wanted is what there is to say
            if (d) f.state = Files::OTHER, f.about = p.filename().string() + ": " + d->version + (*d->version ? ", " : "") + frontend::region_name(d->region);
            else if (f.state != Files::OTHER) f.state = Files::UNREADABLE, f.about = p.filename().string();
        }
    }
    if (f.has_dump) f.state = f.has_code ? Files::GOOD : Files::NO_CODE, f.about.clear();
    LOG("home: the copy of the game: %s; its code: %s", f.has_dump ? f.dump.string().c_str() : "missing", f.has_code ? f.code.string().c_str() : "missing");
    return f;
}

std::string wishes() {
    std::string all;
    for (const char *name : {"settings.ini", "layouts.txt", "config.txt"}) // the last word is config.txt's
        if (std::ifstream in(place(name)); in) all.append(std::istreambuf_iterator<char>(in), {}), all += '\n';
    return all;
}

} // namespace home
