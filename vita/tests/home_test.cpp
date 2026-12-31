// vita/src/home.cpp and notices.cpp, on a PC: where the player's files are looked for, old folder included, what is said when one is missing, and that
// as pictures.
//   home_test <folder to work in>
#include "home.h"
#include "notices.h"
#include "png.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <optional>

namespace fs = std::filesystem;
static int failures = 0;
static void check(bool good, const char *what) {
    if (!good) failures++, std::printf("wrong: %s\n", what);
}
// stands for dump.cpp's: the first eight bytes of the test's files, if they say so
std::optional<uint64_t> peek_program_id(const fs::path &p) {
    std::ifstream in(p, std::ios::binary);
    char b[12] = {};
    in.read(b, 12);
    uint64_t id;
    std::memcpy(&id, b + 4, 8);
    return std::memcmp(b, "GAME", 4) == 0 ? std::optional<uint64_t>(id) : std::nullopt;
}
static void put(const fs::path &p, uint64_t id = 0, const char *text = "") {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary);
    if (id) out.write("GAME", 4), out.write(reinterpret_cast<const char *>(&id), 8);
    out << text;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    const fs::path work = fs::path(argv[1]) / "card";
    constexpr uint64_t EUROPE = 0x00040000001B2900, USA = 0x00040000001B2700, BONY = 0x000400000019AB00, FLESHY = 0x000400000019AC00, JAPAN = 0x0004000000155100, THIRD = 0x00040000001D6800;
    auto fresh = [&] { fs::remove_all(work), home::now = work / "ykw2", home::before = work / "clockwork"; };
    std::vector<uint32_t> px(960 * 544);
    const Canvas canvas{px.data(), 960, 544, 960};
    auto picture = [&](home::Files f, const char *name) {
        for (fs::path *p : {&f.dump, &f.code}) { // as they are on the console
            std::string s = p->generic_string(), w = work.generic_string() + "/";
            if (s.rfind(w, 0) == 0) *p = "ux0:data/" + s.substr(w.size());
        }
        for (bool french : {true, false}) {
            notices::missing(canvas, f, french);
            bool full = true;
            for (uint32_t p : px) full &= p >> 24 == 255;
            check(full, "all of the screen");
            write_png(std::string(argv[1]) + "/notice_" + name + (french ? "_fr" : "_en") + ".png", px.data(), 960, 544);
        }
    };
    using F = home::Files;

    fresh();
    F f = home::find("yw2");
    check(f.state == F::NO_DUMP && !f.has_dump && !f.has_code && !f.version && f.dump == home::now / "rom" / "" && f.code == home::now / "rom" / "", "nothing at all: where both should be");
    picture(f, "nothing");
    put(home::now / "rom" / "readme.txt"), put(home::now / "rom" / "Game.3DS", 0, "scrambled");
    f = home::find("yw2"), check(f.state == F::UNREADABLE && f.about == "Game.3DS", "one that can't be read"), picture(f, "unreadable");
    put(home::now / "rom" / "other.cia", THIRD);
    f = home::find("yw2"), check(f.state == F::OTHER && f.about == "other.cia: Yo-kai Watch 3", "another game"), picture(f, "other");
    put(home::now / "rom" / "yw2_eur.suprx"), f = home::find("yw2"), check(!f.has_dump && f.has_code && f.code.filename() == "yw2_eur.suprx", "the code alone"), picture(f, "no_dump"), fs::remove(home::now / "rom" / "yw2_eur.suprx");
    put(home::now / "rom" / "z my game.000", EUROPE), put(home::now / "rom" / "z my game.001", 0, "more");
    f = home::find("yw2"), check(f.state == F::NO_CODE && f.has_dump && f.dump.filename() == "z my game.000" && f.about.empty(), "the copy in parts, whatever its name"), picture(f, "no_code");
    f.state = F::BAD_CODE, f.has_code = true, f.about = "version 1/2", picture(f, "bad_code");
    put(home::now / "rom" / "yw2.suprx"), check(home::find("yw2").state == F::NO_CODE, "the code of another version is of no use");
    put(home::now / "rom" / "yw2_eur.suprx");
    f = home::find("yw2"), check(f.state == F::GOOD && f.programs.empty(), "all there");
    put(home::now / "rom" / "programs.bin"), check(home::find("yw2").programs == home::now / "rom" / "programs.bin", "and the programs");

    // every version there is of it: its own code, by its own name
    int versions = 0;
    for (const frontend::KnownDump &d : frontend::KNOWN_DUMPS) {
        if (std::strcmp(d.game, "yw2")) continue;
        versions++, fresh();
        put(home::now / "rom" / "mine.cci", d.program_id);
        f = home::find("yw2"), check(f.state == F::NO_CODE && f.version == &d && f.code == home::now / "rom" / (std::string(d.binary) + ".suprx"), "whose copy it is, and which code it needs");
        if (d.program_id == USA || d.program_id == BONY || d.program_id == JAPAN) picture(f, d.binary);
        put(f.code), f = home::find("yw2"), check(f.state == F::GOOD && f.version == &d, "with that, it can start");
        for (const frontend::KnownDump &o : frontend::KNOWN_DUMPS) { // a file that has been renamed, or was made from the other one of two that share their name
            GameModule m{GAME_MODULE_MAGIC, GAME_MODULE_VERSION, {}, reinterpret_cast<const RecompEntry *>(&versions), 1, nullptr, {o.program_id}};
            std::strcpy(m.binary, o.binary);
            check(home::wrong_code(m, d).empty() == (&o == &d), "a code is for the version it was made from, and no other");
            m.programs[0] = 0, m.programs[1] = d.program_id;
            check(home::wrong_code(m, d).empty() == !std::strcmp(o.binary, d.binary), "or for both, when it was made from both");
            m.programs[1] = 0, check(home::wrong_code(m, d).empty() == !std::strcmp(o.binary, d.binary), "the first files don't say from which");
        }
    }
    check(versions == 12, "Psychic Specters, Bony Spirits and Fleshy Souls, in four regions, as far as Clockwork knows them");
    GameModule m{};
    check(!home::wrong_code(m, frontend::KNOWN_DUMPS[3]).empty(), "one that has said nothing"), m.magic = GAME_MODULE_MAGIC, m.version = 7, check(home::wrong_code(m, frontend::KNOWN_DUMPS[3]) == "version 7/1", "or is of another time");

    // several copies at once: the one that can start, and of two the one that is asked for
    fresh();
    put(home::now / "rom" / "a.3ds", BONY), put(home::now / "rom" / "b.3ds", EUROPE), put(home::now / "rom" / "c.3ds", USA), put(home::now / "rom" / "d.3ds", FLESHY);
    check(home::find("yw2").dump.filename() == "a.3ds", "the first, for want of anything better");
    put(home::now / "rom" / "yw2.suprx"), check(home::find("yw2").dump.filename() == "c.3ds", "the one that has its code");
    put(home::now / "rom" / "yw2_eur.suprx"), check(home::find("yw2").dump.filename() == "b.3ds", "of two, the first");
    put(home::now / "config.txt", 0, "copy=c.3ds\n"), check(home::find("yw2").dump.filename() == "c.3ds", "or the one that is asked for");
    put(home::now / "config.txt", 0, "copy=d.3ds\n"), check(home::find("yw2").dump.filename() == "b.3ds", "if it can start");

    // from the first months: everything is used where it is
    fresh();
    put(home::before / "dump" / "yw2_eur.3ds.000", EUROPE), put(home::before / "games" / "00040000001b2900" / "save" / "head.yw", 0, "mine"), put(home::before / "shaders" / "a.gxp");
    put(home::now / "rom" / "yw2_eur.suprx"), put(home::now / "log.txt");
    f = home::find("yw2"), check(f.state == F::GOOD && f.dump == home::before / "dump" / "yw2_eur.3ds.000", "the old folder's copy");
    check(home::place("games") == home::before / "games" && home::place("shaders") == home::before / "shaders" && home::place("log.txt") == home::now / "log.txt", "its saves");
    check(home::place("config.txt") == home::now / "config.txt", "what is new goes in the new one");
    fs::rename(home::before / "games", home::now / "games");
    check(home::place("games") == home::now / "games" && home::place("shaders") == home::before / "shaders", "and once they are moved, there");
    fs::rename(home::before / "dump", home::now / "dump"), check(home::find("yw2").state == F::GOOD, "the copy, too");

    // the player's wishes: the new file has the last word
    fresh();
    check(home::wishes().empty(), "none");
    put(home::before / "layouts.txt", 0, "hud=off\norders=left"), check(home::wishes() == "hud=off\norders=left\n", "the old ones");
    put(home::now / "config.txt", 0, "orders=right\n");
    const std::string w = home::wishes();
    check(w.rfind("orders=right") > w.rfind("orders=left") && w.find("hud=off") != std::string::npos, "after them the new one's");

    for (bool french : {true, false}) {
        notices::stopped(canvas, "ux0:data/ykw2/rom/yw2_eur.3ds is truncated (read at 0x1234567)", "ux0:data/ykw2/log.txt", french);
        write_png(std::string(argv[1]) + "/notice_stopped" + (french ? "_fr" : "_en") + ".png", px.data(), 960, 544);
    }
    fs::remove_all(work);
    std::printf("home: %d wrong\n", failures);
    return failures != 0;
}
