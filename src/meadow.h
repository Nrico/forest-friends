// Animal Friends - C++ port of animal_friends.html for a 128x128 screen, in a world much larger than the screen.
// A camera "director" picks little stories: the life of one animal, a bug, a butterfly, a nut or a bush,
// a whole grouping, a crowd, a scan across the land, or the whole world. Portable core (no Arduino deps).
#pragma once
#include <stdint.h>

struct MeadowInput {
  bool btnClick[3] = { false, false, false };
  bool btnHold[3] = { false, false, false };   // fired once when held for ~0.8 s
  float hour = -1;                              // reserved: local time of day (unused, the world keeps its own day)
};

void meadowInit(uint16_t* fb, uint32_t seed);
void meadowSetFramebuffer(uint16_t* fb);         // render the next frame into this buffer (double buffering)
void meadowFrame(float dt, const MeadowInput& in);
void meadowCommand(const char* cmd);             // console: next | world | scan | crowd | gather | animal [kind] | bug | butterfly | nut | bush | site
                                                 //          rain | storm | wind | clear | night | day | fast N
const char* meadowDebugState();
void meadowLedColor(uint8_t* rgb);               // soft colour for the RGB LED (sky / weather)

void meadowAudioState(uint8_t* eightBytes); // v1, weather, land, animal/255, action/255, day0..255, story, portrait
