# @category XboxRecomp
# @runtime PyGhidra
# Read-only probe: is the ghidra-xbe extension actually loaded?
from ghidra.app.util import LoaderFactory

names = []
for l in LoaderFactory.getLoaders():
    try:
        names.append(l.getName())
    except Exception as e:
        names.append("<err %s>" % e)
print("PROBE loaders=%d" % len(names))
for n in sorted(names):
    if any(t in n.lower() for t in ("xbe", "xbox", "raw", "binary", "coff")):
        print("PROBE   %s" % n)
print("PROBE --- all ---")
print("PROBE   " + " | ".join(sorted(names)))
