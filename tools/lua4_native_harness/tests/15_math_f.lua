-- the math library (split into files of about 150 values: the game's Lua heap
-- holds no more than a few hundred per test). Degrees for the trigonometry, as Lua 4.0 takes them.
local z = 0
local inf, nan = 1 / z, z / z
local xs = {1e-6, 1e-20, -0.25, 7.5, 89.999}
local i = 1
while i <= getn(xs) do
  local x = xs[i]
  out(sin(x), cos(x), tan(x), atan(x), sqrt(abs(x)), exp(x / 100), deg(x), rad(x))
  out(log(abs(x) + 1), log10(abs(x) + 1), atan2(x, 3), atan2(-3, x), mod(x, 7))
  out(asin(x / 1e6), acos(x / 1e6), asin(1 / (abs(x) + 1)), acos(-1 / (abs(x) + 2)))
  out(x ^ 2, 2 ^ (x / 100), abs(x) ^ 0.5, 1.5 ^ (x / 1000), (x / 10) ^ 3)
  i = i + 1
end
