-- the math library (split into files of about 150 values: the game's Lua heap
-- holds no more than a few hundred per test). Degrees for the trigonometry, as Lua 4.0 takes them.
local z = 0
local inf, nan = 1 / z, z / z
out(asin(1), asin(-1), acos(1), acos(-1), asin(1.5), acos(-2), asin(nan))
out(exp(100), exp(-100), exp(88), exp(89), log(0), log(-1), sqrt(-1), log10(0))
out((-8) ^ 3, (-8) ^ 2, (-8) ^ (1 / 3), 0 ^ 0, 0 ^ -1, 0 ^ 2, (-2) ^ -1, 2 ^ 1000, 2 ^ -1000)
out(atan2(0, 0), atan2(0, -1), atan2(-0.0, -1), atan(inf), sin(inf), cos(1e30), tan(90))
out(floor(-0.5), ceil(-0.5), mod(-7.5, 2), mod(5, 0), frexp(0.3), ldexp(1, 200))
