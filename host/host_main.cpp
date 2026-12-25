// Host preview harness: runs the exact firmware renderer on the desktop and dumps frames as raw RGB for inspection.
// usage: host out.raw "script"   script: commands separated by ';'
//   run:SECONDS:EVERY | btn:i | hold:i | any meadowCommand (next, world, rain, night, animal goat, do rest, ...) | state
#include "../src/meadow.h"
#include "../src/gfx.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static uint16_t fb[SCR_W * SCR_H];
static FILE* out = nullptr;
static int frameNo = 0;
static void dump() {
  static uint8_t rgb[SCR_W * SCR_H * 3];
  for (int i = 0; i < SCR_W * SCR_H; i++) { uint16_t c = fb[i]; rgb[i*3] = ((c >> 11) & 31) * 255 / 31; rgb[i*3+1] = ((c >> 5) & 63) * 255 / 63; rgb[i*3+2] = (c & 31) * 255 / 31; }
  fwrite(rgb, 1, sizeof rgb, out);
}
int main(int argc, char** argv) {
  out = fopen(argv[1], "wb");
  meadowInit(fb, argc > 3 ? atoi(argv[3]) : 7);
  MeadowInput in; const float dt = 1.0f / 30;
  char* script = strdup(argv[2]);
  for (char* cmd = strtok(script, ";"); cmd; cmd = strtok(nullptr, ";")) {
    if (!strncmp(cmd, "run:", 4)) {
      float secs, every; sscanf(cmd + 4, "%f:%f", &secs, &every);
      int n = (int)(secs / dt), ev = every > 0 ? (int)(every / dt) : 0;
      for (int i = 0; i < n; i++) {
        meadowFrame(dt, in); for (int b = 0; b < 3; b++) in.btnClick[b] = in.btnHold[b] = false;
        if (ev && (i % ev) == ev - 1) { dump(); frameNo++; if (getenv("STATE")) fprintf(stderr, "%3d %s\n", frameNo, meadowDebugState()); }
      }
    }
    else if (!strncmp(cmd, "btn:", 4)) in.btnClick[atoi(cmd + 4)] = true;
    else if (!strncmp(cmd, "hold:", 5)) in.btnHold[atoi(cmd + 5)] = true;
    else if (!strcmp(cmd, "state")) fprintf(stderr, "%s\n", meadowDebugState());
    else meadowCommand(cmd);
  }
  fclose(out); fprintf(stderr, "%d frames\n", frameNo);
}
