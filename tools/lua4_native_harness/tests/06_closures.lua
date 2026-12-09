-- closures, upvalues, recursion, varargs, call, dostring
local counter = function()
  local c = {n = 0}
  return function() %c.n = %c.n + 1 return %c.n end
end
local c1, c2 = counter(), counter()
out(c1(), c1(), c1(), c2())
fib_ref = {}
local fib2 = function(n) if n < 2 then return n end return fib_ref.f(n - 1) + fib_ref.f(n - 2) end
fib_ref.f = fib2
out(fib2(20))
function fact(n) if n <= 1 then return 1 end return n * fact(n - 1) end
out(fact(10), fact(30))
local adders = {}
for i = 1, 3 do adders[i] = function(x) return x + %i end end
out(adders[1](10), adders[2](10), adders[3](10))
local va = function(...) local s = 0 for i = 1, arg.n do s = s + arg[i] end return s, arg.n end
out(va(), va(1), va(1, 2, 3, 4, 5))
out(call(va, {4, 5, 6}))
out(call(function(a, b) return b, a end, {"x", "y"}))
out(dostring("return 1 + 1, 'two'"))
out(dostring("local a = 3 return a * a"))
out(dostring("syntax error here"))
local deep = function(n) local f = function(f, n) if n == 0 then return 0 end return 1 + f(f, n - 1) end return f(f, n) end
out(deep(150))
local tc = function(n, acc) return acc end
local loop
loop = function(n, acc) if n == 0 then return acc end return LOOPREF(n - 1, acc + 1) end
LOOPREF = loop
out(loop(100, 0))
local upv = "outer"
local nest = function() local u = %upv local inner = function() return %u end return inner() end
out(nest())
out(type(print), type(nil), type(1), type("s"), type({}), type(fact))
