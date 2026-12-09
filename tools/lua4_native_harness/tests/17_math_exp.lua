-- the math library (split into files of about 150 values: the game's Lua heap
-- holds no more than a few hundred per test). Degrees for the trigonometry, as Lua 4.0 takes them.
local z = 0
local inf, nan = 1 / z, z / z
local e = -20
while e <= 20 do out(exp(e), exp(e + 0.37), 10 ^ e, 3 ^ (e / 3)) e = e + 1.7 end
