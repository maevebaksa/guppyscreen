#define _GNU_SOURCE
#include <SDL2/SDL.h>
#include <dlfcn.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

void SDL_RenderPresent(SDL_Renderer *renderer) {
    static void (*present)(SDL_Renderer *);
    if (!present) present = dlsym(RTLD_NEXT, "SDL_RenderPresent");
    int w, h;
    SDL_GetRendererOutputSize(renderer, &w, &h);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (s && SDL_RenderReadPixels(renderer, NULL, s->format->format, s->pixels, s->pitch) == 0) {
        if (!SDL_SaveBMP(s, "latest.tmp")) rename("latest.tmp", "latest.bmp");
    }
    if (s) SDL_FreeSurface(s);
    present(renderer);
}
int SDL_PollEvent(SDL_Event *e) {
    static int (*poll)(SDL_Event *);
    static int x, y;
    static Uint32 up;
    if (!poll) poll = dlsym(RTLD_NEXT, "SDL_PollEvent");
    if (poll(e)) return 1;
    if (!e) return 0;
    if (up) {
        if ((Sint32)(SDL_GetTicks()-up) < 0) return 0;
        up = 0;
    } else {
        if (access("touch", F_OK)) return 0;
        FILE *f = fopen("touch","r");
        if (!f) return 0;
        int cnt = fscanf(f, "%d%d", &x, &y);
        fclose(f);
        unlink("touch");
        if (cnt != 2) return 0;
        up = SDL_GetTicks() + 100;
    }
    SDL_zero(*e);
    e->type = up ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    e->button.button = SDL_BUTTON_LEFT;
    e->button.state = up ? SDL_PRESSED : SDL_RELEASED;
    e->button.x = x;
    e->button.y = y;
    e->button.windowID = 1;
    return 1;
}
