# @category XboxRecomp
# @runtime PyGhidra
# Read-only probe: what analyzers does this Ghidra build actually offer the
# SetAnalysisOptions.java script, and why are four of them missing?
from ghidra.app.services import AnalyzerType

WANTED = [
    "Function ID",
    "Library Identification",
    "Demangler Microsoft",
    "Windows x86 PE RTTI Analyzer",
    "RTTI Analyzer",
    "Windows x86 PE Exception Handling",
]

opts = getCurrentAnalysisOptionsAndValues(currentProgram)
print("PROBE total analyzers offered: %d" % len(opts))
print("PROBE lang=%s cspec=%s format=%s" % (
    currentProgram.getLanguage().getLanguageID(),
    currentProgram.getCompilerSpec().getCompilerSpecID(),
    currentProgram.getExecutableFormat()))

print("PROBE --- wanted ---")
for w in WANTED:
    print("PROBE   %-32s present=%s" % (w, w in opts))

print("PROBE --- similar names present ---")
keys = sorted(opts.keys())
for k in keys:
    lk = k.lower()
    if any(t in lk for t in ("rtti", "demang", "librar", "exception", "function id", "pdb")):
        print("PROBE   %s" % k)

print("PROBE --- prototype analyzers ---")
try:
    from ghidra.app.services import AnalyzerRegistry
    for a in AnalyzerRegistry.getRegisteredAnalyzers():
        try:
            if a.getAnalyzerType() == AnalyzerType.PROTOTYPE:
                print("PROBE   proto: %s" % a.getName())
        except Exception:
            pass
except Exception as e:
    print("PROBE   registry unavailable: %s" % e)
