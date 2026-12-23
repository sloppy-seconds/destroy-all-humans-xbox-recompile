-- NaN and infinities: the sign of a NaN is platform-dependent in C's printf
local inf = 1e38 * 1e38
print(inf, -inf, inf - inf == inf - inf)
local nan = inf - inf
print(nan ~= nan, nan == nan)
print(nan)
print(-nan)
print(0/0)
