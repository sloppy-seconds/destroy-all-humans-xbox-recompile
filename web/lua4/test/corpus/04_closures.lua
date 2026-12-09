-- functions, varargs, upvalues (Lua 4.0 %name syntax), recursion
function fact(n) if n <= 1 then return 1 else return n * fact(n - 1) end end
print(fact(10), fact(20), fact(35))
function counter(start)
  local c = {n = start}
  return function() %c.n = %c.n + 1; return %c.n end
end
local c1, c2 = counter(0), counter(100)
print(c1(), c1(), c2(), c1(), c2())
function adder(x) return function(y) return %x + y end end
local add5 = adder(5) print(add5(1), add5(10))
function va(...) return arg.n, arg[1], arg[arg.n] end
print(va(), va(1), va(1, 2, 3))
function multi() return 1, 2, 3 end
print(multi()) print((multi())) print(multi(), 10) local t = {multi(), multi()} print(getn(t))
fib = function(n) if n < 2 then return n end return fib(n - 1) + fib(n - 2) end print(fib(15))
print(call(function(a, b) return a + b end, {3, 4}))
function sel(n, ...) return arg[n] end print(sel(2, "a", "b", "c"))
local s = 0
for i = 10, 1, -2 do s = s + i end print(s)
for i = 1, 2, 0.25 do s = s + i end print(s)
for i = 0.1, 1, 0.1 do s = s + i end print(s)
local i = 0 while i < 5 do i = i + 1 end print(i)
repeat i = i - 1 until i <= 0 print(i)
print(dostring("return 1 + 1"), dostring("x = "))
