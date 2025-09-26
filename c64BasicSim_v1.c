/*
 * C64BasicSim_v1.c
 * C64BasicSim v1 - erweitert um STRING-Verkettung, PRINT-Argumente, und umfassende Grafik
 *
 * Copyright (C) 2025 konstizockt
 *
 * Dieses Programm ist freie Software: Sie können es unter den Bedingungen
 * der GNU General Public License, wie von der Free Software Foundation,
 * Version 3 der Lizenz oder (nach Ihrer Wahl) jeder neueren Version,
 * weiterverbreiten und/oder modifizieren.
 *
 * Dieses Programm wird in der Hoffnung verbreitet, dass es nützlich sein wird,
 * jedoch OHNE JEDE GEWÄHRLEISTUNG; sogar ohne die implizite Gewährleistung
 * der MARKTREIFE oder der VERWENDBARKEIT FÜR EINEN BESTIMMTEN ZWECK.
 * Weitere Details finden Sie in der GNU General Public License.
 *
 * Sie sollten eine Kopie der GNU General Public License zusammen mit diesem
 * Programm erhalten haben. Falls nicht, siehe <https://www.gnu.org/licenses/>.
 *
 * Kompilieren:
 *
 *  - Mit SDL2
 *      # installiere SDL2-Entwicklerpaket (z.B. zypper install SDL2-devel)
 *      gcc -std=c99 -O2 -DUSE_SDL -o c64BasicSim c64BasicSim_v*.c -lSDL2 -lm
 *
 * Nutzung:
 *  - BASIC-Eingabe wie gewohnt:
 *      1 PRINT "Hi"
 *      2 GOTO 1
 *      RUN
 *
 *  - Grafikbeispiele:
 *      GRAPHICS ON
 *      CLS
 *      COLOR 15,0
 *      LINE 10,10,310,190
 *      CIRCLE 160,100,50
 *      SHOW
 *
 *  - PEEK/POKE:
 *      POKE 1024,65
 *      PRINT PEEK(1024)
 *
 * Hinweis:
 *  - Dies ist eine lernorientierte Simulation; einige interne Details vom echten C64 sind
 *    stark vereinfacht (z. B. das Original-BASIC-Tokenformat, Formatierungen beim PRINT etc.).
 */

#ifndef USE_SDL
#define USE_SDL
#endif


#define _GNU_SOURCE  // für strcasestr unter Linux
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <unistd.h>

#ifdef USE_SDL
#include <SDL2/SDL.h>
#include <math.h>




static SDL_AudioDeviceID audio_dev = 0;
static SDL_AudioSpec want_spec, have_spec;;

static void play_tone(double freq, double duration, double volume) {
    if (!audio_dev) return;

    int sample_rate = have_spec.freq;
    int samples = (int)(duration * sample_rate);
    int16_t *buf = malloc(sizeof(int16_t) * samples);
    if (!buf) return;

    for (int i = 0; i < samples; i++) {
        buf[i] = (int16_t)(volume * 32767.0 * sin(2.0 * M_PI * freq * i / sample_rate));
    }

    SDL_ClearQueuedAudio(audio_dev);
    SDL_QueueAudio(audio_dev, buf, samples * sizeof(int16_t));
    free(buf);
    // kein Blocking! Tone läuft im Hintergrund
}



static int audio_init() {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        fprintf(stderr,"SDL_Init failed: %s\n", SDL_GetError());
        return 0;

        SDL_zero(want_spec);
        want_spec.freq = 44100;
        want_spec.format = AUDIO_S16SYS;
        want_spec.channels = 1;
        want_spec.samples = 4096;  // größer für flüssigeres Audio
        want_spec.callback = NULL;  // queue-basiert

        audio_dev = SDL_OpenAudioDevice(NULL, 0, &want_spec, &have_spec, 0);
        if (!audio_dev) {
            fprintf(stderr, "SDL_OpenAudioDevice Error: %s\n", SDL_GetError());
            return 0;
        }

        SDL_PauseAudioDevice(audio_dev, 0); // starten
        return 1;
    }


    SDL_zero(want_spec);
    want_spec.freq = 44100;
    want_spec.format = AUDIO_S16SYS;   // <--- S16 statt float
    want_spec.channels = 1;
    want_spec.samples = 1024;
    want_spec.callback = NULL;         // queue-basiert

    audio_dev = SDL_OpenAudioDevice(NULL, 0, &want_spec, &have_spec, 0);
    if (!audio_dev) {
        fprintf(stderr, "SDL_OpenAudioDevice Error: %s\n", SDL_GetError());
        return 0;
    }
    SDL_PauseAudioDevice(audio_dev, 0); // starten
    return 1;
}


#endif



#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#ifdef USE_SDL
#include <SDL2/SDL.h>

static SDL_AudioSpec want_spec, have_spec;
#endif













// Eigene my_strdup-Implementierung
char* my_strdup(const char* s) {
    char* p = malloc(strlen(s) + 1);  // Speicher reservieren
    if (p) strcpy(p, s);              // Inhalt kopieren
    return p;                         // neuen String zurückgeben
}



#ifdef USE_SDL

#endif

/* ---------------- constants ---------------- */
#define MAX_LINES 2000
#define MAX_LINE_LEN 512
#define MAX_VARS 300
#define MEM_SIZE 65536
#define FB_W 320
#define FB_H 200

/* ---------------- variable structure ---------------- */
typedef struct {
    char name[32];      /* Name, z.B. "A" oder "X$" */
    double value;       /* numerischer Wert */
    char str[512];      /* Stringwert */
    int isString;       /* 1 = String */
} Variable;

/* ---------------- globals ---------------- */
static char *Program[MAX_LINES];
static int  ProgramLine[MAX_LINES];
static int  NumLines = 0;


#define MAX_ARRAY 100
typedef struct {
    char name[32];
    double values[MAX_ARRAY];
    int size;
} ArrayVar;
static ArrayVar Arrays[50];
static int ArrayCount = 0;

static ArrayVar* GetArray(const char* name) {
    char n[32]; strncpy(n,name,sizeof(n)-1); n[31]=0;
    for (int i=0;i<ArrayCount;i++) if (strcasecmp(Arrays[i].name,n)==0) return &Arrays[i];
    if (ArrayCount >= 50) { fprintf(stderr,"Array table full\n"); exit(1); }
    strncpy(Arrays[ArrayCount].name,n,sizeof(Arrays[ArrayCount].name)-1);
    Arrays[ArrayCount].size = 0;
    return &Arrays[ArrayCount++];
}



static Variable Vars[MAX_VARS];
static int VarCount = 0;

static unsigned char Memory[MEM_SIZE];

static int currentLine = 0;

/* FOR/NEXT stack */
typedef struct { char varname[32]; double end; double step; int retline; } ForFrame;
static ForFrame ForStack[200];
static int ForTop = 0;

/* GOSUB stack */
static int GosubStack[200];
static int GosubTop = 0;

/* Graphics framebuffer: each pixel = 0..255 palette index; simple 8-bit */
static unsigned char FrameBuffer[FB_W * FB_H];
static int gfx_mode = 0;      /* 0 = off, 1 = on */
static int pen_fg = 15;       /* default foreground color index */
static int pen_bg = 0;        /* background */
static int need_show = 0;     /* flag: need to refresh window */

/* simple CGA-like palette (RGB) mapped to 0..255 grayscale-ish or basic colors */
static unsigned int Palette[256]; /* if SDL: store 0xRRGGBB */

/* ---------------- utilities ---------------- */

/* trim leading/trailing spaces */
static char *trim(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s) - 1;
    while (e >= s && isspace((unsigned char)*e)) { *e = 0; e--; }
    return s;
}

/* case-insensitive startswith */
static int starts_ci(const char *s, const char *pref) {
    while (*pref) {
        if (!*s) return 0;
        if (toupper((unsigned char)*s) != toupper((unsigned char)*pref)) return 0;
        s++; pref++;
    }
    return 1;
}

/* find variable or create */
static Variable *GetVar(const char *name_in) {
    char name[32];
    strncpy(name, name_in, sizeof(name)-1);
    name[sizeof(name)-1]=0;
    char *n = trim(name);
    for (char *p=n; *p; ++p) *p = toupper((unsigned char)*p);
    for (int i=0;i<VarCount;i++) if (strcmp(Vars[i].name, n) == 0) return &Vars[i];
    if (VarCount >= MAX_VARS) { fprintf(stderr,"Var table full\n"); exit(1); }
    strncpy(Vars[VarCount].name, n, sizeof(Vars[VarCount].name)-1);
    Vars[VarCount].value = 0.0;
    Vars[VarCount].str[0] = 0;
    Vars[VarCount].isString = (n[strlen(n)-1] == '$') ? 1 : 0;
    return &Vars[VarCount++];
}

/* find program line index by linenumber */
static int FindLineIndex(int lineno) {
    for (int i=0;i<NumLines;i++) if (ProgramLine[i] == lineno) return i;
    return -1;
}

/* insert or replace program line */
static void InsertLine(int lineno, const char *text_in) {
    char tmp[MAX_LINE_LEN];
    strncpy(tmp, text_in, sizeof(tmp)-1); tmp[sizeof(tmp)-1]=0;
    char *txt = trim(tmp);
    int i;
    for (i=0;i<NumLines;i++) {
        if (ProgramLine[i] == lineno) {
            free(Program[i]);
            Program[i] = my_strdup(txt);
            return;
        }
        if (ProgramLine[i] > lineno) break;
    }
    if (NumLines >= MAX_LINES) { fprintf(stderr,"Program full\n"); return; }
    for (int j = NumLines; j > i; --j) {
        Program[j] = Program[j-1];
        ProgramLine[j] = ProgramLine[j-1];
    }
    Program[i] = my_strdup(txt);
    ProgramLine[i] = lineno;
    NumLines++;
}

/* delete program */
static void DeleteProgram(void) {
    for (int i=0;i<NumLines;i++) free(Program[i]);
    NumLines = 0;
    VarCount = 0; /* optional: reset vars */
}

/* list program */
static void ListProgram(void) {
    for (int i=0;i<NumLines;i++) printf("%d %s\n", ProgramLine[i], Program[i]);
}

/* ---------------- Framebuffer helpers ---------------- */

/* clamp helpers */
static inline int clampi(int a, int lo, int hi) { return (a<lo?lo:(a>hi?hi:a)); }

/* set pixel in framebuffer */
static void fb_set(int x, int y, unsigned char color) {
    if (x < 0 || x >= FB_W || y < 0 || y >= FB_H) return;
    FrameBuffer[y * FB_W + x] = color;
    need_show = 1;
}

/* draw a line (Bresenham) */
static void fb_line(int x0,int y0,int x1,int y1,unsigned char color) {
    int dx = abs(x1-x0), sx = x0<x1 ? 1:-1;
    int dy = -abs(y1-y0), sy = y0<y1 ? 1:-1;
    int err = dx + dy, e2;
    while (1) {
        fb_set(x0,y0,color);
        if (x0==x1 && y0==y1) break;
        e2 = 2*err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* circle midpoint */
static void fb_circle(int cx,int cy,int r,unsigned char color){
    int x = r, y = 0;
    int err = 0;
    while (x >= y) {
        fb_set(cx + x, cy + y, color);
        fb_set(cx + y, cy + x, color);
        fb_set(cx - y, cy + x, color);
        fb_set(cx - x, cy + y, color);
        fb_set(cx - x, cy - y, color);
        fb_set(cx - y, cy - x, color);
        fb_set(cx + y, cy - x, color);
        fb_set(cx + x, cy - y, color);
        y += 1;
        if (err <= 0) { err += 2*y + 1; }
        if (err > 0) { x -= 1; err -= 2*x + 1; }
    }
}

/* rectangle fill/outline (outline) */
static void fb_rect(int x0,int y0,int x1,int y1,unsigned char color){
    fb_line(x0,y0,x1,y0,color);
    fb_line(x1,y0,x1,y1,color);
    fb_line(x1,y1,x0,y1,color);
    fb_line(x0,y1,x0,y0,color);
}

/* clear framebuffer */
static void fb_clear(unsigned char color) {
    for (int i=0;i<FB_W*FB_H;i++) FrameBuffer[i] = color;
    need_show = 1;
}

/* ---------------- SDL window (optional) ---------------- */
#ifdef USE_SDL
static SDL_Window *sdl_window = NULL;
static SDL_Renderer *sdl_renderer = NULL;
static SDL_Texture *sdl_texture = NULL;

/* initialize SDL window */
static int sdl_init(void) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr,"SDL_Init failed: %s\n", SDL_GetError());
        return 0;
    }
    sdl_window = SDL_CreateWindow("C64BasicSim - framebuffer",
                                  SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  FB_W*2, FB_H*2, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!sdl_window) { fprintf(stderr,"SDL_CreateWindow failed: %s\n", SDL_GetError()); return 0; }
    sdl_renderer = SDL_CreateRenderer(sdl_window, -1, SDL_RENDERER_ACCELERATED);
    if (!sdl_renderer) { fprintf(stderr,"SDL_CreateRenderer failed: %s\n", SDL_GetError()); return 0; }
    sdl_texture = SDL_CreateTexture(sdl_renderer, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, FB_W, FB_H);
    if (!sdl_texture) { fprintf(stderr,"SDL_CreateTexture failed: %s\n", SDL_GetError()); return 0; }
    return 1;
}

/* convert 8-bit framebuffer values via Palette[] to RGB pixels and update SDL texture */
static void sdl_show(void) {
    if (!sdl_texture) return;
    unsigned int pixels[FB_W * FB_H];
    for (int i=0;i<FB_W*FB_H;i++) {
        unsigned int rgb = Palette[FrameBuffer[i]];
        pixels[i] = rgb; /* 0xRRGGBB */
    }
    SDL_UpdateTexture(sdl_texture, NULL, pixels, FB_W * sizeof(unsigned int));
    SDL_RenderClear(sdl_renderer);
    SDL_RenderCopy(sdl_renderer, sdl_texture, NULL, NULL);
    SDL_RenderPresent(sdl_renderer);
    need_show = 0;
}
#endif

/* fallback ASCII SHOW: prints a small scaled preview into terminal */
static void ascii_show(void) {
    /* scale down to 80x25 chars */
    const int W = 80, H = 25;
    int sx = FB_W / W, sy = FB_H / H;
    for (int y=0;y<H;y++) {
        for (int x=0;x<W;x++) {
            int px = 0;
            int count = 0;
            for (int yy=0; yy<sy; yy++) for (int xx=0; xx<sx; xx++) {
                int fx = x*sx + xx, fy = y*sy + yy;
                if (fx < FB_W && fy < FB_H) { px += FrameBuffer[fy*FB_W + fx]; count++; }
            }
            int avg = (count>0)?(px/count):0;
            /* choose char by brightness */
            char ch = " .,:;ox%#@"[ (avg * 9) / 255 ];
            putchar(ch);
        }
        putchar('\n');
    }
    need_show = 0;
}

/* initialize small palette (simple 16 color-ish) */
static void init_palette(void) {
    Palette[0] = 0x000000; // schwarz
    Palette[1] = 0xFF0000; // rot
    Palette[2] = 0x00FF00; // grün
    Palette[3] = 0x0000FF; // blau
    Palette[4] = 0xFFFF00; // gelb
    Palette[5] = 0xFF00FF; // magenta
    Palette[6] = 0x00FFFF; // cyan
    Palette[7] = 0xFFFFFF; // weiß
    // restliche Indizes auf Grau
    for (int i=8;i<256;i++) Palette[i] = 0xAAAAAA;
}

/* ---------------- Expression parsing (numbers) ----------------
 *   - supports PEEK(expr)
 *   - functions RND(), ABS(), INT(), SQR(), SIN/COS/TAN, LOG, EXP, SGN
 *   - variables (names like A, SCORE, X$ handled in string context)
 *   - basic operators + - * / ^ and parentheses
 *   Implementation: recursive descent, works on char**, returns double.
 */

static char *skip_space(char *s) { while (*s && isspace((unsigned char)*s)) s++; return s; }

static double parse_exp(char **ps);

static double parse_factor(char **ps) {
    char *s = skip_space(*ps);
    if (*s == '+') { s++; *ps = s; return parse_factor(ps); }
    if (*s == '-') { s++; *ps = s; return -parse_factor(ps); }
    if (*s == '(') {
        s++; *ps = s;
        double v = parse_exp(ps);
        s = *ps;
        if (*s == ')') s++;
        *ps = s;
        return v;
    }
    /* function or variable or number */
    if (isalpha((unsigned char)*s)) {
        char name[64]; int ni=0;
        while (*s && (isalnum((unsigned char)*s) || *s=='_' || *s=='$')) {
            if (ni < (int)sizeof(name)-1) name[ni++] = toupper((unsigned char)*s);
            s++;
        }
        name[ni]=0;
        s = skip_space(s);
        if (*s == '(') { /* function call */
            s++; *ps = s;
            /* read argument expression text until matching ) by recursion */
            double arg = parse_exp(ps);
            s = *ps;
            if (*s == ')') s++;
            *ps = s;
            /* handle functions */
            if (strcmp(name,"RND")==0) return ((double)rand())/RAND_MAX;
            if (strcmp(name,"ABS")==0) return fabs(arg);
            if (strcmp(name,"INT")==0) return floor(arg);
            if (strcmp(name,"SQR")==0) return sqrt(arg);
            if (strcmp(name,"SIN")==0) return sin(arg);
            if (strcmp(name,"COS")==0) return cos(arg);
            if (strcmp(name,"TAN")==0) return tan(arg);
            if (strcmp(name,"LOG")==0) return log(arg);
            if (strcmp(name,"EXP")==0) return exp(arg);
            if (strcmp(name,"SGN")==0) return (arg>0) - (arg<0);
            if (strcmp(name,"PEEK")==0) { int addr = (int)arg; if (addr>=0 && addr < MEM_SIZE) return Memory[addr]; else return 0; }
            return 0.0;
        } else {
            /* variable: if ends with $ -> not numeric (return 0). else return numeric value */
            if (name[strlen(name)-1] == '$') { *ps = s; return 0.0; }
            Variable *v = GetVar(name);
            *ps = s;
            return v->value;
        }
    }
    /* number */
    char *endptr = NULL;
    double val = strtod(s, &endptr);
    *ps = endptr;
    return val;
}

static double parse_power(char **ps) {
    double left = parse_factor(ps);
    char *s = skip_space(*ps);
    if (*s == '^') { s++; *ps = s; double right = parse_power(ps); return pow(left, right); }
    return left;
}

static double parse_term(char **ps) {
    double v = parse_power(ps);
    while (1) {
        char *s = skip_space(*ps);
        if (*s == '*') { s++; *ps = s; v *= parse_power(ps); }
        else if (*s == '/') { s++; *ps = s; v /= parse_power(ps); }
        else break;
    }
    return v;
}

static double parse_exp(char **ps) {
    double v = parse_term(ps);
    while (1) {
        char *s = skip_space(*ps);
        if (*s == '+') { s++; *ps = s; v += parse_term(ps); }
        else if (*s == '-') { s++; *ps = s; v -= parse_term(ps); }
        else break;
    }
    return v;
}

static double EvalExpr(char *expr) {
    if (!expr) return 0;
    char tmp[MAX_LINE_LEN];
    strncpy(tmp, expr, sizeof(tmp)-1); tmp[sizeof(tmp)-1]=0;
    char *p = tmp;
    double r = parse_exp(&p);
    return r;
}

/* ---------------- String evaluation + concatenation ----------------
 *   - supports string literals in quotes: "hello"
 *   - string variables A$, NAME$
 *   - string functions STR$, CHR$, LEFT$, RIGHT$, MID$, LEN$, VAL() etc (some implemented)
 *   - concatenation with + operator: "A"+"B" or A$ + "B" or STR$(number) + A$
 */

static char *EvalString(char *expr_in) {
    static char out[2048];
    out[0] = 0;
    if (!expr_in) return out;

    char expr[MAX_LINE_LEN];
    strncpy(expr, expr_in, sizeof(expr)-1);
    expr[sizeof(expr)-1] = 0;
    char *p = trim(expr);

    /* ---------------- Split by top-level + (ignoring + inside strings) ---------------- */
    char *parts[64];
    int pc = 0;
    char *s = p;
    char *cur = s;
    int depth = 0;
    int in_str = 0;
    for (; *s; ++s) {
        if (*s == '"') in_str = !in_str;
        else if (!in_str) {
            if (*s == '(') depth++;
            else if (*s == ')') depth--;
            else if (*s == '+' && depth == 0) {
                *s = 0;
                parts[pc++] = trim(cur);
                cur = s + 1;
            }
        }
    }
    if (cur && *cur) parts[pc++] = trim(cur);
    if (pc == 0) parts[pc++] = p;

    out[0] = 0;
    for (int i = 0; i < pc; i++) {
        char *part = parts[i];
        if (!part || !*part) continue;

        /* ---------------- String literal ---------------- */
        if (part[0] == '"') {
            char *start = part + 1;
            char *end = strchr(start, '"');
            if (!end) end = start + strlen(start);
            size_t len = end - start;
            char tmp[1024];
            strncpy(tmp, start, len);
            tmp[len] = 0;
            strncat(out, tmp, sizeof(out)-strlen(out)-1);
            continue;
        }

        /* ---------------- Functions like STR$, CHR$, LEFT$, ... ---------------- */
        char fname[32];
        char inside[256];
        if (sscanf(part, "%31[A-Za-z$] ( %255[^\n] )", fname, inside) >= 1) {
            char *in = strchr(part, '(');
            if (in) {
                in++;
                char *end = strrchr(part, ')');
                if (end) *end = 0;
                char argbuf[256];
                strncpy(argbuf, in, sizeof(argbuf)-1);
                argbuf[sizeof(argbuf)-1] = 0;
                char *ars = trim(argbuf);

                if (strcasecmp(fname,"STR$") == 0) {
                    char tmp2[128];
                    snprintf(tmp2,sizeof(tmp2),"%g", EvalExpr(ars));
                    strncat(out, tmp2, sizeof(out)-strlen(out)-1);
                    continue;
                } else if (strcasecmp(fname,"CHR$") == 0) {
                    int c = (int)EvalExpr(ars);
                    char tmp2[2] = { (char)c, 0 };
                    strncat(out, tmp2, sizeof(out)-strlen(out)-1);
                    continue;
                } else if (strcasecmp(fname,"LEFT$")==0) {
                    char sarg[256]; int n=0;
                    if (sscanf(ars, "\"%[^\"]\",%d", sarg, &n) == 2) {
                        if (n > (int)strlen(sarg)) n = (int)strlen(sarg);
                        char tmp2[256]; strncpy(tmp2, sarg, n); tmp2[n]=0;
                        strncat(out, tmp2, sizeof(out)-strlen(out)-1);
                        continue;
                    }
                } else if (strcasecmp(fname,"RIGHT$")==0) {
                    char sarg[256]; int n=0;
                    if (sscanf(ars, "\"%[^\"]\",%d", sarg, &n) == 2) {
                        int len = (int)strlen(sarg); if (n>len) n=len;
                        char tmp2[256]; strncpy(tmp2, sarg+len-n, n); tmp2[n]=0;
                        strncat(out, tmp2, sizeof(out)-strlen(out)-1);
                        continue;
                    }
                } else if (strcasecmp(fname,"MID$")==0) {
                    char sarg[256]; int a=0,b=0;
                    if (sscanf(ars, "\"%[^\"]\",%d,%d", sarg, &a, &b) == 3) {
                        int len = (int)strlen(sarg);
                        if (a<1) a=1; if (a>len) a=len;
                        if (a-1 + b > len) b = len - (a-1);
                        if (b<0) b=0;
                        char tmp2[256]; strncpy(tmp2, sarg + (a-1), b); tmp2[b]=0;
                        strncat(out, tmp2, sizeof(out)-strlen(out)-1);
                        continue;
                    }
                } else if (strcasecmp(fname,"VAL")==0) {
                    char sarg[256];
                    if (sscanf(ars, "\"%[^\"]\"", sarg) == 1) {
                        char tmp2[64]; snprintf(tmp2,sizeof(tmp2),"%g", atof(sarg));
                        strncat(out, tmp2, sizeof(out)-strlen(out)-1);
                        continue;
                    } else {
                        double v = EvalExpr(ars);
                        char tmp2[64]; snprintf(tmp2,sizeof(tmp2),"%g", v);
                        strncat(out, tmp2, sizeof(out)-strlen(out)-1);
                        continue;
                    }
                }
                /* fallback: numeric Eval */
                double val = EvalExpr(ars);
                char tmp2[128]; snprintf(tmp2,sizeof(tmp2),"%g", val);
                strncat(out, tmp2, sizeof(out)-strlen(out)-1);
                continue;
            }
        }

        /* ---------------- String variable (ends with $) ---------------- */
        char namebuf[64];
        strncpy(namebuf, part, sizeof(namebuf)-1);
        namebuf[sizeof(namebuf)-1] = 0;
        char *nb = trim(namebuf);
        for (char *t = nb; *t; ++t) *t = toupper((unsigned char)*t);
        if (nb[strlen(nb)-1] == '$') {
            Variable *v = GetVar(nb);
            strncat(out, v->str, sizeof(out)-strlen(out)-1);
            continue;
        }

        /* ---------------- fallback: numeric expression ---------------- */
        double dv = EvalExpr(part);
        char tmp2[128]; snprintf(tmp2,sizeof(tmp2),"%g", dv);
        strncat(out, tmp2, sizeof(out)-strlen(out)-1);
    }

    return out;
}


/* ---------------- ExecuteLine: main interpreter ---------------- */



static void ExecuteLine(const char *line_in) {
    if (!line_in) return;
    char buf[MAX_LINE_LEN];
    strncpy(buf, line_in, sizeof(buf)-1); buf[sizeof(buf)-1]=0;
    char *line = trim(buf);
    if (!*line) return;

    /* REM */
    if (starts_ci(line, "REM")) return;

    // PRINT-Befehl (C64-kompatibel)
    if (starts_ci(line, "PRINT ")) {
        char *p = trim(line + 6);  // Nach "PRINT "
        if (!*p) { putchar('\n'); return; }

        int inquote = 0;
        int tpos = 0;
        char token[MAX_LINE_LEN];
        int last_sep_is_semicolon = 0;

        for (char *c = p; ; ++c) {
            if (*c == '"') {
                inquote = !inquote;
                token[tpos++] = *c;
                continue;
            }

            if (!inquote && (*c == ',' || *c == ';' || *c == 0)) {
                token[tpos] = 0;
                char *tok = trim(token);
                if (tok && *tok) {
                    int isStr = 0;
                    if (tok[0] == '"') isStr = 1;
                    for (char *q = tok; *q; ++q) if (*q == '$') { isStr = 1; break; }

                    if (isStr) {
                        char *s = EvalString(tok);
                        fputs(s, stdout);
                    } else {
                        double dv = EvalExpr(tok);
                        char tmp[128];
                        snprintf(tmp, sizeof(tmp), "%g", dv);
                        fputs(tmp, stdout);
                    }
                }

                tpos = 0;
                last_sep_is_semicolon = (*c == ';');

                if (*c == ',') {
                    // Comma: 14-char tab stop
                    int len = (int)strlen(token);
                    int pad = 14 - (len % 14);
                    if (pad == 0) pad = 14;
                    for (int k = 0; k < pad; k++) putchar(' ');
                }

                if (*c == 0) break;
                continue;
            }

            if (tpos < MAX_LINE_LEN - 1) token[tpos++] = *c;
        }

        if (!last_sep_is_semicolon) putchar('\n');
        return;
    }

    // PRINTC existiert nicht mehr!








    /* LET var = expr  (supports string vars) */
    if (starts_ci(line, "LET")) {
        char *p = trim(line + 3);
        char varname[64], rhs[512];
        if (sscanf(p, "%63s = %511[^\n]", varname, rhs) >= 1) {
            for (char *t = varname; *t; ++t) *t = toupper((unsigned char)*t);
            Variable *v = GetVar(varname);
            if (v->isString) {
                char *res = EvalString(rhs);
                strncpy(v->str, res, sizeof(v->str)-1);
            } else {
                v->value = EvalExpr(rhs);
            }
        }
        return;
    }

    /* ---------------- WHILE / ENDWHILE ----------------
     *   WHILE <Bedingung>
     *   ...
     *   ENDWHILE
     *   Implementierung mit einfachem Stack */
    /* ---------------- WHILE / ENDWHILE ---------------- */
    static int WhileStack[100];
    static int WhileTop = 0;

    if (starts_ci(line,"WHILE")) {
        char condbuf[256];
        strncpy(condbuf,line+5,sizeof(condbuf)-1); condbuf[sizeof(condbuf)-1]=0;
        double cond = EvalExpr(trim(condbuf));
        if (cond != 0.0) {
            if (WhileTop >= 100) { fprintf(stderr,"WHILE stack overflow\n"); return; }
            WhileStack[WhileTop++] = currentLine;
        } else {
            // Springe zum nächsten ENDWHILE auf gleicher Ebene
            int lvl = 1;
            int idx = currentLine;
            while (++idx < NumLines && lvl > 0) {
                char *l = Program[idx];
                if (starts_ci(l,"WHILE")) lvl++;
                if (starts_ci(l,"ENDWHILE")) lvl--;
            }
            currentLine = idx; // Zeile nach ENDWHILE
        }
        return;
    }

    if (starts_ci(line,"ENDWHILE")) {
        if (WhileTop > 0) {
            currentLine = WhileStack[WhileTop-1]; // springe zurück zur WHILE-Zeile
            // Bedingung erneut prüfen
            char condbuf[256];
            strncpy(condbuf, Program[currentLine]+5, sizeof(condbuf)-1); condbuf[sizeof(condbuf)-1]=0;
            if (EvalExpr(trim(condbuf)) == 0.0) WhileTop--; // Bedingung falsch -> raus aus Stack
        } else {
            fprintf(stderr,"ENDWHILE ohne WHILE\n");
        }
        return;
    }



    /* INPUT var */
    if (starts_ci(line, "INPUT")) {
        char varname[64]; char input[1024];
        if (sscanf(line + 5, "%63s", varname) >= 1) {
            for (char *t = varname; *t; ++t) *t = toupper((unsigned char)*t);
            Variable *v = GetVar(varname);
            printf("? ");
            if (!fgets(input, sizeof(input), stdin)) input[0] = 0;
            input[strcspn(input, "\n")] = 0;
            if (v->isString) strncpy(v->str, input, sizeof(v->str)-1);
            else v->value = atof(input);
        }
        return;
    }

    /* INPUT$ var$ */
    if (starts_ci(line, "INPUT$")) {
        char varname[64]; char input[1024];
        if (sscanf(line + 6, "%63s", varname) >= 1) {
            for (char *t = varname; *t; ++t) *t = toupper((unsigned char)*t);
            Variable *v = GetVar(varname);
            printf("? ");
            if (!fgets(input, sizeof(input), stdin)) input[0] = 0;
            input[strcspn(input, "\n")] = 0;
            if (v->isString) strncpy(v->str, input, sizeof(v->str)-1);
        }
        return;
    }


    /* CLEAR */
    if (strcasecmp(line, "CLEAR") == 0) {
        memset(Memory, 0, sizeof(Memory));
        VarCount = 0;
        ArrayCount = 0;
        ForTop = 0;
        GosubTop = 0;
        fb_clear(pen_bg);
        return;
    }






    // SOUND freq,duration[,volume]
    if (starts_ci(line,"SOUND")) {
        double freq=0, dur=0, vol=0.5;
        if (sscanf(line+5,"%lf,%lf,%lf",&freq,&dur,&vol)>=2) {
            play_tone(freq,dur,vol);
        } else {
            fprintf(stderr,"Syntax: SOUND freq,duration[,volume]\n");
        }
        return;
    }
















    /* IF ... THEN <code> */
    if (starts_ci(line, "IF")) {
        /* find THEN case-insensitive */
        char *thenpos = NULL;
        for (char *q = line+2; *q; ++q) {
            if ((q[0]=='T'||q[0]=='t')&&(q[1]=='H'||q[1]=='h')&&(q[2]=='E'||q[2]=='e')&&(q[3]=='N'||q[3]=='n')) { thenpos=q; break; }
        }
        if (thenpos) {
            char condbuf[512], restbuf[512];
            int condlen = (int)(thenpos - (line + 2));
            if (condlen > 0 && condlen < (int)sizeof(condbuf)) {
                strncpy(condbuf, line+2, condlen); condbuf[condlen]=0;
                strcpy(restbuf, thenpos+4);
                if (EvalExpr(trim(condbuf)) != 0.0) ExecuteLine(trim(restbuf));
            }
        }
        return;
    }

    /* GOTO lineno */
    if (starts_ci(line, "GOTO")) {
        int lino = atoi(line+4);
        int idx = FindLineIndex(lino);
        if (idx >= 0) currentLine = idx;
        else fprintf(stderr,"GOTO: Zeile %d nicht gefunden\n", lino);
        return;
    }

    /* GOSUB lineno */
    if (starts_ci(line, "GOSUB")) {
        int lino = atoi(line+5);
        int idx = FindLineIndex(lino);
        if (idx >= 0) { GosubStack[GosubTop++] = currentLine; currentLine = idx; }
        else fprintf(stderr,"GOSUB: Zeile %d nicht gefunden\n", lino);
        return;
    }

    /* RETURN */
    if (strcasecmp(line, "RETURN") == 0) {
        if (GosubTop > 0) { currentLine = GosubStack[--GosubTop]; } else fprintf(stderr,"RETURN ohne GOSUB\n");
        return;
    }

    /* FOR var = start TO end [STEP s] */
    if (starts_ci(line, "FOR")) {
        char var[64]; double s=0,e=0,st=1;
        char *p = line + 3;
        char *steppos = strcasestr(p, "STEP");
        if (steppos) {
            *steppos = 0; steppos += 4; st = EvalExpr(steppos);
        }
        if (sscanf(p, " %63[^=] = %lf TO %lf", var, &s, &e) >= 3) {
            char *vn = trim(var);
            for (char *t=vn; *t; ++t) *t = toupper((unsigned char)*t);
            Variable *v = GetVar(vn);
            v->value = s;
            ForStack[ForTop].end = e;
            ForStack[ForTop].step = st;
            strncpy(ForStack[ForTop].varname, vn, sizeof(ForStack[ForTop].varname)-1);
            ForStack[ForTop].retline = currentLine;
            ForTop++;
        } else {
            fprintf(stderr,"FOR: Syntax error\n");
        }
        return;
    }

    /* DIM A(n) */
    if (starts_ci(line, "DIM")) {
        char name[32]; int n=0;
        if (sscanf(line+3, " %31[^ (](%d)", name, &n) >= 2) {
            ArrayVar *a = GetArray(name);
            if (n > MAX_ARRAY) n = MAX_ARRAY;
            a->size = n;
            for (int i=0;i<n;i++) a->values[i]=0;
        }
        return;
    }



    /* NEXT var */
    if (starts_ci(line, "NEXT")) {
        char var[64];
        if (sscanf(line+4, "%63s", var) >= 1) {
            for (char *t=var; *t; ++t) *t = toupper((unsigned char)*t);
            if (ForTop <= 0) { fprintf(stderr,"NEXT ohne FOR\n"); return; }
            ForFrame *f = &ForStack[ForTop-1];
            Variable *v = GetVar(f->varname);
            v->value += f->step;
            if ((f->step > 0 && v->value <= f->end) || (f->step < 0 && v->value >= f->end)) {
                currentLine = f->retline; // springe zurück zur FOR-Zeile
            } else { ForTop--; } // Loop beendet
        }
        return;
    }


    /* eigenständige Funktionsaufrufe wie SIN x, COS x, TAN x, ABS x, INT x, SQR x, LOG x, EXP x, SGN x */
    {
        char cmd[8]; double arg = 0;
        if (sscanf(line, "%7s %lf", cmd, &arg) == 2) {
            double res = 0;
            if (strcasecmp(cmd,"SIN")==0) res = sin(arg);
            else if (strcasecmp(cmd,"COS")==0) res = cos(arg);
            else if (strcasecmp(cmd,"TAN")==0) res = tan(arg);
            else if (strcasecmp(cmd,"ABS")==0) res = fabs(arg);
            else if (strcasecmp(cmd,"INT")==0) res = floor(arg);
            else if (strcasecmp(cmd,"SQR")==0) res = sqrt(arg);
            else if (strcasecmp(cmd,"LOG")==0) res = log(arg);
            else if (strcasecmp(cmd,"EXP")==0) res = exp(arg);
            else if (strcasecmp(cmd,"SGN")==0) res = (arg>0) - (arg<0);
            else res = NAN; // unbekannter Befehl
            if (!isnan(res)) { printf("%g\n", res); return; }
        }
    }

    /* DEF FN func */
    if (starts_ci(line, "DEF")) {
        printf("DEF FN nicht implementiert.\n");
        return;
    }

    /* PIXELINV x,y */
    if (starts_ci(line,"PIXELINV")) {
        int x,y;
        if (sscanf(line+8,"%d,%d",&x,&y)>=2 && gfx_mode) {
            if (x>=0 && x<FB_W && y>=0 && y<FB_H) {
                FrameBuffer[y*FB_W+x] = 255 - FrameBuffer[y*FB_W+x];
                need_show=1;
            }
        }
        return;
    }

    /* WAIT ms */
    if (starts_ci(line,"WAIT")) {
        int ms = atoi(line+4);
        if (ms>0) usleep((useconds_t)ms*1000);
        return;
    }



    /* FILLRECT x0,y0,x1,y1,color */
    if (starts_ci(line,"FILLRECT")) {
        int x0,y0,x1,y1,col;
        if (sscanf(line+8,"%d,%d,%d,%d,%d",&x0,&y0,&x1,&y1,&col)>=5) {
            if (gfx_mode) {
                for (int y=y0;y<=y1;y++)
                    for (int x=x0;x<=x1;x++)
                        fb_set(x,y,(unsigned char)clampi(col,0,255));
            }
        }
        return;
    }










    // WAIT ms  -> pausiert Programm für ms Millisekunden
    if (starts_ci(line, "WAIT")) {
        int ms = 0;
        if (sscanf(line + 4, "%d", &ms) == 1) {
            if (ms > 0) SDL_Delay(ms);
        } else {
            fprintf(stderr, "Syntax: WAIT <ms>\n");
        }
        return;
    }








    /* STOP / END */
    /* STOP / END */
    if (strcasecmp(line, "STOP") == 0 || strcasecmp(line, "END") == 0) {
        #ifdef USE_SDL
        if (sdl_window) {
            SDL_DestroyTexture(sdl_texture);
            SDL_DestroyRenderer(sdl_renderer);
            SDL_DestroyWindow(sdl_window);
            SDL_Quit();
        }
        #endif
        exit(0);
    }



    /* POKE addr, val  -> store byte modulo 256 */
    if (starts_ci(line, "POKE")) {
        int a,v; if (sscanf(line+4, "%d , %d", &a, &v) >= 2) {
            if (a>=0 && a < MEM_SIZE) Memory[a] = (unsigned char)(v & 0xFF);
        }
        return;
    }

    /* PRINT PEEK(n) handled by EvalExpr/parse functions; also implement PRINT PEEK n */
    if (starts_ci(line, "PEEK")) {
        /* PEEK used as standalone? Print its value */
        int a = atoi(line+4);
        if (a>=0 && a < MEM_SIZE) printf("%d\n", Memory[a]);
        else printf("0\n");
        return;
    }

    /* GRAPHICS mode ON/OFF */
    if (starts_ci(line, "GRAPHICS")) {
        char arg[32];
        if (sscanf(line+8, "%31s", arg) >= 1) {
            if (strcasecmp(arg, "ON") == 0) { gfx_mode = 1; fb_clear(pen_bg); }
            else gfx_mode = 0;
        }
        return;
    }

    /* CLS */
    if (strcasecmp(line, "CLS") == 0) { fb_clear(pen_bg); return; }

    /* COLOR fg,bg */
    if (starts_ci(line, "COLOR")) {
        int fg,bg; if (sscanf(line+5, "%d , %d", &fg, &bg) >= 2) {
            pen_fg = clampi(fg, 0, 255); pen_bg = clampi(bg, 0, 255);
        }
        return;
    }



    /* PLOT x,y */
    if (starts_ci(line, "PLOT")) {
        int x,y; if (sscanf(line+4, "%d , %d", &x, &y) >= 2) {
            if (gfx_mode) fb_set(x,y,(unsigned char)pen_fg);
        }
        return;
    }

    /* LINE x1,y1,x2,y2 */
    if (starts_ci(line, "LINE")) {
        int x1,y1,x2,y2;
        if (sscanf(line+4, "%d , %d , %d , %d", &x1, &y1, &x2, &y2) >= 4) {
            if (gfx_mode) fb_line(x1,y1,x2,y2,(unsigned char)pen_fg);
        }
        return;
    }

    /* CIRCLE x,y,r */
    if (starts_ci(line, "CIRCLE")) {
        int x,y,r; if (sscanf(line+6, "%d , %d , %d", &x, &y, &r) >= 3) {
            if (gfx_mode) fb_circle(x,y,r,(unsigned char)pen_fg);
        }
        return;
    }

    /* RECT x1,y1,x2,y2 */
    if (starts_ci(line, "RECT")) {
        int x1,y1,x2,y2; if (sscanf(line+4, "%d , %d , %d , %d", &x1,&y1,&x2,&y2) >=4) {
            if (gfx_mode) fb_rect(x1,y1,x2,y2,(unsigned char)pen_fg);
        }
        return;
    }

    /* SHOW -> display framebuffer (SDL or ASCII fallback) */
    if (strcasecmp(line, "SHOW") == 0) {
        #ifdef USE_SDL
        if (sdl_window) sdl_show();
        else ascii_show();
        #else
        ascii_show();
        #endif
        return;
    }


    /* LOAD filename */
    if (starts_ci(line, "LOAD")) {
        char fname[256];
        if (sscanf(line+4, "%255s", fname) >= 1) {
            FILE *f = fopen(fname, "r");
            if (!f) { printf("Fehler: Datei %s nicht gefunden\n", fname); return; }
            DeleteProgram();
            char ln[MAX_LINE_LEN];
            while (fgets(ln, sizeof(ln), f)) {
                ln[strcspn(ln,"\r\n")] = 0;
                if (!ln[0]) continue;
                char *sp = strchr(ln,' ');
                if (sp) { *sp = 0; int lnum = atoi(ln); InsertLine(lnum, trim(sp+1)); }
                else InsertLine(atoi(ln), "");
            }
            fclose(f);
            printf("Programm geladen: %s\n", fname);
        }
        return;
    }

    /* SAVE filename */
    if (starts_ci(line, "SAVE")) {
        char fname[256];
        if (sscanf(line+4, "%255s", fname) >= 1) {
            FILE *f = fopen(fname, "w");
            if (!f) { printf("Fehler: kann nicht schreiben %s\n", fname); return; }
            for (int i=0;i<NumLines;i++) fprintf(f, "%d %s\n", ProgramLine[i], Program[i]);
            fclose(f);
            printf("Programm gespeichert: %s\n", fname);
        }
        return;
    }

    /* LIST / NEW / RUN handled earlier */
    if (strcasecmp(line, "LIST") == 0) { ListProgram(); return; }
    if (strcasecmp(line, "NEW") == 0) { DeleteProgram(); printf("READY.\n"); return; }
    if (strcasecmp(line, "RUN") == 0) {
        currentLine = 0;
        while (currentLine < NumLines) {
            int before = currentLine;
            ExecuteLine(Program[currentLine]);
            if (currentLine == before) currentLine++;
            /* process SDL events if needed */
            #ifdef USE_SDL
            if (sdl_window && need_show) sdl_show();
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_QUIT) exit(0);
            }
            #endif
        }
        return;
    }

    fprintf(stderr, "Unbekannter Befehl: %s\n", line);
}



/* ---------------- main ---------------- */
int main(int argc, char **argv) {
    srand((unsigned)time(NULL));
    init_palette();
    #ifdef USE_SDL
    if (!sdl_init()) { fprintf(stderr,"SDL init failed, continuing with ASCII fallback\n"); }
    audio_init();  // initialize audio

    #endif
    fb_clear((unsigned char)pen_bg);

    printf("\n");
    printf(" *** C64BasicSim v1 von konstizockt (c) 2025 ***\n\n");
    printf("  38911 BASIC BYTES FREE\n\n");
    printf("READY.\n\n");

    printf("Nutzung:\n");
    printf(" - BASIC-Eingabe wie gewohnt:\n");
    printf("     1 PRINT \"Hi\"\n");
    printf("     2 GOTO 1\n");
    printf("     RUN\n\n");

    printf(" - Grafikbeispiele:\n");
    printf("     GRAPHICS ON\n");
    printf("     CLS\n");
    printf("     COLOR 15,0\n");
    printf("     LINE 10,10,310,190\n");
    printf("     CIRCLE 160,100,50\n");
    printf("     SHOW\n\n");

    printf(" - PEEK/POKE:\n");
    printf("     POKE 1024,65\n");
    printf("     PRINT PEEK(1024)\n\n");

    printf(" Mit SAVE und LOAD können Programme gespeichert und geladen werden. \n\n");


    printf("Hinweis:\n");
    printf(" - Dies ist eine lernorientierte Simulation; einige interne Details\n");
    printf("   vom echten C64 sind vereinfacht (z. B. BASIC-Tokenformat,\n");
    printf("   PRINT-Formatierungen etc.).\n\n");





    char linebuf[1024];
    while (1) {
        printf("] ");
        if (!fgets(linebuf, sizeof(linebuf), stdin)) break;
        linebuf[strcspn(linebuf, "\n")] = 0;
        char *ln = trim(linebuf);
        if (!*ln) continue;
        if (isdigit((unsigned char)*ln)) {
            char *sp = strchr(ln,' ');
            if (sp) { *sp = 0; int lnum = atoi(ln); InsertLine(lnum, trim(sp+1)); }
            else InsertLine(atoi(ln), "");
        } else {
            ExecuteLine(ln);
        }
    }

    #ifdef USE_SDL
    if (sdl_window) {
        SDL_DestroyTexture(sdl_texture);
        SDL_DestroyRenderer(sdl_renderer);
        SDL_DestroyWindow(sdl_window);
        SDL_Quit();
    }
    #endif
    return 0;
}
