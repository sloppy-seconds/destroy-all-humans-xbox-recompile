/* VR: what the renderer asks while it draws. Everything answers "off" unless DAH_STEREO or a
 * headset turned it on. */
#ifndef DAH_VR_VIEW_H
#define DAH_VR_VIEW_H

#include <stdint.h>

#include "dah_vr.h"

/* Two eyes are being drawn. */
int dah_vr_stereo(void);

/* Executor thread, at a flip: the eyes for the next frame are settled here, so that a frame is
 * drawn with one pose from start to end. */
void dah_vr_frame_end(void);

/* A headset's eyes, from any thread; NULL goes back to DAH_STEREO's (or to off). pose_id names
 * the pose for dah_vr_drawn_pose. */
void dah_vr_set_eyes(const DahVrEye eyes[2], uint32_t pose_id);

/* Executor thread, after dah_vr_frame_end: the frame that ended was drawn as two pictures for
 * the headset, with this pose. 0: it was one flat picture, or there is no headset. */
int dah_vr_drawn_pose(uint32_t *pose_id);

/* The same moment: the frame that ended is two pictures, for a headset or for DAH_STEREO. */
int dah_vr_drawn_two(void);

/* Executor thread: vertex constants 36 to 39 of a batch, in place, for eye 0 or 1. Returns 1
 * when the batch was drawn through the game's main camera and so was changed. */
int dah_vr_place_batch(float c[4][4], int eye);

/* Executor thread: a batch the main camera did not draw (the HUD, an interface window), for eye
 * 0 or 1. Returns 1 with the rows of dah_vr_screen_rows when it belongs on the virtual screen. */
int dah_vr_screen(int eye, float row[3][4]);

/* Game thread: 0x000E0A40, the start of the game's frame, with the camera noted (and the culling
 * widened) after it. */
int dah_vr_armed(void);
void dah_vr_begin_frame(void);
void dah_vr_sphere_test(void);         /* 0x000DFED0 */
void dah_vr_view_setup(void);          /* 0x000E9920 */
void dah_vr_project_point(void);       /* 0x000E1660 */

void dah_vr_stats(void);

#endif
