-- garbage collection
local t = {}
for i = 1, 2000 do t[i] = {i, tostring(i) .. "x"} end
t = nil
collectgarbage()
local strs = {}
for i = 1, 500 do strs[i] = strrep("abc", i) end
collectgarbage()
print(getn(strs), strlen(strs[500]))
local weak = {}
for i = 1, 100 do weak[i] = function() return %i end end
print(weak[50]())
collectgarbage(0)
local s = 0 for i = 1, 100 do s = s + weak[i]() end print(s)
