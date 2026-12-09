-- Run after every test chunk: R serialised into the global string OUT, one value
-- per line. Numbers are written exactly (mantissa * 2^exp) and as tostring().
local enc = function(v)
  local t = type(v)
  if t == "number" then
    if v ~= v then return "num nan" end
    if v == 1/0 then return "num inf" end
    if v == -1/0 then return "num -inf" end
    if v == 0 then
      if 1/v < 0 then return "num -0" else return "num 0" end
    end
    local m, e = frexp(v)
    return "num " .. format("%d", m * 16777216) .. "p" .. (e - 24) .. " " .. tostring(v)
  elseif t == "string" then
    return "str " .. format("%q", v)
  elseif t == "nil" then
    return "nil"
  else
    return t
  end
end
local s = ""
local i = 1
while i <= R.n do
  s = s .. i .. " " .. enc(R[i]) .. "\n"
  i = i + 1
end
OUT = s
