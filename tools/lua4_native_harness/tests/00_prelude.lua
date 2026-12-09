-- Run before every test chunk. Tests record values with out(...); print is a
-- no-op in the game, so results go into the global table R.
R = {n = 0}
function out(...)
  local i = 1
  while i <= arg.n do
    R.n = R.n + 1
    R[R.n] = arg[i]
    i = i + 1
  end
end
-- call f(...) in protected mode; on an error record "error" and the message
function try(f, ...)
  ERRMSG = nil
  local r = call(f, arg, "x", function(m) ERRMSG = m end)
  if ERRMSG then out("error", ERRMSG) end
  return r
end
