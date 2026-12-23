// Psychokinesis steering, from the game's code (readable C: src/readable/abilities.c
// pk_steer, 0x0A58A0, verified by the shadow harness on tools/routes/farm_pk_sticks.txt).
//
// Psychokinesis is a weapon class (0x0A5xxx, beside the alien weapon's); while it holds an
// object, every frame the object's steering gets:
// * x: one input axis as it is, when its size is past 0.0001 (0x22FF44); otherwise a
//   second axis through a dead zone of 0.2 (0x24AC00) and a cubic response,
//   sign(b) x ((|b| - 0.2) x 1.25)^3 x 10 (0x24ACA0, 0x24ACA4), or 0 inside the dead zone;
// * y: a third input, passed through.
// The x87 runs at single precision here, so each step rounds to a float.

export const DIRECT_DEADZONE = Math.fround(0.0001);
export const CURVE_DEADZONE = Math.fround(0.2);
export const CURVE_GAIN = 1.25;
export const CURVE_SCALE = 10;

const f32 = Math.fround;

/** 0x03F8D0: -1 for a negative number, else 1 (NaN too) */
export function signOf(x: number): number { return x < 0 ? -1 : 1; }

/** the response curve for the second axis */
export function pkCurve(b: number): number {
  const a = Math.abs(b);
  if (!(a > CURVE_DEADZONE)) return 0;
  const v = f32(f32(a - CURVE_DEADZONE) * CURVE_GAIN);
  const cube = f32(f32(v * v) * v);
  return f32(f32(signOf(b) * cube) * CURVE_SCALE);
}

/** 0x0A58A0: the held object's steering [x, y] from the three inputs */
export function pkSteer(direct: number, curved: number, second: number): [number, number] {
  if (Math.abs(direct) > DIRECT_DEADZONE) return [f32(direct), f32(second)];
  return [pkCurve(curved), f32(second)];
}
