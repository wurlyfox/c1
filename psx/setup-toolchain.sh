#!/usr/bin/env bash
set -euo pipefail
shopt -s nullglob # enable nullglob so that the array is empty if no .OBJ files are found

die() { echo "$1" >&2; exit "${2:-1}"; }

usage() {
  echo "Usage: $0 --sdk <psyq directory> [--output <directory>] [--prefix <cross-tool prefix>]"
}

parse_args() {
  while (($#)); do
    case "$1" in
      --sdk)    (($# >= 2)) || { usage >&2; exit 2; }; sdk=$2; shift 2 ;;
      --output) (($# >= 2)) || { usage >&2; exit 2; }; output=$2; shift 2 ;;
      --prefix) (($# >= 2)) || { usage >&2; exit 2; }; prefix=$2; shift 2 ;;
      -h|--help) usage; exit 0 ;;
      *) usage >&2; exit 2 ;;
    esac
  done
}

fetch_repo() {
  local url=$1 rev=$2 dir=$3
  shift 3
  git init -q "$dir"
  git -C "$dir" remote add origin "$url"
  if (($#)); then
    git -C "$dir" sparse-checkout init --cone
    git -C "$dir" sparse-checkout set "$@"
  fi
  git -C "$dir" fetch --quiet --depth 1 origin "$rev"
  git -C "$dir" checkout --quiet --detach FETCH_HEAD
}

check_output_clean() {
  local dir=$1 msg=$2 entry
  for entry in "${entries[@]}"; do
    [[ ! -e "$dir/$entry" && ! -L "$dir/$entry" ]] || die "$msg: $dir/$entry"
  done
}

# Determine the current directory of the script
cur_dir=$(cd -- "$(dirname -- "$0")" && pwd -P)

# Initialize defaults for script arguments
sdk=
output=$cur_dir
prefix=mips-linux-gnu

# Parse command-line arguments to override defaults
parse_args "$@"

# Do nothing if the toolchain has already been installed
if [[ -x "$output/bin/psx-gcc" ]]; then
  die "Toolchain found at $output." 0
fi

# Check that we have a valid Psy-Q directory
[[ -n "$sdk" && -d "$sdk/psx/include" && -d "$sdk/psx/lib" ]] || {
  die "Specify the Psy-Q directory with --sdk."
}
sdk=$(cd "$sdk/psx" && pwd -P)

# Check that the output directory is valid
# and make sure there is no existing toolchain there
[[ ! -e "$output" || -d "$output" ]] || {
  die "Output is not a directory: $output"
}
entries=(bin include lib ld runtime toolchain.env)
check_output_clean "$output" "Output already contains"

# Ensure that all required tools are available in the PATH
# including git, host C/C++ compilers, make, and MIPS 
# cross-toolchain binaries
mips_tools=(gcc as ld ar ranlib nm objcopy objdump readelf strip)
req_tools=(git cc c++ make "${mips_tools[@]/#/${prefix}-}")
for tool in "${req_tools[@]}"; do
  command -v "$tool" >/dev/null || die "Missing required tool: $tool"
done

# Create the toolchain 
mkdir -p "$(dirname "$output")"

# Get name of the output directory
name=$(basename "$output")

# Create a temp working directory at the parent level
parent=$(cd "$(dirname "$output")" && pwd -P)
work=$(mktemp -d "$parent/.psx-toolchain.XXXXXXXX")
# Setup trap to remove the temporary working directory on exit
trap 'rm -rf -- "$work"' EXIT

# Fetch the required repos
# PCSXR, psyq2elf, and nugget repositories are required
fetch_repo https://github.com/pcsx-redux/pcsx-redux.git \
  aa775e125cffba4e421119c4b894df0b134a834d "$work/pcsx-redux" \
  tools/psyq-obj-parser src/support third_party
git -C "$work/pcsx-redux" submodule update --init --depth 1 \
  third_party/ELFIO third_party/fmt third_party/magic_enum
fetch_repo https://gitlab.com/jype/psyq2elf.git \
  cba9b60d2f349a55e49530a28e01a10cae8771f1 "$work/psyq2elf"
fetch_repo https://github.com/pcsx-redux/nugget.git \
  40851b3e9670cf060e00e7ef7a460b10bdd29efb "$work/nugget"

# Create the initial toolchain directory structure
mkdir -p "$work/result/"{bin,include,lib,ld,runtime/common/{ctr0,hardware}}

# Link the existing MIPS cross-toolchain binaries in the bin directory
for tool in "${mips_tools[@]}"; do
  ln -s "$(command -v "${prefix}-$tool")" "$work/result/bin/mips-$tool"
done

# Generate the psx-gcc wrapper script in the bin directory
# [psx-gcc invokes the MIPS cross-compiler with appropriate flags
#  and linker script for building PSX ELF binaries]
cat > "$work/result/bin/psx-gcc" <<'PSX_GCC'
#!/usr/bin/env bash
set -euo pipefail

# Get the root directory and gcc executable path
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
gcc=$root/bin/mips-gcc

# Determine from the options whether we are linking or compiling only
link=1
for arg in "$@"; do
  case "$arg" in
    -c|-S|-E|-M|-MM|-fsyntax-only|-r|--version|--help|-dump*|-print*)
      link=0 ;;
  esac
done

# Set default compiler flags for PSX target
: << 'EOF'
-march=r3000         - target r3000 architecture
-mabi=32             - use 32-bit calling convention
-EL                  - little-endian target
-msoft-float         - software floating point
-mno-abicalls        - disable ABI calls
-fno-pic             - disable position-independent code
-ffreestanding       - no host OS assumptions
-fno-stack-protector - disable stack protector
-fplan9-extensions   - enable Plan 9 extensions
EOF
flags=(-march=r3000 -mabi=32 -EL -msoft-float -mno-abicalls -fno-pic 
       -ffreestanding -fno-stack-protector -fplan9-extensions)

: << 'EOF'
-isystem "$root/include"
add toolchain include dir as search path for 3rd party headers
-nostdlib 
do not use system standard library
-static 
link statically; PSX does not support dynamic linking
-no-pie 
disable position-independent executable; PSX does not support PIE
-Xlinker -T -Xlinker "$root/ld/nooverlay.ld"
use linker script for no overlay
-Xlinker -T -Xlinker "$root/ld/ps-exe.ld" 
use standard PSX executable linker script
-Wl,--oformat=elf32-tradlittlemips 
set output format to ELF32 for little-endian MIPS
-Wl,--gc-sections 
enable garbage collection of unused sections
"$root/lib/crt0.o" 
link runtime startup object from toolchain lib directory
"$@" 
pass all other script-specified arguments to the compiler/linker
-L$root/lib 
add toolchain lib directory to library search path
-Wl,--start-group -lgpu -lapi -lc -lc2 -letc -Wl,--end-group
link -lgpu, -lapi, -lc, -lc2, and -letc as a group 
to resolve circular dependencies
EOF
# Link or compile
if ((link)); then
  exec "$gcc" "${flags[@]}" \
    -isystem "$root/include" \
    -nostdlib -static -no-pie \
    -Xlinker -T -Xlinker "$root/ld/nooverlay.ld" \
    -Xlinker -T -Xlinker "$root/ld/ps-exe.ld" \
    -Wl,--oformat=elf32-tradlittlemips \
    -Wl,--gc-sections \
    "$root/lib/crt0.o" "$@" "-L$root/lib" \
    -Wl,--start-group -lgpu -lapi -lc -lc2 -letc -Wl,--end-group
else
  exec "$gcc" "${flags[@]}" -isystem "$root/include" "$@"
fi
PSX_GCC

# Generate the ISO packer script in the bin directory
cat > "$work/result/bin/pack-iso.sh" <<'PSX_PACK_ISO'
#!/usr/bin/env bash
set -euo pipefail

die() { echo "$1" >&2; exit "${2:-1}"; }

if (($# != 3)); then
  die "Usage: $0 <source.iso> <game.ps-exe> <output.iso>" 2
fi

source_iso=$1
executable=$2
output_iso=$3

# Validate input files and environment
[[ -f "$source_iso" ]] || die "Set <source.iso> to a source PSX ISO-9660 image"
[[ -f "$executable" ]] || die "Set <game.ps-exe> to a valid PSX executable"
[[ "$source_iso" -ef "$output_iso" ]] && die "The output ISO must not be the source image"
command -v xorriso >/dev/null || die "xorriso is required to create the PSX disc image"

# Get a temporary filename for the new ISO
tmp=$(mktemp "${output_iso}.tmp.XXXXXXXX")
trap 'rm -f -- "$tmp"' EXIT

# Read SYSTEM.CNF from the source ISO
system_cnf=$(xorriso -abort_on FAILURE -indev "$source_iso" -osirrox on \
  -extract /SYSTEM.CNF /dev/stdout)

# Extract the boot file path from SYSTEM.CNF
boot_pattern='(^|'$'\n'')[[:space:]]*BOOT[[:space:]]*=[[:space:]]*cdrom:[\\/]+([^;[:space:]]+)'
[[ "$system_cnf" =~ $boot_pattern ]] || die "SYSTEM.CNF does not contain a supported PS1 CD-ROM boot executable"
boot_file=${BASH_REMATCH[2]//\\//}

# Create a new ISO with the updated executable/boot file
xorriso -abort_on FAILURE -indev "$source_iso" -outdev "$tmp" \
  -rockridge off -map "$executable" "/$boot_file" -commit -end
mv -f -- "$tmp" "$output_iso"
PSX_PACK_ISO

# Generate startup wrapper in the runtime directory
cat > "$work/result/runtime/startup.c" <<'PSX_STARTUP'
#include <stdint.h>

extern unsigned char __heap_start[];
extern unsigned char __stack_start[];
extern void InitHeap(unsigned long *base, unsigned long size);
extern int __real_main(void);

int __wrap_main(void) {
  uintptr_t heap_start = (uintptr_t)__heap_start;
  uintptr_t heap_end = (uintptr_t)__stack_start - 0x1000;

  InitHeap((unsigned long *)heap_start, heap_end - heap_start);
  return __real_main();
}
PSX_STARTUP

# Set executable permissions for the generated tools
chmod 755 "$work/result/bin/psx-gcc" "$work/result/bin/pack-iso.sh"

# Build the psyq-obj-parser tool from the pcsx-redux repository
# and copy it to the bin directory
redux=$work/pcsx-redux
c++ -std=c++20 -O2 -DFMT_HEADER_ONLY \
  -I"$redux/src" -I"$redux/third_party" -I"$redux/third_party/ELFIO" \
  -I"$redux/third_party/fmt/include" \
  "$redux/tools/psyq-obj-parser/psyq-obj-parser.cc" "$redux/src/support/file.cc" \
  -lz -o "$work/result/bin/psyq-obj-parser"

# Build the psyqdump tool from the psyq2elf repository
# and install it in the bin directory
make -C "$work/psyq2elf" psyqdump
install -m 755 "$work/psyq2elf/psyqdump" "$work/result/bin/"

# Create symlinks for the Psy-Q SDK headers in the include directory
shopt -s globstar
for path in "$sdk/include"/**/*; do
  [[ -f "$path" ]] || continue
  relative=${path#"$sdk/include/"}
  for header_name in "$relative" "${relative,,}"; do
    target="$work/result/include/$header_name"
    mkdir -p -- "${target%/*}"
    if ! ln -sn -- "$path" "$target" 2>/dev/null; then
      [[ -L "$target" && "$target" -ef "$path" ]] ||
        die "SDK header name collision: $target"
    fi
  done
done
shopt -u globstar

# Convert the Psy-Q libraries to standard static libraries (.a) 
# using psyqdump and psyq-obj-parser
libraries=(LIBAPI LIBC LIBC2 LIBCARD LIBCD LIBCOMB LIBETC LIBGPU LIBGS LIBGTE
           LIBGUN LIBHMD LIBMATH LIBMCRD LIBMCX LIBPAD LIBPRESS LIBSIO LIBSND
           LIBSPU LIBTAP)
for lib in "${libraries[@]}"; do
  input=$sdk/lib/$lib.LIB
  # make sure the input library exists
  [[ -f "$input" ]] || die "Missing Psy-Q library: $input"
  # create directories for extracted objects and converted object files
  mkdir -p "$work/objects/$lib" "$work/converted/$lib"
  # extract all .OBJ files from the Psy-Q .LIB file using psyqdump
  "$work/result/bin/psyqdump" "$input" "$work/objects/$lib"
  # get the list of extracted .OBJ files, and ensure they are not empty
  objects=("$work/objects/$lib/"*.OBJ)
  ((${#objects[@]})) || die "No objects extracted from $input"
  # convert each .OBJ file to an .o object file using psyq-obj-parser
  # and log the results to conversion.log; abort on failure
  for object in "${objects[@]}"; do
    name_obj=$(basename "$object" .OBJ)
    "$work/result/bin/psyq-obj-parser" "$object" -o \
      "$work/converted/$lib/$name_obj.o" > "$work/conversion.log" 2>&1 || {
        echo "Failed to convert $lib/$name_obj.OBJ:" >&2
        cat "$work/conversion.log" >&2
        exit 1
      }
  done
  # create the final static library .a archive from the converted .o files
  "${prefix}-ar" rcs "$work/result/lib/${lib,,}.a" "$work/converted/$lib/"*.o
  echo "Converted $lib (${#objects[@]} objects)"
done

# Install linker scripts and license files into the ld directory
install -m 644 "$work/nugget/nooverlay.ld" "$work/nugget/ps-exe.ld" "$work/result/ld/"
install -m 644 "$work/nugget/LICENSE" "$work/result/ld/NUGGET-LICENSE"

# The Psy-Q object files for startup (ex 2MBYTE.obj) cannot be converted
# using psyq-obj-parser because they are crt0 object files specific
# to the psx platform; install the crt0 assemblies provided by nugget instead
# (which also require the hardware headers hwregs.inc)
install -m 644 "$work/nugget/common/crt0/crt0.s" "$work/result/runtime/common/crt0/"
install -m 644 "$work/nugget/common/hardware/hwregs.inc" "$work/result/runtime/common/hardware/"

# Build the crt0 object file and include it in the lib directory
# (psx-gcc will automatically link crt0.o)
flags=(-march=r3000 -mabi=32 -EL -msoft-float -mno-abicalls -fno-pic 
       -G0 -ffreestanding -fno-stack-protector)
"$work/result/bin/mips-gcc" "${flags[@]}" -I"$work/result/runtime" \
  -c "$work/result/runtime/common/crt0/crt0.s" -o "$work/result/lib/crt0.o"

# Save the toolchain environment variables for later use
printf 'PSYQ_SDK=%q\nCROSS_PREFIX=%q\n' "$sdk" "$prefix" > "$work/result/toolchain.env"

# Prepare the final output directory;
# make sure that none of the output directories already exist
mkdir -p "$parent/$name"
check_output_clean "$parent/$name" "Output appeared during setup"
# copy the toolchain components/directories to the final output directory
for entry in "${entries[@]}"; do
  mv -T -- "$work/result/$entry" "$parent/$name/$entry"
done

# Print a message indicating the toolchain has been prepared
echo "Toolchain prepared at $parent/$name"
