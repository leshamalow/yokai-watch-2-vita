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
    constexpr uint64_t EUROPE = 0x00040000001B2900, USA = 0x00040000001B2700;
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
    F f = home::find("yw2_eur");
    check(f.state == F::NO_DUMP && !f.has_dump && !f.has_code && f.dump == home::now / "rom" / "yw2_eur.3ds" && f.code == home::now / "rom" / "yw2_eur.suprx", "nothing at all: where both should be");
    picture(f, "nothing");
    put(home::now / "rom" / "readme.txt"), put(home::now / "rom" / "Game.3DS", 0, "scrambled");
    f = home::find("yw2_eur"), check(f.state == F::UNREADABLE && f.about == "Game.3DS", "one that can't be read"), picture(f, "unreadable");
    put(home::now / "rom" / "other.cia", USA);
    f = home::find("yw2_eur"), check(f.state == F::OTHER && f.about == "other.cia: Psychic Specters, USA", "another version"), picture(f, "other");
    put(home::now / "rom" / "z my game.000", EUROPE), put(home::now / "rom" / "z my game.001", 0, "more");
    f = home::find("yw2_eur"), check(f.state == F::NO_CODE && f.has_dump && f.dump.filename() == "z my game.000", "the copy in parts, whatever its name"), picture(f, "no_code");
    f.state = F::BAD_CODE, f.has_code = true, f.about = "version 1/2", picture(f, "bad_code");
    put(home::now / "rom" / "yw2_eur.suprx");
    f = home::find("yw2_eur"), check(f.state == F::GOOD && f.programs.empty(), "all there");
    put(home::now / "rom" / "programs.bin"), check(home::find("yw2_eur").programs == home::now / "rom" / "programs.bin", "and the programs");

    // from the first months: everything is used where it is
    fresh();
    put(home::before / "dump" / "yw2_eur.3ds.000", EUROPE), put(home::before / "games" / "00040000001b2900" / "save" / "head.yw", 0, "mine"), put(home::before / "shaders" / "a.gxp");
    put(home::now / "rom" / "yw2_eur.suprx"), put(home::now / "log.txt");
    f = home::find("yw2_eur"), check(f.state == F::GOOD && f.dump == home::before / "dump" / "yw2_eur.3ds.000", "the old folder's copy");
    check(home::place("games") == home::before / "games" && home::place("shaders") == home::before / "shaders" && home::place("log.txt") == home::now / "log.txt", "its saves");
    check(home::place("config.txt") == home::now / "config.txt", "what is new goes in the new one");
    fs::rename(home::before / "games", home::now / "games");
    check(home::place("games") == home::now / "games" && home::place("shaders") == home::before / "shaders", "and once they are moved, there");
    fs::rename(home::before / "dump", home::now / "dump"), check(home::find("yw2_eur").state == F::GOOD, "the copy, too");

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
