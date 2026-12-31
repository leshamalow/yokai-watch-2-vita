/*
 * The game's own code as a file apart from the .vpk: compiled on the player's PC from the player's dump (vita/build_game.ps1),
 * copied to the console next to the dump, and loaded from there. So the .vpk holds nothing of the game. The PC version has the same
 * with a library (runtime/src/recomp_module.h).
 */
#ifndef GAME_MODULE_H
#define GAME_MODULE_H

#include "recomp.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GAME_MODULE_MAGIC 0x4B4C4359u /* "YCLK" */
/* one more whenever these structures or recomp.h's contract change: the file then has to be made again */
#define GAME_MODULE_VERSION 1u
#define GAME_MODULE_PROGRAMS 4
#define GAME_MODULE_HAS_ROOM 0x4D4F4F52u /* "ROOM": see `programs` */

typedef struct GameHost { /* what the generated code needs of the runtime */
    uint32_t version;
    void (*svc)(Ctx *ctx, uint32_t imm, uint32_t addr);
    void (*call_indirect)(Ctx *ctx, uint32_t target);
    void (*unhandled)(Ctx *ctx, uint32_t addr, const char *what);
    void (*coproc)(Ctx *ctx, uint32_t addr, uint32_t raw);
} GameHost;

typedef struct GameModule { /* what the runtime gets from the file */
    uint32_t magic, version;
    char binary[32];              /* whose code it is: KNOWN_DUMPS in frontend/games.h */
    const RecompEntry *functions;
    uint32_t count;
    uintptr_t *page;              /* its own recomp_page, to be kept like the runtime's: mem::share_pages */
    /* The program ids of the copies it was made from, 0 for none. The first runtimes had no room for them: those that have say so in
       `count` beforehand. The first files leave them as they are, all 0 */
    uint64_t programs[GAME_MODULE_PROGRAMS];
} GameModule;

typedef struct GameHandshake { /* module_start's argument */
    const GameHost *host;
    GameModule *module;
} GameHandshake;

#ifdef __cplusplus
}
#endif

#endif
