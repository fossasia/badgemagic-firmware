/* Runs the badge's effects engine (fw/src/fx.c) on a PC: fxsim SCENE.bin FPS SECONDS > frames.raw
 * (one byte per LED, 44 x 11 per picture). Used by tools/fxscene.py --preview. */
#include <stdio.h>
#include <stdlib.h>
#include "fx.h"

int main(int argc, char **argv)
{
	static uint8_t scene[65536], out[FX_W * FX_H];
	if (argc < 4)
		return 2;
	FILE *f = fopen(argv[1], "rb");
	if (!f)
		return 2;
	size_t len = fread(scene, 1, sizeof(scene), f);
	fclose(f);
	if (fx_init(scene, len)) {
		fprintf(stderr, "the engine refuses this scene\n");
		return 1;
	}
	int fps = atoi(argv[2]);
	double want = atof(argv[3]) * fps;
	if (fps < 1)
		return 2;
	int n = (int)want;
	if (n < want) // a stretch shorter than one picture still gets one
		n++;
	for (int i = 0; i < n; i++) {
		fx_frame(1000 + i * 1000 / fps, out);
		fwrite(out, 1, sizeof(out), stdout);
	}
	return 0;
}
