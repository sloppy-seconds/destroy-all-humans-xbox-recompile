-- Place the player beside the farm's cows (a position read from the running game),
-- so the target lock finds one. Reports the position back through OUT.
playerCharacter.SetPos(945, 530, 11, 0)
local x, y, z = playerCharacter.GetPos()
OUT = "pos " .. tostring(x) .. " " .. tostring(y) .. " " .. tostring(z)
