-- Report the player character's position (read back with DAH_LUA_EVAL's OUT).
local x, y, z = playerCharacter.GetPos()
OUT = "pos " .. tostring(x) .. " " .. tostring(y) .. " " .. tostring(z)
