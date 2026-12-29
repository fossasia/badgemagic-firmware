#ifndef __FX_H__
#define __FX_H__

#include <stdint.h>

#define FX_W (44)
#define FX_H (11)

/* Effects engine: draws a "scene" (pictures + a list of steps, made by
 * tools/fxscene.py) as it goes, one display picture per call. No hardware
 * in here, so the same file runs on a PC (tools/fxsim.c).
 *
 * Scene, little endian:
 *   0 number of pictures, 1 number of steps,
 *   2 time per display picture in units of 0.625 ms (0 = 40 = 25 ms; used by main.c),
 *   3 fade in units of 10 ms (0 = none): a step next to a dark step comes
 *     up out of the dark, or goes down into it, over this time
 *   4 per picture: width, height, offset of its pixels in the scene (16 bit)
 *     pixels: 4 bits each, row by row, high half of a byte first
 *   then per step 20 bytes:
 *     0  kind: 0 dark, 1 view, 2 burst, 3 moire (two sets of rings laid over
 *        each other; uses 12 = ring width in half LEDs, 13 = brightness
 *        0..15, 14 = laps of the rings' middles, and 19),
 *        4 plasma (12 = size of the waves, 8 = normal; 13 = brightness
 *        0..15; 14 = speed, 8 = normal; and 19),
 *        5 tunnel with chequered walls (12 = half the number of squares
 *        around, 13 = brightness, 14 = speed of the flight, 8 = normal,
 *        16 = turning of the walls, signed, 17 = laps of the far end,
 *        18 = how far out (half LEDs) the walls reach full light,
 *        1 = 2: the light grows with the square of the distance, 3: with
 *        its cube;
 *        and 19),
 *        6 two cubes of wire that meet and bounce back (12 = half an
 *        edge in 1/16 LED, 13 = brightness, 14 = number of meetings,
 *        16 = speed of turning, 8 = normal, 17 = 3: a third cube stands
 *        in the middle and is hit from both sides, 17 = 4: four in a
 *        row that pass the push on, the outer two half out of the
 *        display; 17 = 5: four cubes on a ring that turns about the
 *        upright line through the display's middle, the far ones
 *        smaller and darker (4-5 = the ring's radius in 1/16 LED,
 *        14 = laps of the ring); and 19),
 *        7 chequered board stretched up and down by a wave running along
 *        it (12 = side of a square in half LEDs, 13 = brightness,
 *        14 = speed, 8 = normal, 16 = strength of the wave, 256 = full;
 *        and 19),
 *        8 the picture (1) swings like a door about the upright line
 *        through its middle, in perspective (12 = furthest angle in
 *        1/1024 turns, 13 = the viewer's distance in LEDs, 14 = number of
 *        swings to and fro, 16 = size, 64 = life size, 17 = 1: the door
 *        lies down, hung on the middle line from left to right; 18 and
 *        19),
 *        9 the picture (1), a line of text, runs through from right to
 *        left riding on a wave (12 = height of the wave in 1/16 LED,
 *        13 = its length in LEDs, 14 = its speed, 8 = normal, 16 = size,
 *        64 = life size, 18 and 19),
 *        10 a gradient through all lit levels along a sine wave that
 *        moves to the right (12 = length of a wave in LEDs, 13 = the
 *        brightest level, 14 = speed, 8 = one wave in 2 s, 16 = slant:
 *        1/1024 turns from one row to the next, signed; and 19)
 *        11 the picture (1) is pressed together from the left and the
 *        right until it is one LED wide, getting brighter (18);
 *        17 = 1: from the top and the bottom, until it is one row high
 *        12 stars drifting from right to left in three layers, the near
 *        ones brighter and faster (12 = how many, 13 = brightness,
 *        14 = speed, 8 = normal; 16 = 1: a flight into the middle
 *        instead, the stars come out of it and race off the edges; and 19)
 *        13 raster bars: level bars across the display that bounce up
 *        and down on a sine, one after the other (12 = how many,
 *        13 = brightness of their middle line, 14 = speed, 8 = one
 *        bounce in 1.5 s, 16 = half their thickness in 1/16 LED; and 19)
 *        14 a zoom into the Mandelbrot set (4-7 and 8-11 = the point,
 *        real and imaginary, Q28; the display is 4 / 2^z wide, 12 = z * 16
 *        at the start, 16 = z * 16 at the end; 13 = brightness, 14 = most
 *        rounds per point; and 19, whose lit LEDs are not worked out)
 *        15 the picture (1), still, flashing (12 = one flash and its
 *        pause in units of 10 ms, 13 = sixteenths of that it is lit)
 *     1  picture
 *     2  duration in ms (16 bit)
 *     4  zoom at the start, 6 at the end: log2(zoom) * 256, signed 16 bit
 *        (zoom 1 = one picture pixel per LED)
 *     8  angle at the start, 10 at the end: 1/1024 turns, signed, clockwise
 *     12 pan width, 13 pan height in quarter pixels, 14 laps: the view
 *        moves over the picture in a lying figure 8, laps times
 *     15 flags: 1 = the picture repeats in every direction (its sides
 *        must be powers of two); 2 = the picture on top (19) is dimmer
 *        where the step left an LED dark, so the pattern shows through it;
 *        8 (view) = the picture is drawn a second time, turned the other
 *        way, and the two are added;
 *        128 (view, with 8) = a third time, not turned at all, added too;
 *        16 (view) = the picture flies through from left to right, from
 *        (12) quarter pixels off the middle to as far on the other side;
 *        with 8 the second one flies from right to left;
 *        32 (view) = the view starts (12), (13) half pixels (signed) off
 *        the picture's middle and comes to the middle as it widens;
 *        64 = the picture on top (19) is cut out: its lit pixels take
 *        the light away, so it shows dark on what the step drew;
 *        4 (moire and plasma only) = the picture on top runs through from
 *        right to left in 1/16 LED steps: it enters after the ms in bytes
 *        4-5 and has left the ms in bytes 6-7 before the step ends
 *     16 rock: the angle swings by this much (1/256 turns) twice per lap
 *     17 glitch strength 0..3
 *     18 gain in 1/16 (0 = 16 = none): thin lines lose light when turned or shrunk
 *     19 a second picture (its number + 1) on top, still and in the
 *        middle: its lit pixels replace what the step drew
 */
int fx_init(const uint8_t *scene, uint32_t len); // 0 = scene accepted
void fx_frame(uint32_t now_ms, uint8_t *out);   // FX_W * FX_H levels 0..15, row by row
int fx_step(void);                              // index of the step that is playing

#endif
