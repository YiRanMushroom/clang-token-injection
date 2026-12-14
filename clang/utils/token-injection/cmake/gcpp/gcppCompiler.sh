# gcppCompiler.sh <VERSION> <stamp>: the gcpp CMake package's compiler stamp
# for a package with a VERSION file (see gcppCompiler.cmake), with commands of
# the shell itself. The stamp is written when its first line is not the first
# line of VERSION.
read -r new < "$1"
old=
if [ -f "$2" ]; then read -r old < "$2"; fi
[ "$new" = "$old" ] || cat "$1" > "$2"
