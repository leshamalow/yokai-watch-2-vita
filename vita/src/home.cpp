#include "home.h"

#include "config.h"
#include "dump.h"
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

Files find(const char *game) {
    Files f;
    const std::filesystem::path folders[] = {now / "rom", now, now / "dump", before / "rom", before / "dump"};
    auto code_of = [&](const char *binary) {
        for (const auto &folder : folders)
            if (auto p = folder / (std::string(binary) + ".suprx"); there(p)) return p;
        return std::filesystem::path();
    };
    f.dump = f.code = now / "rom" / "";
    struct Copy {
        std::filesystem::path dump, code;
        const frontend::KnownDump *version;
    };
    std::vector<Copy> copies;
    for (const auto &folder : folders) {
        std::error_code ec;
        if (f.programs.empty() && there(folder / "programs.bin")) f.programs = folder / "programs.bin";
        std::vector<std::filesystem::path> all;
        for (auto &e : std::filesystem::directory_iterator(folder, ec))
            if (may_be_dump(e.path())) all.push_back(e.path());
        std::sort(all.begin(), all.end());
        for (const auto &p : all) {
            const auto id = peek_program_id(p);
            const frontend::KnownDump *d = id ? frontend::find_dump(*id) : nullptr;
            LOG("home: %s: %s", p.string().c_str(), d ? d->binary : id ? "not a game Clockwork knows" : "encrypted, cut short or something else");
            if (d && std::strcmp(d->game, game) == 0) copies.push_back({p, code_of(d->binary), d});
            // the nearest to what is wanted is what there is to say
            else if (d) f.state = Files::OTHER, f.about = p.filename().string() + ": " + frontend::find_game(d->game)->title;
            else if (f.state != Files::OTHER) f.state = Files::UNREADABLE, f.about = p.filename().string();
        }
    }
    if (!copies.empty()) {
        const std::string wanted = copies.size() > 1 ? config::get(wishes(), "copy") : "";
        const Copy *best = nullptr;
        int most = -1;
        for (const Copy &c : copies)
            if (const int worth = (c.code.empty() ? 0 : 2) + (!wanted.empty() && c.dump.filename().string().rfind(wanted, 0) == 0 ? 1 : 0); worth > most) best = &c, most = worth;
        f.dump = best->dump, f.has_dump = true, f.version = best->version, f.about.clear();
        f.has_code = !best->code.empty(), f.code = f.has_code ? best->code : now / "rom" / (std::string(best->version->binary) + ".suprx");
        f.state = f.has_code ? Files::GOOD : Files::NO_CODE;
    } else // the code may be there already
        for (const frontend::KnownDump &d : frontend::KNOWN_DUMPS)
            if (std::strcmp(d.game, game) == 0 && !f.has_code)
                if (auto p = code_of(d.binary); !p.empty()) f.code = p, f.has_code = true;
    LOG("home: the copy of the game: %s%s%s%s; its code: %s", f.has_dump ? f.dump.string().c_str() : "missing", f.version ? " (" : "", f.version ? frontend::version_label(*f.version).c_str() : "", f.version ? ")" : "",
        f.has_code ? f.code.string().c_str() : "missing");
    return f;
}

std::string wrong_code(const GameModule &c, const frontend::KnownDump &version) {
    if (c.magic != GAME_MODULE_MAGIC) return "start";
    if (c.version != GAME_MODULE_VERSION || !c.functions) return "version " + std::to_string(c.version) + "/" + std::to_string(GAME_MODULE_VERSION);
    const std::string binary(c.binary, strnlen(c.binary, sizeof c.binary));
    if (binary != version.binary) return binary + ", not " + version.binary;
    // versions that were sold together share a name, but the code is only good for those it was made from. The first files don't say
    bool told = false;
    for (uint64_t id : c.programs) {
        if (id == version.program_id) return {};
        told |= id != 0;
    }
    return told ? std::string("not made from ") + version.version : std::string();
}

std::string wishes() {
    std::string all;
    for (const char *name : {"settings.ini", "layouts.txt", "config.txt"}) // the last word is config.txt's
        if (std::ifstream in(place(name)); in) all.append(std::istreambuf_iterator<char>(in), {}), all += '\n';
    return all;
}

} // namespace home
