/* tests: the little of SDL the store and the platform header use */
#ifndef SB_TEST_SDL_H
#define SB_TEST_SDL_H
#include <stdint.h>
typedef uint32_t Uint32;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_KeyboardEvent SDL_KeyboardEvent;
typedef union SDL_Event SDL_Event;
Uint32 SDL_GetTicks(void);
#endif
