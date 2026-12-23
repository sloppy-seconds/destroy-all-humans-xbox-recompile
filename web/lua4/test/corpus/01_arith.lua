-- float arithmetic and number formatting (LUA_NUM_TYPE=float, NUMBER_FMT %.16g)
print(1/3, 2/3, 0.1, 0.2, 0.1 + 0.2, 1e-7, 123456789, 16777217, 2^24 + 1)
print(3.14159, -0.0, 1e38, 1e38 * 10, -1e38 * 10, 2^-149, 2^-150, 2^127 * 2)
print(7 / 2, -7 / 2, 5 * 0.1, 100000000000000, 1e15, 1e16, 12345.678)
local a, b = 3, 4
print(a + b, a - b, a * b, a / b, a ^ b, -a, 2 ^ 0.5, 10 ^ -2)
print(mod(7, 3), mod(-7, 3), mod(7.5, 2), floor(-3.5), ceil(-3.5), abs(-2))
print(sqrt(2), exp(1), log(10), log10(1000), sin(30), cos(60), tan(45))
print(asin(0.5), acos(0.5), atan(1), atan2(1, 1), deg(PI), rad(180))
print(frexp(10), ldexp(0.625, 4), min(3, 1, 2), max(3, 1, 2))
print(1 == 1.0, 1 < 2, "a" < "b", 2 <= 2, 3 > 4, nil == false)
local x = 0
for i = 1, 100 do x = x + 0.1 end
print(x, x == 10)
x = 1
for i = 1, 30 do x = x * 1.7 end
print(x)
print(tonumber("0x10"), tonumber("10", 16), tonumber("  12  "), tonumber("1e2"), tonumber("z", 36), tonumber("abc"))
print(tonumber("0.1"), tonumber("3.4028236e38"), tonumber("1e-46"))
