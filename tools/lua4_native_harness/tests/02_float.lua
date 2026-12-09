-- float (LUA_NUM_TYPE=float) arithmetic edge cases
out(0.1, 0.2, 0.1 + 0.2, 1 / 3, 2 / 3, 10 / 3)
out(16777216, 16777217, 16777216 + 1, 16777215 + 1, 33554432 + 1)
out(123456789, 1e10, 1e30, 1e38, 3.4e38, 1e-10, 1e-38, 1e-45, 1e-46)
local huge = 1e38
out(huge * 10, -huge * 10, huge * 10 - huge * 10)
local z = 0
out(-z, 0 * -1, z * -1, -z + 0, 1 / z, -1 / z)
local nan = z / z
out(nan == nan, nan ~= nan, nan < 1, nan > 1, 1 < nan)
local r = {}
if nan < 1 then r[1] = 1 else r[1] = 0 end
if nan >= 1 then r[2] = 1 else r[2] = 0 end
if nan <= 1 then r[3] = 1 else r[3] = 0 end
out(r[1], r[2], r[3])
out(1e-45 / 2, 1.5e-45 * 0.5, 1e-38 / 3)
out(0.1 * 3, 0.7 + 0.1, 1 - 0.9, 100 * 1.1)
out(7 / 7, 1e20 / 1e-20, 2 ^ 24, 2 ^ 0.5, (-8) ^ (1 / 3))
out(floor(3.7), floor(-3.7), ceil(3.2), ceil(-3.2), abs(-2.5))
out(mod(7, 3), mod(-7, 3), mod(7, -3), mod(5.5, 2))
out(sqrt(2), sqrt(1e30), exp(1), log(10), log10(1000))
out(sin(30), cos(60), tan(45), asin(0.5), acos(0.5), atan(1), atan2(1, -1))
out(deg(PI), rad(180), PI)
out(min(3, 1, 2), max(3, 1, 2), min(-0.5, 0.5))
out(frexp(10), ldexp(0.75, 4))
out(tonumber("0.1"), tonumber("1e5"), tonumber("  12  "), tonumber("12a"), tonumber(""))
out(tonumber("ff", 16), tonumber("777", 8), tonumber("zz", 36), tonumber("10", 2))
out(tonumber(".5"), tonumber("5."), tonumber("-.5e-1"), tonumber("1e"), tonumber("0x10"))
out(format("%d", 3.99), format("%d", -3.99), format("%.3f", 2 / 3), format("%e", 12345.678))
out(format("%g", 0.0001), format("%g", 1e20), format("%5.1f|", 3.14159), format("%x", 255))
local s = 0
for i = 1, 100 do s = s + 0.1 end
out(s)
s = 1
for i = 1, 30 do s = s * 1.7 end
out(s)
s = 0
for i = 1, 3, 0.1 do s = s + 1 end       -- float loop count depends on rounding
out(s)
