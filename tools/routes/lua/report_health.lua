-- Report the player's health and the alert level (read back with DAH_LUA_EVAL's OUT).
OUT = "health " .. tostring(playerCharacter.GetHealth()) .. " fear " .. tostring(fear.GetFearLevel())
