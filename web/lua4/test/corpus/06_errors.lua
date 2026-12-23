-- errors through call(), error messages, _ERRORMESSAGE
h = function(msg) print("handler: " .. msg) end
print(call(function() error("e1") end, {}, "x", h))
print(call(function() local t = nil; return t.x end, {}, "x", h))
print(call(function() return 1 + {} end, {}, "x", h))
print(call(function() return undefined_fn() end, {}, "x", h))
print(call(function() return strsub() end, {}, "x", h))
print(call(function() return format("%d", "x") end, {}, "x", h))
print(call(function() local a = {} a[nil] = 1 end, {}, "x", h))
print(call(function() for i = 1, "x" do end end, {}, "x", h))
print(call(function() return dostring("x = = 1") end, {}, "x", h))
print(dostring("return 'ok'"))
print(call(error, {"plain"}, "x", h))
print(call(function() return 1 end, {}, "x", h))
deep = function(n) if n == 0 then error("bottom") end return deep(n - 1) end
print(call(deep, {5}, "x", h))
overflow = function(n) return 1 + overflow(n + 1) end
print(call(overflow, {1}, "x", function(m) print("ov: " .. m) end))
assert(1 == 1, "fine")
print(call(assert, {nil, "assertion msg"}, "x", h))
_ERRORMESSAGE = function(m) print("global handler: " .. m) end
print(dostring("error('via global')"))
error("uncaught at end")
