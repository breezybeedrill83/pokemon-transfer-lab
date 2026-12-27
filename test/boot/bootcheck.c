/* bootcheck - boot a GBA game in mGBA (no window) with a given save, press a
 * scripted series of buttons, write screenshots, and dump EWRAM.
 *
 *   bootcheck ROM SAVE OUTPREFIX STEP...
 * STEP is FRAMES:KEYS[:shot]  KEYS = letters A B S(select) T(start) R L U D, or -.
 * Writes OUTPREFIX-N.ppm for each shot and OUTPREFIX-ewram.bin / -iwram.bin
 * at the end.
 *
 * Build mGBA (github.com/mgba-emu/mgba) with cmake -DBUILD_QT=OFF
 * -DBUILD_SDL=OFF -DM_CORE_GB=OFF (plus other features off), then compile this
 * with the same -D flags mGBA's own files used (ninja -t commands mgba-headless
 * | grep headless-main.c), -I<mgba>/include -I<build>/include -L<build> -lmgba.
 * Without the matching flags struct mCore has a different layout and crashes.
 *
 * FireRed/LeafGreen: on Continue the game plays "Previously on your quest";
 * press B a few times before reading the PC from memory. The PC is at the
 * address stored at 0x03005010 (gPokemonStoragePtr).
 */
#include <mgba/flags.h>
#include <mgba/core/core.h>
#include <mgba-util/vfs.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t keys_of(const char *s)
{
    uint32_t k = 0;
    for (; *s && *s != ':'; s++) switch (*s) {
        case 'A': k |= 1 << 0; break; case 'B': k |= 1 << 1; break;
        case 'S': k |= 1 << 2; break; case 'T': k |= 1 << 3; break;
        case 'R': k |= 1 << 4; break; case 'L': k |= 1 << 5; break;
        case 'U': k |= 1 << 6; break; case 'D': k |= 1 << 7; break;
    }
    return k;
}

int main(int argc, char **argv)
{
    if (argc < 5) { fprintf(stderr, "usage: bootcheck ROM SAVE OUTPREFIX STEP...\n"); return 2; }
    struct mCore *core = mCoreFind(argv[1]);
    if (!core || !core->init(core)) { fprintf(stderr, "no core\n"); return 1; }
    mCoreInitConfig(core, NULL);
    unsigned w, h;
    core->baseVideoSize(core, &w, &h);
    mColor *fb = calloc((size_t)w * h, sizeof *fb);
    core->setVideoBuffer(core, fb, w);
    if (!mCoreLoadFile(core, argv[1])) { fprintf(stderr, "cannot load ROM\n"); return 1; }
    struct VFile *sv = VFileOpen(argv[2], O_RDWR);
    if (!sv || !core->loadSave(core, sv)) { fprintf(stderr, "cannot load save\n"); return 1; }
    core->reset(core);

    int shot = 0;
    for (int i = 4; i < argc; i++) {
        int frames = atoi(argv[i]);
        const char *ks = strchr(argv[i], ':');
        uint32_t k = ks ? keys_of(ks + 1) : 0;
        int take = ks && strstr(ks + 1, ":shot") != NULL;
        for (int f = 0; f < frames; f++) {
            /* hold the keys for the first 6 frames of a step, then release */
            core->setKeys(core, f < 6 ? k : 0);
            core->runFrame(core);
        }
        if (take) {
            char name[512];
            snprintf(name, sizeof name, "%s-%d.ppm", argv[3], shot++);
            FILE *o = fopen(name, "wb");
            fprintf(o, "P6 %u %u 255\n", w, h);
            for (unsigned p = 0; p < w * h; p++) {
                uint32_t c = fb[p];          /* XBGR8 */
                fputc(c & 0xFF, o); fputc((c >> 8) & 0xFF, o); fputc((c >> 16) & 0xFF, o);
            }
            fclose(o);
        }
    }
    char name[512];
    snprintf(name, sizeof name, "%s-ewram.bin", argv[3]);
    FILE *o = fopen(name, "wb");
    for (uint32_t a = 0x02000000; a < 0x02040000; a++) fputc(core->busRead8(core, a), o);
    fclose(o);
    snprintf(name, sizeof name, "%s-iwram.bin", argv[3]);
    o = fopen(name, "wb");
    for (uint32_t a = 0x03000000; a < 0x03008000; a++) fputc(core->busRead8(core, a), o);
    fclose(o);
    core->deinit(core);
    return 0;
}
