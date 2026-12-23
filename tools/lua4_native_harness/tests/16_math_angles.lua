-- the math library (split into files of about 150 values: the game's Lua heap
-- holds no more than a few hundred per test). Degrees for the trigonometry, as Lua 4.0 takes them.
local z = 0
local inf, nan = 1 / z, z / z
-- many angles: the rounding of TORAD and of the 66-bit reduction
local a = -1000
while a <= 1000 do
  out(sin(a), cos(a))
  a = a + 37.3
end
