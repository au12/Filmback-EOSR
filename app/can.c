/*
 * can.c - film cartridges: a cylinder with black caps, a label around it, and the
 * slot that the film comes out of.
 *
 * A label is a list of bands and words, whose letters are outlines (letters.c).
 * labels[] holds one for each film in films/, drawn after the real cartridge as a bow
 * to it, and eight for films that people make themselves. They are the same as in the
 * 5D's Filmback. What is new is the light: the label is rolled out flat, and each
 * column of the cylinder is lit by the way it faces.
 *
 * The cartridges of the films that come with Filmback are drawn on the computer that
 * builds it, by this same code. The camera only draws those of your own films.
 *
 * GPL-2.0-or-later. Part of Filmback.
 */
#include "can.h"

const short can_units[CANS] = { 436, 100, 72 };

#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* ------------------------------------------------------------- labels
 *
 * a: around, 256 is a quarter turn, 0 the front, less is further left.
 * v: down, 0..255. Sizes: how tall a capital is, in the same measure as a.
 * The words run up the cartridge, as on real ones. */

enum { L_WHITE, L_LIGHT, L_DARK, L_BLACK, L_C1, L_C2, L_C3, L_REAL, L_TEXT = L_REAL, L_TEXT2 };    /* inks; the last two: black or white, whichever can be read on C1 or C2 */
enum { SOLID, CHECKERS, DASHES, STRIPES, TRIANGLE, ROUND };
enum { ITALIC = 1, HEAVY = 2 };
#define BANDS 4
#define WORDS 7
typedef struct { int16_t from, to, top, end; uint8_t ink, is; } band;
typedef struct { int16_t a, low, size; uint8_t ink, how; const char *say; } words;     /* low: where they begin, at the bottom */
typedef struct { uint8_t base; band band[BANDS]; words words[WORDS]; } label;

/* the front of the cartridge ends at 256, and what is seen well at about 200 */
enum { EDGE = 330 };

static const label labels[FB_LABELS] = {
    /* 0..7: for films of your own */
    [0] = { L_C1, { {-512, 512, 0, 16, L_C2, SOLID}, {-512, 512, 236, 256, L_C2, SOLID} },
        { {5, 226, 78, L_TEXT, 0, "%W"}, {-105, 226, 34, L_TEXT, ITALIC, "%M"}, {105, 226, 40, L_TEXT, 0, "%i"}, {105, 116, 26, L_TEXT, 0, "%K"} } },
    [1] = { L_C1, { {-512, 512, 170, 256, L_C2, SOLID}, {-512, 512, 164, 170, L_WHITE, SOLID} },
        { {0, 154, 74, L_TEXT, 0, "%W"}, {-110, 154, 32, L_TEXT, ITALIC, "%M"}, {105, 154, 40, L_TEXT, 0, "%i"} } },
    [2] = { L_C1, { {62, 142, 0, 256, L_C2, SOLID}, {148, 160, 0, 256, L_C2, SOLID} },
        { {-12, 238, 82, L_TEXT, 0, "%W"}, {-120, 238, 36, L_TEXT, ITALIC, "%M"}, {102, 238, 46, L_TEXT2, 0, "%i"} } },
    [3] = { L_BLACK, { {-EDGE, -100, 0, 256, L_C1, SOLID}, {-512, 512, 0, 34, L_C1, SOLID} },
        { {8, 238, 82, L_WHITE, 0, "%W"}, {-150, 238, 36, L_TEXT, ITALIC, "%M"}, {105, 238, 40, L_C1, 0, "%i"}, {105, 160, 24, L_LIGHT, 0, "%K"} } },
    [4] = { L_WHITE, { {-EDGE, -90, 0, 256, L_C1, SOLID}, {70, EDGE, 0, 256, L_C1, SOLID}, {58, 64, 0, 256, L_C2, SOLID} },
        { {-14, 238, 78, L_BLACK, 0, "%W"}, {-140, 238, 40, L_TEXT, ITALIC, "%M"}, {112, 238, 50, L_TEXT, 0, "%i"}, {165, 238, 24, L_TEXT, 0, "%K"} } },
    [5] = { L_C1, { {60, 76, 0, 256, L_C2, SOLID}, {90, 106, 0, 256, L_C2, SOLID}, {120, 136, 0, 256, L_C2, SOLID} },
        { {-10, 238, 82, L_TEXT, 0, "%W"}, {-120, 238, 36, L_TEXT, ITALIC, "%M"}, {175, 238, 40, L_TEXT, 0, "%i"} } },
    [6] = { L_C1, { {-230, 10, 0, 110, L_C2, ROUND}, {-512, 512, 240, 256, L_BLACK, SOLID} },
        { {0, 226, 72, L_TEXT, 0, "%W"}, {-105, 226, 34, L_TEXT, ITALIC, "%M"}, {100, 226, 44, L_TEXT, 0, "%i"} } },
    [7] = { L_BLACK, { {-215, -165, 0, 256, L_C2, DASHES}, {110, EDGE, 0, 256, L_C1, SOLID} },
        { {10, 238, 80, L_C1, 0, "%W"}, {-100, 238, 34, L_WHITE, ITALIC, "%M"}, {155, 238, 50, L_TEXT, 0, "%i"}, {80, 238, 22, L_LIGHT, 0, "%K"} } },

    /* Portra and Ektar: black, a yellow edge, the name large in white */
    [8] = { L_BLACK, { {-EDGE, -140, 0, 256, L_C1, SOLID} },
        { {12, 240, 82, L_WHITE, 0, "%W"}, {-88, 240, 34, L_WHITE, ITALIC, "Kodak Professional"}, {100, 240, 24, L_LIGHT, 0, "Color Negative Film"}, {100, 42, 24, L_LIGHT, 0, "C-41"} } },
    /* Gold: yellow all over */
    [9] = { L_C1, { {-EDGE, -178, 0, 256, L_C2, SOLID}, {160, 172, 0, 256, L_C2, SOLID} },
        { {-122, 240, 38, L_BLACK, ITALIC, "DX %i 36"}, {-64, 240, 18, L_BLACK, 0, "35mm color print film"}, {10, 240, 86, L_BLACK, HEAVY, "%i"}, {10, 118, 52, L_C2, HEAVY, "GOLD"}, {104, 240, 60, L_BLACK, HEAVY, "Kodak"} } },
    /* UltraMax: a blue band and a red line on yellow */
    [10] = { L_C1, { {-105, 48, 0, 256, L_C2, SOLID}, {48, 68, 0, 256, L_C3, SOLID} },
        { {-160, 240, 34, L_BLACK, ITALIC, "DX %i 36"}, {-60, 240, 56, L_WHITE, HEAVY, "ULTRAMAX"}, {14, 240, 52, L_C1, HEAVY, "%i"}, {118, 240, 64, L_BLACK, HEAVY, "Kodak"} } },
    /* Pro 400H: white, black, green; the name in cream */
    [11] = { L_BLACK, { {-EDGE, -112, 0, 256, L_WHITE, SOLID}, {66, EDGE, 0, 256, L_C1, SOLID} },
        { {-160, 240, 34, L_BLACK, ITALIC, "36 135"}, {-32, 240, 80, L_C2, HEAVY, "%W"}, {38, 240, 17, L_WHITE, 0, "COLOR NEGATIVE FILM"}, {106, 240, 34, L_C2, 0, "FUJICOLOR Professional"}, {168, 240, 32, L_WHITE, 0, "FUJIFILM"} } },
    /* Superia: white and spring green */
    [12] = { L_C1, { {-EDGE, -112, 0, 256, L_WHITE, SOLID}, {-190, -138, 14, 50, L_C2, SOLID} },
        { {-164, 240, 40, L_BLACK, ITALIC, "36 CH135"}, {-164, 45, 26, L_WHITE, ITALIC, "DX"}, {-14, 240, 74, L_BLACK, ITALIC | HEAVY, "X-TRA %i"}, {74, 240, 52, L_WHITE, HEAVY, "SUPERIA"}, {-84, 240, 16, L_C2, 0, "FOR COLOR PRINTS"}, {134, 240, 28, L_WHITE, 0, "FUJICOLOR"} } },
    /* CineStill 800T: black, a red perforated edge and a red band */
    [13] = { L_BLACK, { {-222, -172, 0, 256, L_C1, DASHES}, {104, EDGE, 0, 256, L_C2, SOLID} },
        { {-28, 240, 78, L_C1, ITALIC | HEAVY, "%iTungsten"}, {-132, 240, 22, L_WHITE, 0, "PUSH EI-1 EI-2 EI-3"}, {40, 240, 18, L_WHITE, 0, "Xpro C-41"}, {70, 240, 18, L_WHITE, 0, "color film for low light"}, {144, 240, 50, L_WHITE, 0, "CineStill"} } },
    /* Vision3: gray, with purple around the corner */
    [14] = { L_DARK, { {-EDGE, -118, 0, 256, L_C1, SOLID}, {-512, 512, 0, 42, L_C1, SOLID} },
        { {-164, 240, 34, L_BLACK, ITALIC, "5219 135-36"}, {-78, 240, 40, L_WHITE, 0, "KODAK"}, {-20, 240, 58, L_C1, HEAVY, "VISION3"}, {50, 240, 58, L_WHITE, HEAVY, "%iT"}, {118, 240, 20, L_LIGHT, 0, "COLOR NEGATIVE FILM  ECN-2"}, {14, 38, 26, L_BLACK, 0, "ECN-2"} } },
    /* Kodachrome: cream, coral stripes and a coral band */
    [15] = { L_C2, { {-EDGE, -58, 0, 256, L_C1, STRIPES}, {20, 176, 0, 256, L_C1, SOLID}, {-190, -112, 120, 246, L_C2, SOLID} },
        { {-150, 240, 54, L_C1, ITALIC | HEAVY, "Kodak"}, {-36, 240, 18, L_BLACK, 0, "PROCESS K-14 - PREPAID KODAK PROCESSING"}, {-4, 240, 18, L_BLACK, 0, "KODACHROME 64 - KR 135-36"}, {72, 240, 46, L_WHITE, HEAVY, "Kodachrome"}, {76, 70, 26, L_WHITE, 0, "36 EXP"}, {130, 78, 50, L_BLACK, HEAVY, "%i"} } },
    /* Ektachrome: black, with orange around the corner */
    [16] = { L_BLACK, { {-EDGE, -122, 0, 256, L_C1, SOLID}, {-512, 512, 0, 42, L_C1, SOLID} },
        { {-162, 240, 34, L_BLACK, ITALIC, "Kodak Professional"}, {-84, 240, 38, L_WHITE, ITALIC, "EKTACHROME"}, {16, 240, 94, L_WHITE, HEAVY, "E%i"}, {106, 240, 20, L_C1, 0, "COLOR REVERSAL FILM"}, {14, 38, 28, L_BLACK, 0, "E-6"} } },
    /* Provia: white, green, blue */
    [17] = { L_WHITE, { {-128, -72, 0, 256, L_C2, SOLID}, {-72, 36, 0, 256, L_C1, SOLID}, {110, 176, 0, 256, L_C2, SOLID}, {176, EDGE, 0, 256, L_C1, SOLID} },
        { {-164, 240, 32, L_BLACK, ITALIC, "36 RDPIII 135"}, {-100, 240, 34, L_WHITE, 0, "FUJICHROME"}, {-18, 240, 70, L_WHITE, 0, "%W"}, {72, 240, 20, L_BLACK, 0, "COLOR REVERSAL FILM  PROCESS CR-56/E-6"}, {142, 240, 38, L_WHITE, 0, "FUJIFILM"} } },
    /* Velvia: green on white, the name in black */
    [18] = { L_WHITE, { {-145, 30, 0, 256, L_C1, SOLID}, {184, EDGE, 0, 256, L_C1, SOLID} },
        { {-176, 240, 32, L_BLACK, ITALIC, "36"}, {-92, 240, 44, L_WHITE, ITALIC, "FUJIFILM FUJICHROME"}, {-40, 240, 19, L_WHITE, 0, "COLOR REVERSAL FILM  PROFESSIONAL"}, {-4, 240, 19, L_WHITE, 0, "ISO 50/18"}, {90, 240, 80, L_BLACK, HEAVY, "%W"} } },
    /* Tri-X: yellow under a white rim, 400TX in green */
    [19] = { L_C1, { {-512, 512, 0, 46, L_WHITE, SOLID} },
        { {-160, 240, 40, L_C2, ITALIC, "%i"}, {-6, 240, 96, L_C2, HEAVY, "%iTX"}, {76, 240, 20, L_BLACK, 0, "TRI-X  BLACK & WHITE NEGATIVE FILM"}, {124, 240, 34, L_C3, 0, "Kodak Professional"}, {14, 42, 28, L_BLACK, 0, "B&W"}, {-112, 240, 16, L_BLACK, 0, "NOTES"} } },
    /* T-Max: white, a yellow side, 100TMAX in black */
    [20] = { L_WHITE, { {-EDGE, -72, 0, 256, L_C1, SOLID}, {-512, 512, 0, 42, L_LIGHT, SOLID} },
        { {-150, 240, 32, L_BLACK, ITALIC, "100TMX  36"}, {14, 240, 82, L_BLACK, HEAVY, "%iTMAX"}, {92, 240, 20, L_BLACK, 0, "BLACK & WHITE NEGATIVE FILM"}, {134, 240, 28, L_BLACK, 0, "Kodak Professional T-MAX"}, {14, 38, 28, L_BLACK, 0, "B&W"} } },
    /* HP5: light gray, a checkered column */
    [21] = { L_LIGHT, { {20, 88, 0, 176, L_BLACK, CHECKERS} },
        { {-138, 240, 58, L_BLACK, ITALIC | HEAVY, "ILFORD"}, {-44, 240, 88, L_C1, ITALIC | HEAVY, "HP5"}, {54, 240, 40, L_BLACK, ITALIC, "PLUS"}, {130, 240, 38, L_BLACK, 0, "%i"}, {130, 188, 32, L_BLACK, 0, "BLACK & WHITE FILM"} } },
    /* FP4: black, the name in pale blue */
    [22] = { L_BLACK, { {0, 0, 0, 0, L_C1, SOLID} },
        { {-138, 240, 58, L_WHITE, ITALIC | HEAVY, "ILFORD"}, {-36, 240, 96, L_C1, ITALIC | HEAVY, "FP4"}, {-20, 112, 52, L_C1, ITALIC, "plus"}, {70, 240, 56, L_WHITE, 0, "%i"}, {130, 240, 26, L_LIGHT, 0, "BLACK & WHITE FILM"} } },
    /* Delta: white, a purple edge */
    [23] = { L_WHITE, { {-EDGE, -150, 0, 256, L_C1, SOLID}, {-22, 52, 204, 240, L_C1, TRIANGLE} },
        { {-96, 240, 56, L_BLACK, ITALIC | HEAVY, "ILFORD"}, {16, 196, 74, L_C2, HEAVY, "%W"}, {92, 240, 42, L_C1, 0, "PROFESSIONAL"}, {142, 240, 28, L_BLACK, 0, "BLACK & WHITE FILM"}, {-182, 240, 24, L_WHITE, ITALIC, "EI 3200/36  36 EXP"} } },
    /* Acros: green, white, black */
    [24] = { L_DARK, { {-EDGE, -72, 0, 256, L_C1, SOLID}, {-72, 38, 0, 256, L_WHITE, SOLID} },
        { {-168, 240, 34, L_WHITE, ITALIC, "FUJIFILM NEOPAN"}, {-112, 240, 48, L_WHITE, ITALIC | HEAVY, "%i B/W"}, {-16, 240, 82, L_BLACK, 0, "ACROS"}, {74, 240, 24, L_WHITE, 0, "ULTRA FINE GRAIN"}, {122, 240, 24, L_WHITE, 0, "FILM FOR BLACK & WHITE PRINTS"} } },
    /* no film at all: a tin loaded by hand, with a strip of tape */
    [25] = { L_LIGHT, { {-96, 104, 30, 226, L_C2, SOLID} },
        { {-6, 208, 84, L_BLACK, 0, "%W"}, {74, 208, 30, L_BLACK, ITALIC, "no film"} } },
    /* Kodak Infrared: yellow and black, and the warning everybody remembers */
    [26] = { L_C1, { {-EDGE, -128, 0, 256, L_BLACK, SOLID}, {66, 112, 0, 256, L_C2, SOLID} },
        { {-164, 240, 32, L_C1, ITALIC, "HIE 135-36"}, {-88, 240, 52, L_BLACK, HEAVY, "Kodak"}, {-88, 122, 28, L_BLACK, 0, "High Speed"}, {-6, 240, 82, L_C2, HEAVY, "Infrared"}, {89, 240, 24, L_WHITE, 0, "OPEN IN TOTAL DARKNESS"}, {140, 240, 24, L_BLACK, 0, "%K"} } },
    /* Phoenix: white letters on fire */
    [27] = { L_C1, { {-EDGE, -96, 0, 256, L_C2, STRIPES}, {80, EDGE, 0, 256, L_C2, STRIPES}, {-96, 80, 0, 24, L_C2, SOLID} },
        { {-72, 240, 36, L_WHITE, HEAVY, "HARMAN"}, {8, 240, 90, L_WHITE, 0, "PHOENIX"}, {86, 240, 28, L_WHITE, HEAVY, "ISO %i COLOR FILM"} } },
    /* Infrared Ektachrome, which was Aerochrome in a cartridge: blue, with a yellow box */
    [28] = { L_C1, { {-150, -84, 118, 244, L_C2, SOLID}, {166, EDGE, 0, 256, L_C2, SOLID} },
        { {-117, 234, 46, L_C1, HEAVY, "Kodak"}, {-117, 100, 30, L_WHITE, 0, "EIR 135-36"}, {-32, 240, 66, L_C2, HEAVY, "%W"}, {42, 240, 52, L_C2, 0, "Infrared Film"}, {112, 240, 22, L_WHITE, 0, "%K"} } },
    /* Ultra 50: white, a red side, an orange line */
    [29] = { L_WHITE, { {-EDGE, -110, 0, 256, L_C1, SOLID}, {-110, -96, 0, 256, L_C2, SOLID}, {150, EDGE, 0, 256, L_C1, SOLID} },
        { {-154, 240, 44, L_WHITE, HEAVY, "AGFA"}, {-60, 240, 34, L_BLACK, 0, "AGFACOLOR"}, {16, 240, 88, L_C1, HEAVY, "ULTRA"}, {16, 78, 88, L_BLACK, HEAVY, "%i"}, {86, 240, 24, L_BLACK, 0, "PROFESSIONAL"}, {122, 240, 20, L_BLACK, 0, "%K"} } },
    /* Ortho Plus: white, the name in dark red, PLUS in a black box */
    [30] = { L_WHITE, { {24, 84, 104, 244, L_BLACK, SOLID}, {-EDGE, -178, 0, 256, L_BLACK, SOLID} },
        { {-106, 240, 70, L_BLACK, HEAVY, "ILFORD"}, {-22, 240, 72, L_C1, HEAVY, "ORTHO"}, {54, 224, 46, L_WHITE, HEAVY, "PLUS"}, {110, 240, 40, L_BLACK, HEAVY, "%i"}, {160, 240, 22, L_BLACK, 0, "%K"} } },
    /* Verita: movie film like Vision3, in red */
    [31] = { L_DARK, { {-EDGE, -118, 0, 256, L_C1, SOLID}, {-512, 512, 0, 42, L_C1, SOLID} },
        { {-164, 240, 34, L_WHITE, ITALIC, "5206 135-36"}, {-78, 240, 40, L_WHITE, 0, "KODAK"}, {-14, 240, 70, L_C1, HEAVY, "VERITA"}, {62, 240, 60, L_WHITE, HEAVY, "%iD"}, {122, 240, 20, L_LIGHT, 0, "COLOR NEGATIVE FILM  ECN-2"}, {14, 38, 26, L_WHITE, 0, "ECN-2"} } },
    /* ColorPlus: orange and black, thin black lines */
    [32] = { L_C1, { {-EDGE, -138, 0, 256, L_BLACK, SOLID}, {134, 140, 0, 256, L_BLACK, SOLID}, {150, 156, 0, 256, L_BLACK, SOLID}, {166, 172, 0, 256, L_BLACK, SOLID} },
        { {-168, 240, 40, L_WHITE, HEAVY, "%i  36 EXP"}, {-100, 240, 34, L_BLACK, HEAVY, "35mm Film"}, {-56, 240, 34, L_BLACK, HEAVY, "for Color Prints"}, {8, 240, 58, L_C2, HEAVY, "ColorPlus"}, {92, 240, 74, L_BLACK, HEAVY, "%i"}, {92, 116, 40, L_BLACK, 0, "Kodak"} } },
    /* CineStill 400D: the 800T's sister for daylight */
    [33] = { L_BLACK, { {-222, -172, 0, 256, L_C1, DASHES}, {104, EDGE, 0, 256, L_C2, SOLID} },
        { {-28, 240, 78, L_C1, ITALIC | HEAVY, "%iDynamic"}, {-132, 240, 22, L_WHITE, 0, "PUSH EI-1 EI-2 EI-3"}, {40, 240, 18, L_WHITE, 0, "Xpro C-41"}, {70, 240, 18, L_WHITE, 0, "color film for any light"}, {144, 240, 50, L_WHITE, 0, "CineStill"} } },
    /* Vista: red, white around the corner, an orange line */
    [34] = { L_C1, { {-EDGE, -112, 0, 256, L_WHITE, SOLID}, {-112, -98, 0, 256, L_C2, SOLID}, {74, 88, 0, 256, L_C2, SOLID} },
        { {-158, 240, 42, L_C1, HEAVY, "AGFA"}, {-158, 120, 26, L_BLACK, 0, "36  DX"}, {-14, 240, 88, L_WHITE, ITALIC | HEAVY, "VISTA"}, {-14, 84, 60, L_C2, HEAVY, "%i"}, {52, 240, 20, L_WHITE, 0, "FOR COLOR PRINTS  C-41"}, {134, 240, 44, L_WHITE, 0, "AgfaColor"} } },
    /* Pan F Plus: white, an orange side, a checkered box */
    [35] = { L_WHITE, { {-EDGE, -160, 0, 256, L_C1, SOLID}, {24, 84, 62, 244, L_BLACK, CHECKERS}, {24, 84, 88, 218, L_BLACK, SOLID} },
        { {-106, 240, 70, L_BLACK, HEAVY, "ILFORD"}, {-22, 240, 72, L_C1, HEAVY, "PAN F"}, {54, 212, 46, L_WHITE, HEAVY, "PLUS"}, {110, 240, 40, L_BLACK, HEAVY, "%i"}, {160, 240, 22, L_BLACK, 0, "%K"} } },
    /* Superia 1600: white, green, and a violet line for the night */
    [36] = { L_C1, { {-EDGE, -112, 0, 256, L_WHITE, SOLID}, {50, 64, 0, 256, L_C2, SOLID}, {-190, -138, 14, 50, L_C2, SOLID} },
        { {-164, 240, 40, L_BLACK, ITALIC, "36 CU135"}, {-164, 45, 26, L_WHITE, ITALIC, "DX"}, {-62, 240, 52, L_WHITE, HEAVY, "SUPERIA"}, {10, 240, 70, L_BLACK, ITALIC | HEAVY, "%i"}, {94, 240, 20, L_WHITE, 0, "FOR COLOR PRINTS"}, {134, 240, 28, L_WHITE, 0, "FUJICOLOR"} } },
    /* Kodachrome 200: yellow, the name on a wide red band */
    [37] = { L_C2, { {-46, 58, 0, 256, L_C1, SOLID}, {-EDGE, -176, 0, 256, L_C1, SOLID} },
        { {-138, 240, 54, L_BLACK, HEAVY, "Kodak"}, {-74, 240, 20, L_BLACK, 0, "COLOR SLIDE FILM  PROCESS K-14M"}, {6, 240, 66, L_WHITE, HEAVY, "Kodachrome"}, {106, 240, 78, L_BLACK, HEAVY, "%i"}, {106, 122, 32, L_BLACK, 0, "KL 135-36"} } },
    /* Neopan 1600: black and white, a green edge, the speed in red */
    [38] = { L_BLACK, { {-EDGE, -118, 0, 256, L_C1, SOLID}, {40, 156, 0, 256, L_WHITE, SOLID}, {156, 170, 0, 256, L_C2, SOLID} },
        { {-164, 240, 34, L_WHITE, ITALIC, "36  135"}, {-82, 240, 34, L_WHITE, 0, "FUJIFILM"}, {-18, 240, 70, L_WHITE, HEAVY, "NEOPAN"}, {84, 240, 72, L_C2, ITALIC | HEAVY, "%i"}, {138, 240, 20, L_BLACK, 0, "%K"} } },
    /* Lomography: pink, with blue and yellow */
    [39] = { L_C1, { {-EDGE, -118, 0, 256, L_C2, SOLID}, {-118, -96, 0, 256, L_C3, SOLID}, {116, EDGE, 0, 256, L_C3, SOLID}, {150, 210, 0, 256, L_C2, STRIPES} },
        { {-162, 240, 32, L_WHITE, 0, "36 EXP  C-41"}, {-54, 240, 48, L_WHITE, HEAVY, "Lomography"}, {22, 240, 92, L_WHITE, HEAVY, "%i"}, {94, 240, 24, L_WHITE, 0, "%K"} } },
};

/* What a label says: %W the large words, %M the maker, %K the kind, and %i
 * the speed anywhere in the text. */
int can_text(const fb_film *f, const char *s, char *t, int room)
{
    static const char *const kind[] = { "COLOR NEGATIVE FILM", "COLOR REVERSAL FILM", "BLACK & WHITE FILM", "MOTION PICTURE FILM" };
    int n = 0; const char *w = NULL;
    if (s[0] == '%' && !s[2]) w = s[1] == 'W' ? f->words[0] ? f->words : f->name : s[1] == 'M' ? f->maker : s[1] == 'K' ? kind[f->kind & 3] : NULL;
    for (w = w ? w : s; *w && n < room - 1; w++) {
        if (w[0] != '%' || w[1] != 'i') { t[n++] = *w; continue; }
        w++;
        if (!f->iso) { n = 0; break; }                      /* a film without a speed doesn't say one */
        { char d[6]; int k = 0, v = f->iso; do d[k++] = (char)('0' + v % 10); while (v /= 10); while (k && n < room - 1) t[n++] = d[--k]; }
    }
    t[n] = 0;
    return n;
}

static int bright(const uint8_t *c) { return (c[0] * 77 + c[1] * 150 + c[2] * 29) >> 8; }

static const uint8_t *ink_color(const fb_film *f, int ink)
{
    static const uint8_t plain[4][3] = { { 244, 241, 234 }, { 190, 189, 186 }, { 58, 58, 62 }, { 20, 19, 20 } };
    if (ink >= L_TEXT) ink = bright(ink == L_TEXT ? f->accent : f->accent2) > 110 ? L_BLACK : L_WHITE;
    return ink == L_C1 ? f->accent : ink == L_C2 ? f->accent2 : ink == L_C3 ? f->accent3 : plain[ink];
}
static int real_ink(const fb_film *f, int ink)
{
    return ink < L_TEXT ? ink : bright(ink == L_TEXT ? f->accent : f->accent2) > 110 ? L_BLACK : L_WHITE;
}

/* --------------------------------------------------------- how it is lit
 *
 * All of this is worked out once per column or row, so it may take its time. */

float fb_powf(float x, float e);
float fb_sqrtf(float x);

static float step(float a, float b, float x)                /* 0 before a, 1 after b, smooth in between; b may be the smaller one */
{
    x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x;
    return x * x * (3 - 2 * x);
}
static float bump(float x, float at, float half, float soft) { x = x > at ? x - at : at - x; return 1 - step(half, half + soft, x); }
static float up(float v) { return v > 0 ? v : 0; }

/* Which way a place on the cylinder faces: from -90 to 90 degrees. */
static float facing(float x)
{
    const float a = x < 0 ? -x : x, y = 90.0f - fb_sqrtf(up(1 - a)) * 57.29578f * (1.5707288f + a * (-0.2121144f + a * (0.0742610f - a * 0.0187293f)));
    return x < 0 ? -y : y;
}

/* A lamp in front on the left, and a little light from the right, so that black ones don't drown. x: how far right, -1..1 */
static float lamp(float x)  { return up(0.8290f * fb_sqrtf(up(1 - x * x)) - 0.5592f * x); }
static float other(float x) { return up(0.4695f * fb_sqrtf(up(1 - x * x)) + 0.8829f * x); }
static float lit(float x)   { const float o = other(x); return 0.13f + 0.93f * fb_powf(lamp(x), 1.15f) + 0.10f * o * o; }
static float sheen(float a) { return 0.105f * bump(a, -31, 3.2f, 5) + 0.03f * bump(a, -31, 9, 13) + 0.055f * bump(a, 74, 2, 7); }
static float lacquer(float x, float a, float k)             /* the black caps */
{
    return 0.007f + 0.021f * lit(x) * k + 0.27f * k * bump(a, -31, 2.2f, 6) + 0.030f * k * bump(a, -31, 9, 15) + 0.030f * k * bump(a, 44, 3, 13) + 0.11f * k * bump(a, 80, 2, 6);
}

/* Light as 0..4095, and as a screen shows it. */
#define ONE 4096
static uint16_t in[256];
static uint8_t  out[ONE];
static void curves(void)
{
    int i, k = 0;
    if (in[255]) return;
    for (i = 0; i < 256; i++) { const float v = (float)i / 255.0f; in[i] = (uint16_t)(4095.0f * (v <= 0.04045f ? v / 12.92f : fb_powf((v + 0.055f) / 1.055f, 2.4f)) + 0.5f); }
    for (i = 0; i < ONE; i++) { while (k < 255 && in[k + 1] - i <= i - in[k]) k++; out[i] = (uint8_t)k; }
}
static inline int show(int v) { return out[v < 0 ? 0 : v > ONE - 1 ? ONE - 1 : v]; }
static int whole(float v) { return (int)(v < 0 ? v - 0.5f : v + 0.5f); }
static uint32_t gray(float v) { const int g = whole(v * 4095.0f); return 0xFF000000u | (uint32_t)show(g) << 16 | (uint32_t)show(g) << 8 | (uint32_t)show(g + g * 3 / 100); }

/* ------------------------------------------------------- the whole thing
 *
 * It is drawn larger than it will be, one column after the other, and each dot of the
 * picture is the mean of those that fall on it. */

typedef struct {
    int look;                           /* so many times larger           */
    int H, W, tall;                     /* all of it; the label's height  */
    int dip, cap, knob, lip, yb;        /* how round it is, a cap's edge, the end of the spool, the slot's lip; where the label begins at the sides */
    float mid, R, r;                    /* the cylinder; the label lies a little deeper */
    int turn;                           /* of the label: dots for a quarter turn */
} shape;

static void shape_of(int h, shape *s)
{
    s->look = h > 250 ? 3 : h > 120 ? 4 : 6;
    s->H = h * s->look;
    s->R = (float)s->H / 4; s->r = s->R * 0.976f; s->mid = s->R + (float)s->look;
    s->dip = s->H * 29 / 1000; s->cap = s->H * 58 / 1000; s->knob = s->cap; s->lip = s->H * 57 / 1000;
    s->tall = s->H - s->knob - 2 * s->dip - 2 * s->cap; s->yb = s->knob + s->dip + s->cap;
    s->W = s->H / 2 + s->lip + 3 * s->look;
    s->turn = whole(s->r * 1.5707963f);
}

void can_size(int h, can_place *p)
{
    shape s; shape_of(h, &s);
    p->w = (s.W + s.look - 1) / s.look; p->h = h + 1;
    p->slot = (whole(s.mid + s.r * 0.985f) + s.lip) / s.look; p->right = whole(s.mid + s.R) / s.look;
    p->top = (s.yb + s.dip * 55 / 100) / s.look; p->tall = s.tall * 985 / 1000 / s.look;
}

uint32_t can_room(int h)
{
    shape s; can_place p; shape_of(h, &s); can_size(h, &p);
    return (uint32_t)(2 * s.turn * s.tall + (s.H + 4 * s.look) * 4 + p.h * 8 + s.tall * 2 + 64);
}

/* the label, rolled out flat: a row for each step around, from its left edge to its right one */
typedef struct { uint8_t *flat; int tall; uint8_t ink; } writing;
static void letter_row(void *ctx, int y, int x, int n, const uint8_t *c)
{
    const writing *w = ctx; uint8_t *o = w->flat + y * w->tall + x; int i;
    for (i = 0; i < n; i++) if (c[i] > 127) o[i] = w->ink;
}
typedef struct { int rows; writing w; } paper;
static void letter(void *ctx) { paper *p = ctx; path_rows(p->w.tall, p->rows, letter_row, &p->w); path_new(); }

static void roll_out(const fb_film *f, const shape *s, uint8_t *flat)
{
    const label *l = &labels[f->label < FB_LABELS ? f->label : 0]; const int rows = 2 * s->turn, tall = s->tall; int i, k, y, x; paper p; char t[48];
    memset(flat, real_ink(f, l->base), (size_t)rows * (size_t)tall);
    for (i = 0; i < BANDS; i++) {
        const band *b = &l->band[i]; const int wide = (b->to - b->from) * 16, y0 = MAX((b->from + 256) * s->turn / 256, 0), y1 = MIN((b->to + 256) * s->turn / 256, rows), x0 = b->top * tall / 256, x1 = MIN(b->end * tall / 256, tall), ink = real_ink(f, b->ink);
        if (wide <= 0) continue;
        for (y = y0; y < y1; y++) {
            uint8_t *o = flat + y * tall; const int d = (2 * y + 1) * 2048 / s->turn - (b->from + 256) * 16;    /* in 1/16ths */
            if (b->is == SOLID) { memset(o + x0, ink, (size_t)(x1 - x0)); continue; }
            for (x = x0; x < x1; x++) {
                const int v = (2 * x + 1) * 2048 / tall, e = v - b->top * 16, high = (b->end - b->top) * 16; int on = 1;
                switch (b->is) {
                case CHECKERS: on = !((d * 3 / wide ^ e / 176) & 1); break;
                case DASHES:   on = (e + d / 6 + 320) % 320 < 192; break;
                case STRIPES:  on = ((d * 3 + v * 2) & 1023) >= 480; break;
                case TRIANGLE: on = (int64_t)(2 * d > wide ? 2 * d - wide : wide - 2 * d) * high <= (int64_t)wide * e; break;
                case ROUND:    { const int a = (2 * d - wide) * 256 / wide, c = (2 * e - high) * 256 / high; on = a * a + c * c <= 65536; } break;
                }
                if (on) o[x] = (uint8_t)ink;
            }
        }
    }
    p.rows = rows; p.w.flat = flat; p.w.tall = tall;
    for (i = 0; i < WORDS && l->words[i].say; i++) {
        const words *w = &l->words[i]; const int which = w->how & HEAVY ? BOLD : SEMI, room = tall * (w->low - 8) / 256; int size, narrow = 256; slant m;
        if (!can_text(f, w->say, t, sizeof t)) continue;
        for (size = w->size; ; size -= 2) {                 /* as narrow as it may be, then smaller */
            k = (int)((int64_t)text_far(which, t) * size * s->turn / (256 * 700));      /* 700: a capital, in thousandths */
            narrow = k > room ? room * 256 / k : 256;
            if (narrow >= 170 || size < 12) break;
        }
        /* the words run up; a thousandth of their size is k 65536ths of 1/16 dot */
        k = (int)(((int64_t)size * s->turn * 16 << 16) / (256 * 700));
        m.ax = -(int)((int64_t)k * narrow >> 8); m.ay = 0; m.ux = w->how & ITALIC ? -k / 5 : 0; m.uy = -k;
        p.w.ink = (uint8_t)real_ink(f, w->ink);
        path_new();
        path_text(which, &m, w->low * tall * 16 / 256, (2 * w->a + w->size - (w->size - size) + 512) * s->turn * 8 / 256, t, letter, &p);
    }
}

int can_draw(const fb_film *f, int h, uint32_t *px, void *room)
{
    shape s; can_place p; uint8_t *flat = room; uint32_t *col, *sum; uint16_t *shade; int x, y, i, k, ink[L_REAL][3]; float R, r, mid;
    const float knob_r = 0.31f; int knob_dip;
    curves(); shape_of(h, &s); can_size(h, &p);
    R = s.R; r = s.r; mid = s.mid; knob_dip = MAX(s.dip / 3, 1);
    shade = (uint16_t *)(void *)(flat + ((2 * s.turn * s.tall + 3) & ~3)); col = (uint32_t *)(void *)(shade + ((s.tall + 1) & ~1)); sum = col + s.H + 4 * s.look;
    roll_out(f, &s, flat);
    for (i = 0; i < L_REAL; i++) { const uint8_t *c = ink_color(f, i); for (k = 0; k < 3; k++) ink[i][k] = in[c[k]]; }
    for (i = 0; i < s.tall; i++) {                          /* the caps' shadow, and a little less light further down */
        const float t = ((float)i + 0.5f) / (float)s.tall;
        shade[i] = (uint16_t)whole(1024.0f * (1 - 0.62f * (1 - step(0, 0.028f, t))) * (1 - 0.34f * step(0.972f, 1, t)) * (1.03f - 0.10f * t));
    }
    memset(sum, 0, (size_t)p.h * 8);
    for (x = 0; x < p.w * s.look; x++) {
        if (fb_tick && !(x & 7) && fb_tick()) return FB_STOPPED;
        const float at = (float)x + 0.5f - mid, nx = at / R, bx = at / r; const int lx = whole(mid + r * 0.985f);
        memset(col, 0, (size_t)(s.H + 4 * s.look) * 4);
        if (x >= lx && x < lx + s.lip) {                    /* the slot's lip: the label folded around it */
            const float t = (float)(x - lx) / (float)s.lip, q = 0.05f + 0.52f * bump(t, 0.46f, 0.10f, 0.36f) - up(t - 0.9f) * 4.4f, more = 0.028f * bump(t, 0.42f, 0.05f, 0.12f);
            const uint8_t *row = flat + MIN(506 * s.turn / 256, 2 * s.turn - 1) * s.tall; const int y0 = s.yb + s.dip * 55 / 100, n = s.tall * 985 / 1000, much = whole((q > 0.012f ? q : 0.012f) * 1024), add = whole(more * 4095);
            for (y = 0; y < n; y++) {
                const int v = MAX(y + s.dip / 4, 0), *c = ink[row[MIN(v, s.tall - 1)]], e = v * 50 < s.tall ? v * 51200 / s.tall : v * 50 > s.tall * 47 ? 1024 - (v * 50 - s.tall * 47) * 171 / s.tall : 1024, m = much * e >> 10;
                col[y0 + y] = 0xFF000000u | (uint32_t)show((c[0] * m >> 10) + add) << 16 | (uint32_t)show((c[1] * m >> 10) + add) << 8 | (uint32_t)show((c[2] * m >> 10) + add);
            }
        }
        if (nx > -1 && nx < 1) {
            const float a = facing(nx), base = lacquer(nx, a, 1), front = lamp(nx), round = fb_sqrtf(1 - nx * nx); const int sag = whole(round * (float)s.dip), on = bx > -1 && bx < 1, sagb = on ? whole(fb_sqrtf(1 - bx * bx) * (float)s.dip) : sag;
            int low;
            for (low = 1; low >= 0; low--) {                /* the lower cap, the label over it, the upper cap */
                const int top = (low ? s.yb + s.tall : s.knob + s.dip) + sag;
                for (y = low ? MIN(sagb - sag - 2, 0) : 0; y < s.cap; y++) {
                    const float t = ((float)y + 0.5f) / (float)s.cap;
                    const float v = low ? base * (0.88f - 0.6f * step(0.62f, 1, t)) + 0.045f * front * bump(t, 0.08f, 0.02f, 0.08f) : base * (1 - 0.55f * step(0.72f, 1, t)) + (0.10f + 0.32f * front) * bump(t, 0.05f, 0.015f, 0.07f);
                    if (y > 0 && t > 0.2f && t < 0.6f) { col[top + y] = col[top + y - 1]; continue; }      /* nothing changes there */
                    col[top + y] = gray(v);
                }
                if (low && on) {
                    const int u0 = whole((facing(MAX(bx - 0.5f / r, -1.0f)) / 90 + 1) * (float)s.turn), u1 = whole((facing(MIN(bx + 0.5f / r, 1.0f)) / 90 + 1) * (float)s.turn), n = MIN(MAX(u1 - u0, 1), 24), first = MIN(u0, 2 * s.turn - n);
                    const int light = whole(lit(bx) * 1024), shine = whole(sheen(facing(bx)) * 4095); uint32_t *o = col + s.yb + sagb;
                    int last = -1, c0 = 0, c1 = 0, c2 = 0;
                    for (y = 0; y < s.tall; y++) {
                        const uint8_t *q = flat + first * s.tall + y; const int m = light * shade[y] >> 10, add = shine * shade[y] >> 10; int same = 1;
                        for (i = 1; i < n; i++) if (q[i * s.tall] != q[0]) { same = 0; break; }
                        if (same) { if (last != q[0]) { last = q[0]; c0 = ink[last][0]; c1 = ink[last][1]; c2 = ink[last][2]; } }
                        else { last = -1; c0 = c1 = c2 = 0; for (i = 0; i < n; i++) { const int *c = ink[q[i * s.tall]]; c0 += c[0]; c1 += c[1]; c2 += c[2]; } c0 /= n; c1 /= n; c2 /= n; }
                        o[y] = 0xFF000000u | (uint32_t)show((c0 * m >> 10) + add) << 16 | (uint32_t)show((c1 * m >> 10) + add) << 8 | (uint32_t)show((c2 * m >> 10) + add);
                    }
                }
            }
            for (y = s.knob + s.dip - sag; y < s.knob + s.dip + sag; y++) {     /* the lid, seen a little from above */
                const float dy = ((float)(y - s.knob - s.dip) + 0.5f) / (float)s.dip, far = fb_sqrtf(nx * nx + dy * dy); float v = 0.030f + 0.050f * step(0.9f, -1, nx) + 0.055f * bump(nx * 0.9f + dy * 0.35f, -0.52f, 0.05f, 0.32f);
                if (far > 0.80f && far < 0.86f) v *= 0.42f; else if (far >= 0.86f && far < 0.90f) v *= 1.45f;
                if (far > 0.955f) v += (0.05f + 0.16f * step(0.6f, -0.8f, nx)) * (dy > -0.2f ? 1 : 0.55f);
                v *= 1 - 0.55f * bump(fb_sqrtf(nx * nx + (dy - 0.10f) * (dy - 0.10f)) * 2.777f, 0, 0.75f, 0.5f);       /* the shadow of the spool's end */
                col[y] = gray(v);
            }
        }
        if (nx > -knob_r && nx < knob_r) {                  /* the end of the spool */
            const float kx = nx / knob_r, v = lacquer(kx, facing(kx), 1.25f) + 0.012f; const int sag = whole(fb_sqrtf(1 - kx * kx) * (float)knob_dip), ky = knob_dip + s.look, end = s.knob + s.dip * 92 / 100 + sag;
            for (y = ky; y < end; y++) col[y] = gray(v * (1 - 0.35f * (float)(y - ky) / (float)(s.knob + s.dip - ky)));
            for (y = ky - sag; y < ky + sag; y++) {
                const float dy = ((float)(y - ky) + 0.5f) / (float)knob_dip, ax = kx * 0.8776f + dy * 0.4794f, ay = dy * 0.8776f - kx * 0.4794f;
                col[y] = gray(ay > -0.17f && ay < 0.17f && ax > -0.74f && ax < 0.74f ? 0.008f : 0.085f + 0.05f * step(0.6f, -0.8f, kx) + (kx * kx + dy * dy > 0.774f ? 0.07f : 0));
            }
        }
        for (y = 0; y < p.h * s.look && y < s.H + 4 * s.look; y++) { const uint32_t v = col[y]; uint32_t *o = sum + y / s.look * 2; o[0] += v & 0xFF00FF; o[1] += v >> 8 & 0xFF00FF; }
        if (x % s.look != s.look - 1) continue;
        for (y = 0; y < p.h; y++) {                         /* a column of the picture is done */
            const uint32_t n = (uint32_t)(s.look * s.look), a = sum[y * 2], b = sum[y * 2 + 1];
            px[y * p.w + x / s.look] = ((b >> 16) + n / 2) / n << 24 | ((a >> 16) + n / 2) / n << 16 | ((b & 0xFFFF) + n / 2) / n << 8 | ((a & 0xFFFF) + n / 2) / n;
        }
        memset(sum, 0, (size_t)p.h * 8);
    }
    return FB_OK;
}

#ifdef FB_WEB
/* For the Film Lab, whose cartridges can be turned: the label rolled out flat, once around, as
 * red, green, blue and 255. It is written three times as large, so that its edges are smooth. */
uint32_t can_label_room(int wide, int tall) { return (uint32_t)(wide * 3 / 2) * (uint32_t)(tall * 3) + 64; }
void can_label(const fb_film *f, uint8_t *px, int wide, int tall, uint8_t *room)
{
    shape s; int x, y, i, k, c; const int front = wide / 2, from = (wide - front) / 2, base = real_ink(f, labels[f->label < FB_LABELS ? f->label : 0].base);
    memset(&s, 0, sizeof s); s.turn = wide * 3 / 4; s.tall = tall * 3;
    roll_out(f, &s, room);
    for (y = 0; y < tall; y++) for (x = 0; x < wide; x++, px += 4) {
        int sum[3] = { 0, 0, 0 };
        for (i = 0; i < 9; i++) {
            const int ink = x < from || x >= from + front ? base : room[MIN((x - from) * 3 + i / 3, 2 * s.turn - 1) * s.tall + y * 3 + i % 3]; const uint8_t *rgb = ink_color(f, ink);
            for (k = 0; k < 3; k++) sum[k] += rgb[k];
        }
        for (c = 0; c < 3; c++) px[c] = (uint8_t)((sum[c] + 4) / 9);
        px[3] = 255;
    }
}
#endif
