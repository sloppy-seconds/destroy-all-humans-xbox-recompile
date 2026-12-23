-- the C runtime under the VM: number -> string (tostring, .., format) and
-- string -> number (tonumber, arithmetic coercion), done inside Lua so the
-- game's own printf/strtod produce the text
local z = 0
local inf, nan = 1 / z, z / z
out(tostring(inf), tostring(-inf), tostring(nan), tostring(-nan))
out(inf .. "", nan .. "", 1e30 .. "", 1e-30 .. "", 123456 .. "", 0.5 .. "")
out(tostring(1e15), tostring(1e16), tostring(1e17), tostring(2^60))
out(tostring(3.4e38), tostring(9.999999e37), tostring(1.17549435e-38), tostring(1e-45))
out(tostring(0.1), tostring(1/3), tostring(123.456), tostring(-7.25e-7))
out(format("%e", inf), format("%g", -inf), format("%f", nan), format("%.3f", inf))
out(format("%12e|", 5), format("%-12e|", 5), format("%012e|", -5), format("%+.2e", 5))
out(format("%G", 1e-20), format("%E", 3e15), format("%.0e", 9.5), format("%#g", 1))
out(format("%12g|", 1e20), format("%-12g|", 1e20), format("%.10g", 1e25), format("%g", 1e-5))
out(format("%f", 1e20), format("%.2f", 1/3), format("%10.3f|", -2.5), format("%5.1f|", 1e10))
out(format("%d", 1e9), format("%i", -42.7), format("%5d|", 7), format("%x", 3e9))
out(tonumber("0x10"), tonumber("0X1F"), tonumber("inf"), tonumber("nan"), tonumber("infinity"))
out(tonumber("-INF"), tonumber("1e400"), tonumber("1e-400"), tonumber("  5  "), tonumber("\t5\n"))
out(tonumber("1e+"), tonumber("1e5x"), tonumber("+5"), tonumber("--5"), tonumber("1.5e3"))
out(tonumber("0.000000000000000000000000000000000000000000001"), tonumber("123456789012345678901234567890"))
out(tonumber("1d5"), tonumber("1D5"), tonumber(".e1"), tonumber("."), tonumber("0x"))
out("10" + 0, " 3 " * 2)
try(function() out("1d2" + 0) end)
try(function() return "0x10" + 0 end)
local nz = 0 * -1
out(tostring(nz), format("%g", nz), format("%.1f", -0.04), format("%.0f", 0.5), format("%.0f", 2.5))
out(format("%.2g", inf), format("%.1e", -inf), format("%08.2f|", -inf), format("%.15g", 0.1), format("%.17g", 0.1))
out(format("%.1f", 0.96), format("%.4f", 0.00996), format("%.3e", 9.9996), format("%g", 99999.95), format("%g", 123456789))
out(format("%#.0f", 3), format("%#.0e", 3), format("%#g", 0.5), format("% f", 1), format("%+g", 0))
out(format("%x", -1), format("%d", 3e9), format("%u", -5), format("%o", 1e20), format("%d", nan))
out(getn({n = 3e9}), getn({n = -2.5}), getn({n = nan}), strsub("hello", 2, 3e9), strrep("ab", 2.9))
local t = {}
t[3e9] = 1  t[-1] = 2  t[2^40] = 3  t[0.5] = 4  t[7] = 5  t[nan] = nil
local k, ks = next(t, nil), ""
while k do ks = ks .. tostring(k) .. ";"  k = next(t, k) end
out(ks)
