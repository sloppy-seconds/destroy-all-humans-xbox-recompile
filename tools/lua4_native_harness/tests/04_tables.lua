-- tables: next() order, the table functions, sort
local t = {}
local i = 1
while i <= 20 do t["k" .. i] = i i = i + 1 end
local order = ""
local k, v = next(t, nil)
while k do order = order .. k .. "," k, v = next(t, k) end
out(order)
local u = {10, 20, 30; x = 1, y = 2, [3.5] = "f", [-1] = "neg", [100] = "h"}
order = ""
for kk, vv in u do order = order .. tostring(kk) .. "=" .. tostring(vv) .. ";" end
out(order)
local mixed = {}
for j = 1, 40 do mixed[j * 7 - 50] = j end
order = ""
local acc = {s = ""}
foreach(mixed, function(k, v) %acc.s = %acc.s .. k .. " " end)
order = acc.s
out(order)
local acc2 = {s = ""}
foreachi({5, 6, 7}, function(i, v) %acc2.s = %acc2.s .. i .. ":" .. v .. " " end)
out(acc2.s)
local a = {}
tinsert(a, "x") tinsert(a, "y") tinsert(a, 1, "w")
out(getn(a), a[1], a[2], a[3])
out(tremove(a), getn(a), tremove(a, 1), getn(a), a[1])
local n = {n = 5}
out(getn(n), getn({1, 2, nil, 4}))
local srt = {5, 2, 8, 1, 9, 3, 7, 4, 6, 0}
sort(srt)
out(srt[1], srt[5], srt[10])
sort(srt, function(x, y) return x > y end)
out(srt[1], srt[5], srt[10])
local words = {"pear", "apple", "fig", "banana", "cherry"}
sort(words)
out(words[1], words[2], words[3], words[4], words[5])
local raw = {}
rawset(raw, "a", 1)
out(rawget(raw, "a"), rawget(raw, "b"))
local nested = {a = {b = {c = "deep"}}}
out(nested.a.b.c)
local cnt = 0
local big = {}
for j = 1, 1000 do big[j] = j end
for j = 1, 1000, 2 do big[j] = nil end
for kk, vv in big do cnt = cnt + 1 end
out(cnt, getn(big))
local g = globals()
out(type(g), g.out == out)
