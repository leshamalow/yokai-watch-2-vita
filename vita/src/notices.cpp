#include "notices.h"

namespace notices {

namespace {
constexpr Ink NIGHT = {30, 27, 62}, PALE = {244, 243, 250}, DIM = {184, 180, 214}, SUN = {250, 214, 62}, GLASS = {52, 47, 98}, RED = {250, 108, 108}, GREEN = {110, 224, 150};
constexpr float LEFT = 56, WIDE = 960 - 2 * LEFT;

int top(const Canvas &c, const std::string &title) {
    c.round(0, 0, float(c.width), float(c.height), 0, NIGHT);
    c.round(LEFT, 34, 8, 34, 4, SUN);
    c.write(Font::BIG, LEFT + 24, 34, title, PALE);
    return 84;
}
void leave(const Canvas &c, bool french, const std::string &more) {
    c.ring(LEFT + 12, 505, 9, 3, RED), c.write(Font::SMALL, LEFT + 32, 492, french ? "Quitter" : "Quit", PALE);
    c.write(Font::SMALL, LEFT + WIDE - Canvas::measure(Font::SMALL, more), 492, more, DIM);
}
// one of the two files: whether it is there, what it is, and where it goes
int file(const Canvas &c, int y, bool there, const std::string &what, const std::string &where, const std::string &how, bool wrong) {
    const Ink ink = there ? GREEN : RED;
    const int high = there ? 82 : 82 + Canvas::high(Font::SMALL) * (Canvas::measure(Font::SMALL, how) > WIDE - 80 ? 2 : 1);
    c.round(LEFT, float(y), WIDE, float(high), 14, GLASS);
    const float x = LEFT + 30, m = float(y) + 27;
    if (there) c.line(x - 9, m, x - 2, m + 7, 4, ink), c.line(x - 2, m + 7, x + 10, m - 8, 4, ink);
    else c.line(x - 8, m - 8, x + 8, m + 8, 4, ink), c.line(x - 8, m + 8, x + 8, m - 8, 4, ink);
    c.write(Font::SMALL, LEFT + 58, float(y + 12), what, PALE);
    c.write(Font::SMALL, LEFT + 58, float(y + 42), where, there ? DIM : SUN);
    if (!there) c.paragraph(Font::SMALL, LEFT + 58, float(y + 70), WIDE - 80, how, wrong ? RED : DIM);
    return y + high + 14;
}
} // namespace

// "Spectres Psychiques (Europe)"
static std::string name_of(const frontend::KnownDump &d, bool french) {
    if (!french) return std::string(d.version) + " (" + frontend::region_name(d.region) + ")";
    const std::string v = d.version;
    const char *const region = d.region == frontend::Region::USA ? "États-Unis" : d.region == frontend::Region::JPN ? "Japon" : d.region == frontend::Region::KOR ? "Corée" : "Europe";
    return (v == "Psychic Specters" ? "Spectres Psychiques" : v == "Bony Spirits" ? "Esprits farceurs" : v == "Fleshy Souls" ? "Fantômes bouffis" : v) + " (" + region + ")";
}

void missing(const Canvas &c, const home::Files &f, bool french) {
    using F = home::Files;
    int y = top(c, french ? "Il manque des fichiers du jeu" : "Some files of the game are missing");
    y = c.paragraph(Font::SMALL, LEFT, float(y), WIDE, french ? "Cette application ne contient aucun fichier du jeu : chacun apporte les siens, faits à partir de sa propre cartouche."
                                                              : "Nothing of the game is in this application: you bring your own files, made from your own cartridge.", DIM) + 12;
    // where they go: said in full, as VitaShell shows it
    std::string how = french ? "La cartouche copiée avec GodMode9 et déchiffrée : n'importe quelle version de Yo-kai Watch 2, sous le nom que vous voulez."
                             : "The cartridge, copied with GodMode9 and decrypted: any version of Yo-kai Watch 2, under any name.";
    if (f.state == F::UNREADABLE) how = f.about + (french ? " est chiffré, incomplet, ou d'un autre type : déchiffrez-le avec GodMode9." : " is encrypted, cut short or something else: decrypt it with GodMode9.");
    if (f.state == F::OTHER) how = f.about + (french ? ". Il faut une version de Yo-kai Watch 2." : ". This needs a version of Yo-kai Watch 2.");
    y = file(c, y, f.has_dump, (french ? "La copie de votre cartouche" : "The copy of your cartridge") + (f.version ? (french ? " : " : ": ") + name_of(*f.version, french) : std::string()),
             f.has_dump ? f.dump.generic_string() : f.dump.generic_string() + (french ? "jeu.3ds   (ou en morceaux : .000, .001...)" : "game.3ds   (or in parts: .000, .001...)"), how, f.state == F::UNREADABLE || f.state == F::OTHER);
    how = french ? "Fait sur votre PC, depuis cette copie, par vita\\build_game.ps1 (voir le README)." : "Made on your PC, from that copy, by vita\\build_game.ps1 (see the README).";
    if (!f.version) how = french ? "Fait sur votre PC, depuis cette copie, par vita\\build_game.ps1, qui lui donne son nom." : "Made on your PC, from that copy, by vita\\build_game.ps1, which gives it its name.";
    if (f.state == F::BAD_CODE) how = (french ? "Il ne se charge pas : copie incomplète, ou fichier fait pour une autre version. Refaites-le. (" : "It doesn't load: cut short, or made for another version. Make it again. (") + f.about + ")";
    const bool nameless = !f.version && !f.has_code;
    file(c, y, f.has_code && f.state != F::BAD_CODE, french ? "Le code de cette version du jeu" : "The code of that version of the game", f.code.generic_string() + (nameless ? "yw2....suprx" : ""), how, f.state == F::BAD_CODE);
    leave(c, french, french ? "Puis relancez le jeu." : "Then start the game again.");
}

void stopped(const Canvas &c, const std::string &why, const std::string &log, bool french) {
    int y = top(c, french ? "Le jeu s'est arrêté" : "The game has stopped");
    y = c.paragraph(Font::SMALL, LEFT, float(y + 6), WIDE, why, PALE) + 18;
    c.paragraph(Font::SMALL, LEFT, float(y), WIDE, (french ? "Le détail est dans " : "The details are in ") + log + (french ? ". Votre dernière sauvegarde est intacte." : ". Your last save is as it was."), DIM);
    leave(c, french, "");
}

} // namespace notices
