-- every instruction of the Lua 4.0 VM, at least once
local a, b, c = nil, 7, "s"            -- PUSHNIL PUSHINT PUSHSTRING
out(a, b, c)
out(3.25, -3.25, -7, 0, 33554431, -33554431)   -- PUSHNUM PUSHNEGNUM PUSHINT range
local d = b                             -- GETLOCAL
d = d + 1                               -- ADDI, SETLOCAL
d = d + -100                            -- ADDI negative
out(d)
G1 = 5                                  -- SETGLOBAL
out(G1, G_undefined)                    -- GETGLOBAL
local t = {}                            -- CREATETABLE
t.x = 1  t[2] = 2  t["y"] = "why"       -- SETTABLE
out(t.x, t[2], t.y, t.missing)          -- GETDOTTED GETINDEXED GETTABLE
local k = 2
out(t[k])                               -- GETTABLE through a local index
local big = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,
  21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
  41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,
  61,62,63,64,65,66,67,68,69,70,71,72,73,74,75,76,77,78,79,80,
  81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,96,97,98,99,100,
  101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,
  121,122,123,124,125,126,127,128,129,130}  -- SETLIST across several flushes
out(getn(big), big[1], big[62], big[63], big[124], big[125], big[130])
local m = {p = 1, q = 2, ["r s"] = 3, [10] = 4; 5, 6}  -- SETMAP + SETLIST
out(m.p, m.q, m["r s"], m[10], m[1], m[2])
local obj = {v = 41}
function obj:get(n) return self.v + n end        -- method definition
out(obj:get(1))                          -- PUSHSELF CALL
out(1 + 2, 7 - 10, 6 * 7, 7 / 2, 2 ^ 10)  -- ADD SUB MULT DIV POW (math sets ^)
local x, y = 9, 4
out(x + y, x - y, x * y, x / y, x ^ 0.5)
out("a" .. "b" .. 1 .. 2.5)              -- CONCAT of 4
out(-x, not nil, not 1, not not nil)     -- MINUS NOT
local r = {}
if x == y then r[1] = 1 else r[1] = 0 end       -- JMPNE
if x ~= y then r[2] = 1 else r[2] = 0 end       -- JMPEQ
if x < y then r[3] = 1 else r[3] = 0 end        -- JMPGE
if x <= y then r[4] = 1 else r[4] = 0 end       -- JMPGT
if x > y then r[5] = 1 else r[5] = 0 end        -- JMPLE
if x >= y then r[6] = 1 else r[6] = 0 end       -- JMPLT
if "abc" < "abd" then r[7] = 1 else r[7] = 0 end
if "Z" < "a" then r[8] = 1 else r[8] = 0 end
if "" < "a" then r[9] = 1 else r[9] = 0 end
out(r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9])
out(x == y, x < y, x > y, x <= y, x >= y, x ~= y)  -- comparisons as values (PUSHNILJMP)
out(nil or 3, 4 or 5, nil and 1, 2 and 6)
local aa, bb = nil, 5
out(aa or bb, bb or aa, aa and bb, bb and aa, bb and bb)   -- JMPONT JMPONF
local w = nil
while not w do w = 1 end                -- JMPT / JMPF / JMP
repeat w = w + 1 until w > 3
out(w)
local s = 0
for i = 1, 10 do s = s + i end          -- FORPREP FORLOOP
out(s)
s = 0
for i = 10, 1, -3 do s = s * 10 + i end
out(s)
s = 0
for i = 1, 0 do s = s + 1 end           -- empty loop
out(s)
s = 0
for i = 0, 1, 0.25 do s = s + i end     -- float step
out(s)
local keys = 0
for kk, vv in {10, 20, 30} do keys = keys + kk * vv end   -- LFORPREP LFORLOOP
out(keys)
for kk, vv in {} do keys = -1 end       -- empty table loop
out(keys)
local f = function(n) return n * 2 end   -- CLOSURE
local g = function(n) return %f(n) + 1 end  -- upvalue: PUSHUPVALUE
out(f(4), g(4))
local h = function(...) return arg.n, arg[1], arg[3] end
out(h(1, 2, 3, 4))
local tail = function(n) return %f(n) end   -- TAILCALL
out(tail(21))
local multi = function() return 1, 2, 3 end
local p1, p2, p3, p4 = multi()
out(p1, p2, p3, p4)
out(multi(), multi())                    -- multiple results only from the last
local function_returning_nothing = function() end
out(function_returning_nothing())
