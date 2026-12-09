-- garbage collection: collect, survivors, gc tag method on nil, strings
local keep = {}
for i = 1, 200 do keep[i] = {i} end
local garbage
for i = 1, 5000 do garbage = {i, "s" .. i} end
garbage = nil
local before = gcinfo()
collectgarbage()
local after = gcinfo()
out(after <= before)
local ok = 1
for i = 1, 200 do if keep[i][1] ~= i then ok = nil end end
out(ok)
local s = ""
for i = 1, 300 do s = s .. strchar(65 + mod(i, 26)) end
collectgarbage()
out(strlen(s), strsub(s, 1, 10), strsub(s, -5))
local calls = 0
out(try(function() settagmethod(tag(nil), "gc", function() GCN = (GCN or 0) + 1 end) end))
for j = 1, 5 do collectgarbage() end
out(try(function() settagmethod(tag(nil), "gc", nil) end))
out(GCN)
local cnt, lim = gcinfo()
collectgarbage(cnt * 4)
local cnt2, lim2 = gcinfo()
out(lim2 >= cnt2)
local strs = {}
for i = 1, 1000 do strs[i] = "str" .. i end
for i = 1, 1000, 3 do strs[i] = nil end
collectgarbage()
local n = 0
for k, v in strs do n = n + 1 end
out(n, strs[2], strs[1000])
local t = {}
for i = 1, 100 do t[i] = i end
for i = 1, 100 do t[i] = nil end
collectgarbage()
out(next(t))
