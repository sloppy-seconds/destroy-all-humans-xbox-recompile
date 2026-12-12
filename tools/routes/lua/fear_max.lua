-- Open the level's alert range to its top, raise the alert there and keep it
-- from decaying, so armed humans come after the player.
fear.SetFearLevelRange(1, 4)
fear.SetFearRemovalTime(100000)
fear.SetFearInactiveTime(100000)
fear.SetFearLevel(4)
OUT = "fear " .. tostring(fear.GetFearLevel()) .. " of " .. tostring(fear.GetFearLevelCount())
