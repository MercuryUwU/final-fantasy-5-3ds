# prepare.sh ROM OUTDIR: what the build needs from the ROM besides the code: the guide's ways between the maps
python3 "$(dirname "$0")/tools/make_nav.py" "$1" "$(dirname "$0")/guide.txt" "$2/nav.h"
