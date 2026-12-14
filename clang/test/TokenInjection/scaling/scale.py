"""scale.py KIND N DIR -- CLANG ARGS...: write the input KIND at sizes 0, N
and 4N into DIR, compile each once with CLANG ARGS (the input is appended)
under valgrind's cachegrind and take the instructions executed (all
processes, deterministic, unlike time on a shared machine). Fails, printing
the counts, when I(4N) - I(0) exceeds 5 * (I(N) - I(0)): linear growth gives
4 (3.9-4.1 at these sizes: the counts are deterministic), quadratic 16. A
tripwire for new superlinear paths at small N; the old A5/D11 costs, which
show only at tens of thousands of declarations, are too slow to probe here."""
import os
import re
import subprocess
import sys

HEADER = "#include <meta>\nusing namespace std::meta;\n"


def decorators(n):
    # Review D11: each decorated declaration walked its whole scope.
    out = [HEADER, "consteval decorator_result same(info) { return keep(); }\n"]
    out += ["@same int f%d();\n" % i for i in range(n)]
    return "".join(out)


def well_formed(n):
    # Review A5: each is_well_formed trial walked the whole namespace.
    out = [HEADER]
    out += ["int g%d;\n" % i for i in range(n)]
    out.append(
        "consteval { int c = 0; for (int i = 0; i < %d; ++i)\n"
        "  c += is_well_formed(^^{ int probe_ = 1; }); }\n" % (n // 4)
    )
    return "".join(out)


def less_than(n):
    # Review M21: each `identifier <` scanned ahead for a '>'.
    out = [HEADER, "int x = 1, y = 2;\nbool arr[] = {"]
    out.append(",".join(["x<y"] * n) if n else "true")
    out.append("};\n")
    return "".join(out)


def macro_calls(n):
    # Calls of one macro, each spliced in place.
    out = [HEADER, "consteval token_sequence one(token_sequence, token_sequence) "
           "{ return ^^{ 1 }; }\nconsteval one!(...) = one;\n"]
    out += ["int m%d = one!();\n" % i for i in range(n)]
    return "".join(out)


KINDS = {
    "decorators": decorators,
    "well_formed": well_formed,
    "less_than": less_than,
    "macro_calls": macro_calls,
}


def instructions(cmd, path):
    r = subprocess.run(["valgrind", "--tool=cachegrind", "--cache-sim=no",
                        "--trace-children=yes",
                        "--cachegrind-out-file=/dev/null"] + cmd + [path],
                       stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                       text=True)
    if r.returncode != 0:
        sys.exit("compile of %s failed:\n%s" % (path, r.stderr[-2000:]))
    counts = re.findall(r"I\s+refs:\s+([\d,]+)", r.stderr)
    if not counts:
        sys.exit("no instruction count for %s:\n%s" % (path, r.stderr[-2000:]))
    return sum(int(c.replace(",", "")) for c in counts)


def main():
    sep = sys.argv.index("--")
    kind, n, out_dir = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    cmd = sys.argv[sep + 1:]
    os.makedirs(out_dir, exist_ok=True)
    counts = {}
    for size in (0, n, 4 * n):
        path = os.path.join(out_dir, "%s-%d.cpp" % (kind, size))
        with open(path, "w") as f:
            f.write(KINDS[kind](size))
        counts[size] = instructions(cmd, path)
    base, small, large = counts[0], counts[n] - counts[0], counts[4 * n] - counts[0]
    print("%s: I(0)=%d  I(N)-I(0)=%d  I(4N)-I(0)=%d  ratio %.1f  N=%d"
          % (kind, base, small, large, large / max(small, 1), n))
    if large > 5 * small:
        sys.exit("%s grows faster than linearly: %d at N=%d, %d at 4N"
                 % (kind, small, n, large))


main()
