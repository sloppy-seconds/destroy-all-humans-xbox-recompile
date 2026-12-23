-- globals functions, getglobal/setglobal, rawset, numeric edge cases in tostring
setglobal("dyn", 42) print(getglobal("dyn"), dyn)
rawset(globals(), "raw", "r") print(raw)
local vals = {0, 1, -1, 0.5, 1/3, 1e10, 1e-10, 123.456, 2^31, 2^32 + 1, -2^24, 3.4e38, 1.17549435e-38, 1e-45}
local s = "" for i = 1, getn(vals) do s = s .. tostring(vals[i]) .. " " end print(s)
print(floor(2^31 + 0.5), floor(-0.5), 2^24 - 1, 2^24 + 2, 7.0, 1e100, -1e100)
print(format("%d", 3.9), format("%d", -3.9), format("%.0f", 2.5), format("%.0f", 3.5))
print(tostring(1e15), tostring(1e16), tostring(123456.7), 0.1 * 3, 1 - 0.9)
local t = {} t[0.1 + 0.2] = "a" print(t[0.3], t[0.1 + 0.2])
print(strrep("-", 10), _VERSION)
print(tonumber(" 0x1p4 "), tonumber("1e"), tonumber(""), tonumber("inf"), tonumber("nan"))
