/*
 * VR: the matrix arithmetic, pure functions with no state (tests/vr_math_test.c).
 *
 * The game gives the GPU M = world * view * P for every object: row vectors, stored as four
 * columns in vertex constants 36 to 39. P is the projection 0xE0A40 builds,
 *     clip.x = v.x * P00,  clip.y = v.y * P11,  clip.z = v.z * P22 + P32,  clip.w = v.z
 * with v the point in the camera's view space (x left, y up, z forward). For an eye whose view
 * space is v * E and whose frustum is the DahVrEye's, the same object is drawn with columns made
 * from M's own: nothing else about the object is needed.
 */
#ifndef DAH_VR_MATH_H
#define DAH_VR_MATH_H

#include "dah_vr.h"

typedef struct { float p00, p11, p22, p32; } DahVrProjection;

/* Was the object drawn through this projection? True when column z is p22 * column w plus p32 in
 * the constant lane, which holds whatever the world matrix is, and the sizes of columns x and y
 * agree with the field of view: exactly (up to rounding) for a world matrix of one scale, within
 * a factor of DAH_VR_STRETCH for a stretched one. */
#define DAH_VR_STRETCH 8.0f
int dah_vr_uses_projection(const float m[4][4], const DahVrProjection *p);

/* M's four columns for the eye. Depth keeps the camera's near and far planes, so that depth
 * tests and any bias the game added go on as before. */
void dah_vr_eye_columns(const float m[4][4], const DahVrProjection *p, const DahVrEye *eye,
                        float out[4][4]);

/* The eye that sees exactly what the game's camera does. */
void dah_vr_camera_eye(const DahVrProjection *p, DahVrEye *eye);

/* Two parallel eyes `separation` apart (game units; eye 0 is the left), whose frusta meet at
 * depth `convergence`: a point there falls on the same pixel in both. */
void dah_vr_side_by_side_eye(const DahVrProjection *p, int eye, float separation,
                             float convergence, DahVrEye *out);

/* A virtual screen: the game's flat picture, x and y from -1 to 1, stood `distance` in front of
 * the game's camera at the size it has there. A point's clip x, y and w for the eye are the dot
 * products of `row` with (x, y, 1); directions seen from the camera are kept, so a crosshair
 * still points where the game aims. */
void dah_vr_screen_rows(const DahVrProjection *p, const DahVrEye *eye, float distance,
                        float row[3][4]);

#endif
