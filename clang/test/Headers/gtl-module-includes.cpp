// The gtl module units (lib/Headers/gtl/modules/gtl.X.cppm) include in their
// global module fragment exactly what their header (lib/Headers/gtl/X)
// includes with <...>, in its order, and import the modules of the public gtl
// headers among them; the header itself is the purview's one include. A header
// that includes something new fails here until its unit follows: in the
// purview the include would attach the declarations to the named module, and
// the warning that says so is silent in a system header.
// RUN: rm -rf %t && split-file %s %t
// RUN: %python %t/check.py %S/../../lib/Headers/gtl

//--- check.py
import os, re, sys
gtl = sys.argv[1]
units = sorted(f for f in os.listdir(os.path.join(gtl, 'modules'))
               if re.fullmatch(r'gtl\.[a-z_]+\.cppm', f))
public = {u[4:-5] for u in units}
bad = 0
for u in units:
    name = u[4:-5]
    header = open(os.path.join(gtl, name)).read()
    unit = open(os.path.join(gtl, 'modules', u)).read()
    want = re.findall(r'^\s*#\s*include\s*<([^>]+)>', header, re.M)
    gmf = unit[unit.index('\nmodule;\n'):unit.index('\nexport module ')]
    have = re.findall(r'^#include <([^>]+)>', gmf, re.M)
    imports = re.findall(r'^export import gtl\.([a-z_]+);', unit, re.M)
    purview = re.findall(r'^#\s*include\s*(\S+)', unit[unit.index('\nexport module '):], re.M)
    deps = [i[4:] for i in want if i.startswith('gtl/') and i[4:] in public]
    for what, got, exp in (('global module fragment', have, want),
                           ('export import', imports, deps),
                           ('purview includes', purview, ['"gtl/%s"' % name])):
        if got != exp:
            print('%s: %s is %s, the header wants %s' % (u, what, got, exp))
            bad += 1
sys.exit(1 if bad else 0)
