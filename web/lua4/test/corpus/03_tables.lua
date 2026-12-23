-- tables, next order, getn, sort, tinsert/tremove, foreach
local t = {10, 20, 30; x = 1, y = 2, [100] = "h", [2.5] = "f"}
local keys = {}
local k, v = next(t, nil)
while k do keys[getn(keys) + 1] = tostring(k) .. "=" .. tostring(v); k, v = next(t, k) end
print(getn(keys))
local s = "" for i = 1, getn(keys) do s = s .. keys[i] .. " " end print(s)
local big = {}
for i = 1, 50 do big["k" .. i] = i end
s = "" for kk, vv in big do s = s .. kk .. " " end print(s)
for i = 1, 10 do big["k" .. i] = nil end
s = "" for kk, vv in big do s = s .. kk .. " " end print(s)
local a = {5, 2, 8, 1, 9, 3}
sort(a) print(a[1], a[2], a[3], a[4], a[5], a[6])
sort(a, function(x, y) return x > y end) print(a[1], a[2], a[3], a[4], a[5], a[6])
local w = {"pear", "apple", "fig", "banana"} sort(w) print(w[1], w[2], w[3], w[4])
tinsert(a, 100) tinsert(a, 1, 0) print(getn(a), a[1], a[getn(a)])
print(tremove(a), tremove(a, 1), getn(a))
local n = {n = 3} print(getn(n), getn({1, 2, nil, 4}))
foreachi({"a", "b", "c"}, function(i, v) print(i, v) end)
cnt = 0 foreach({p = 1, q = 2, r = 3}, function(k, v) cnt = cnt + v end) print(cnt)
local nested = {a = {b = {c = "deep"}}} print(nested.a.b.c, nested["a"]["b"]["c"])
local m = {} m[1] = 1 m[1.0] = 2 m["1"] = 3 print(m[1], m["1"])
print(rawget(t, "x"), rawget(t, "zz"))
local g = globals() print(type(g), g.print == print)
s = "" for i, v in {7, 8, 9} do s = s .. i .. ":" .. v .. " " end print(s)
