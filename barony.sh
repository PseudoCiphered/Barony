#!/usr/bin/env bash
#===============================================================================
#  barony.sh — Barony dependency installer, builder & verifier
#-------------------------------------------------------------------------------
#  Automates the full clean-room investigation procedure:
#    * environment detection (OS, arch, RAM, disk, sudo, existing toolchain)
#    * dependency planning + installation (Fedora/Debian/Ubuntu, dnf or apt)
#    * third-party provisioning:
#        - SDL2_net cross-built for mingw64 (no distro package exists)
#        - Debian/Ubuntu: full mingw64 dep chain cross-built (no mingw lib
#          packages exist there either — SDL2, SDL2_image, SDL2_ttf, physfs,
#          GLEW, freetype, libpng)
#        - RapidJSON header isolation (prevents host-header leakage)
#        - optional FMOD Studio API provisioning (--fmod-dir)
#    * native Linux build and/or Windows x86-64 MinGW-w64 cross-build
#    * artifact validation (ELF/PE, ldd closure, DLL bundling) + Wine check
#
#  Usage:  barony.sh <command> [options]
#  See:    barony.sh --help
#-------------------------------------------------------------------------------
#  Reference environments: Fedora Linux 45 (Server) and Debian GNU/Linux 13.
#  Evidence: /work/reports/BUILD_INVESTIGATION_REPORT.md (investigation VM).
#===============================================================================

set -eE -o pipefail

VERSION="1.3.0"
SCRIPT_NAME="$(basename "$0")"
CURRENT_STEP="startup"

# color variables (empty until setup_colors; safe under plain set -eE)
BOLD="" DIM="" RESET="" RED="" GREEN="" YELLOW="" BLUE="" CYAN="" MAGENTA=""

#──────────────────────────────── defaults ─────────────────────────────────────
WORK_DIR="/work"
SOURCE_DIR=""            # resolved to $WORK_DIR/source/Barony-master
SOURCE_ZIP=""
TARGET="both"            # linux | windows | both
JOBS=""                  # resolved from RAM/nproc if empty
WITH_FMOD="auto"         # auto | on | off
FMOD_DIR=""              # FMOD Studio API root (contains api/core/...)
FMOD_TOOLS_DIR=""        # dir containing fmod64_def.py + fmod_compat.cpp
WITH_VALIDATION=0        # also install wine/xvfb/xwininfo
DRY_RUN=0
ASSUME_YES=0
FORCE_WIZARD=0
LOG_FILE=""
NO_COLOR_FLAG=0
BUILD_LINUX_DIR=""
BUILD_WINDOWS_DIR=""

MINGW_SYSROOT="/usr/x86_64-w64-mingw32/sys-root/mingw"   # overridden per distro
MINGW_TOOLCHAIN="/usr/share/mingw/toolchain-mingw64.cmake"
MINGW_DEPS_PREFIX=""      # debian family: cross-built mingw deps ($DEPS_DIR/mingw64)
SDL2NET_VERSION="2.4.0"
# upstream mingw64 cross-build pins (Debian/Ubuntu have no mingw lib packages)
SDL2_VERSION="2.32.10"
SDL2IMAGE_VERSION="2.8.8"
SDL2TTF_VERSION="2.24.0"
FREETYPE_VERSION="2.13.3"
LIBPNG_VERSION="1.6.44"
PHYSFS_VERSION="3.2.0"
GLEW_VERSION="2.2.0"

OS_FAMILY=""              # fedora | debian — set by set_distro()
PKG_MGR=""                # dnf | apt-get  — set by set_distro()

#──────────────────────────────── package groups ───────────────────────────────
# defaults = fedora; set_distro() reassigns per family
PKGS_BASE=(gcc-c++ make cmake git python3 file diffutils cpio curl unzip)
PKGS_LINUX=(sdl2-compat-devel SDL2_image-devel SDL2_net-devel SDL2_ttf-devel
            libpng-devel zlib-ng-compat-devel physfs-devel rapidjson-devel
            mesa-libGL-devel)
PKGS_MINGW=(mingw64-gcc-c++ mingw64-binutils mingw64-sdl2-compat
            mingw64-SDL2_image mingw64-SDL2_ttf mingw64-physfs mingw64-glew
            mingw64-zlib)
PKGS_VALIDATION=(wine xorg-x11-server-Xvfb xwininfo)

# Windows runtime DLLs that ship with the OS (never bundled)
SYSTEM_DLLS_RE='^(kernel32|user32|msvcrt|gdi32|shell32|advapi32|ws2_32|wsock32|iphlpapi|opengl32|ole32|oleaut32|setupapi|version|imm32|winmm|shlwapi|crypt32|dnsapi|ntdll|psapi|winspool|secur32|ncrypt|userenv|cfgmgr32|wininet|gdiplus|msimg32|dwmmapi|comdlg32|comctl32|rpcrt4|oleacc|uxtheme|dwmapi|mfplat|mfreadwrite|mfuuid|mmdevapi|dsound|xinput1_3|xinput1_4|xinput9_1_0|d3d9|d3d11|dbghelp|hid|fltlib).dll$'

#──────────────────────────────── usage ────────────────────────────────────────
usage() {
  cat <<EOF
${BOLD}${CYAN}${SCRIPT_NAME}${RESET} v${VERSION} — Barony dependency installer & builder

${BOLD}USAGE${RESET}
  ${SCRIPT_NAME}                       ${DIM}# no arguments -> interactive setup wizard${RESET}
  ${SCRIPT_NAME} -i [options]          ${DIM}# force the wizard even with a command${RESET}
  ${SCRIPT_NAME} <command> [options]

${BOLD}COMMANDS${RESET}
  doctor        Detect environment and verify dependency state (no changes)
  plan          Show the full installation plan (alias: install --dry-run)
  install       Detect, plan, confirm, and provision everything
  build         Configure + build (use --target to choose)
  all           install + build + verify
  verify        Validate artifacts, formats, and runtime dependencies

  With no command, the ${BOLD}setup wizard${RESET} asks for every setting
  (workspace, source, target, jobs, FMOD, validation extras, dry-run/yes)
  and offers two modes: ${BOLD}doctor${RESET} (detect + verify, no changes)
  or ${BOLD}all${RESET} (full configure and install: provision, build, verify).
  Options given on the command line are kept and marked (flag).

${BOLD}OPTIONS${RESET}
  --target T            linux | windows | both          (default: both)
  --work-dir DIR        workspace root                  (default: /work)
  --source DIR          extracted Barony tree           (default: <work>/source/Barony-master)
  --source-zip FILE     Barony ZIP to extract if source missing
  --jobs N              parallel make jobs              (default: RAM-aware, ~4)
  --with-fmod MODE      auto | on | off                 (default: auto)
  --fmod-dir DIR        FMOD Studio API root (api/core/...) — enables FMOD
  --fmod-tools-dir DIR  dir with fmod64_def.py + fmod_compat.cpp (missing
                        upstream; copied into source tools/ when given)
  --with-validation     also install wine, Xvfb, xwininfo
  --build-linux-dir D   override native build directory
  --build-windows-dir D override Windows build directory
  --dry-run             show plan/commands, change nothing
  --yes                 skip confirmation prompts
  -i, --interactive     force the setup wizard
  --log-file PATH       session log                     (default: <work>/logs/...)
  --no-color            disable ANSI coloring
  -h, --help            this help
  -V, --version         version

${BOLD}NOTES${RESET}
  * Supported distributions: Fedora (tested: 45) and Debian/Ubuntu (tested:
    Debian 13; Ubuntu 22.04+ via the debian family). The package manager
    (dnf/apt), package names and mingw64 layout are auto-detected.
  * Debian/Ubuntu ship no mingw builds of the SDL2 family, physfs or glew —
    those are cross-built from upstream tarballs into
    <work>/source/deps/mingw64/ during the install step (Windows target).
  * CMake >= 4 requires -DCMAKE_POLICY_VERSION_MINIMUM=3.5 (project declares
    cmake_minimum_required 3.0). The script passes it automatically.
  * Windows link uses -Wl,--allow-multiple-definition to work around the
    project's duplicate SDL2main linkage (see report §F.5).
  * FMOD: no distro package; needs an fmod.com account download. Windows FMOD
    additionally needs tools/fmod64_def.py + tools/fmod_compat.cpp which are
    MISSING from the current source snapshot (--fmod-tools-dir or fallback).
  * No destructive cleanup is performed anywhere; all steps are idempotent.

${BOLD}EXIT CODES${RESET}
  0 success | 1 runtime failure | 2 usage error | 3 unsupported environment
EOF
}

#──────────────────────────────── color setup ──────────────────────────────────
setup_colors() {
  if [[ $NO_COLOR_FLAG -eq 1 || -n "${NO_COLOR:-}" ]] || [[ "${TERM:-}" == "dumb" ]]; then
    BOLD="" DIM="" RESET="" RED="" GREEN="" YELLOW="" BLUE="" CYAN="" MAGENTA=""
    return
  fi
  if [[ -t 1 ]]; then
    BOLD=$'\e[1m'; DIM=$'\e[2m'; RESET=$'\e[0m'
    RED=$'\e[1;31m'; GREEN=$'\e[1;32m'; YELLOW=$'\e[1;33m'
    BLUE=$'\e[1;34m'; CYAN=$'\e[1;36m'; MAGENTA=$'\e[1;35m'
  else
    BOLD="" DIM="" RESET="" RED="" GREEN="" YELLOW="" BLUE="" CYAN="" MAGENTA=""
  fi
}

#──────────────────────────────── UI primitives ────────────────────────────────
TTY_FD=1
open_tty() {
  # /dev/tty may exist as a node yet be unopenable (no controlling terminal,
  # e.g. non-tty SSH session) — probe with a subshell first.
  if ( : >"/dev/tty" ) 2>/dev/null; then
    exec 3>"/dev/tty" && TTY_FD=3 || TTY_FD=1
  fi
}

hr()    { printf '%s\n' "${DIM}────────────────────────────────────────────────────────────────────────────${RESET}" >&"$TTY_FD"; }
hdr()   { printf '\n%s\n' "${BOLD}${CYAN}▌ $*${RESET}" >&"$TTY_FD"; hr; }
subhdr(){ printf '\n  %s%s%s\n' "${BOLD}${MAGENTA}" "$*" "${RESET}" >&"$TTY_FD"; }
info()  { printf '  %s%s%s %s\n' "${BLUE}" "ℹ" "${RESET}" "$*" >&"$TTY_FD"; }
ok()    { printf '  %s%s%s %s\n' "${GREEN}" "✔" "${RESET}" "$*" >&"$TTY_FD"; }
warn()  { printf '  %s%s%s %s\n' "${YELLOW}" "⚠" "${RESET}" "$*" >&"$TTY_FD"; }
bad()   { printf '  %s%s%s %s\n' "${RED}" "✖" "${RESET}" "$*" >&"$TTY_FD"; }
die()   { bad "$*"; printf '\n'; exit 1; }
die_env() { bad "$*"; printf '\n'; exit 3; }
kv()    { printf '  %-26s %s\n' "${DIM}$1${RESET}" "$2" >&"$TTY_FD"; }
log()   { printf '%s\n' "$*" >>"$LOG_FILE" 2>/dev/null || true; }

#──────────────────────────────── spinner ──────────────────────────────────────
SPINNER_PID=""
spinner_start() {
  [[ $DRY_RUN -eq 1 ]] && { SPINNER_MSG="$1"; return; }
  SPINNER_MSG="$1"
  local frames=('⠋' '⠙' '⠹' '⠸' '⠼' '⠴' '⠦' '⠧' '⠇' '⠏')
  (
    local i=0
    while :; do
      printf '\r  %s%s %s' "${CYAN}" "${frames[i % ${#frames[@]}]}" "${SPINNER_MSG}${RESET}" >&"$TTY_FD"
      i=$((i+1)); sleep 0.12
    done
  ) &
  SPINNER_PID=$!
}
spinner_stop() {
  local final="${1:-}"
  if [[ -n "$SPINNER_PID" ]]; then
    kill "$SPINNER_PID" 2>/dev/null; wait "$SPINNER_PID" 2>/dev/null || true
    SPINNER_PID=""
    printf '\r\033[K' >&"$TTY_FD"
  fi
  [[ -n "$final" ]] && printf '%s\n' "$final" >&"$TTY_FD"
}

#──────────────────────────────── progress bar ─────────────────────────────────
BAR_WIDTH=36
_blocks() { # $1 = char, $2 = count
  local ch="$1" n="$2" s="" i
  for ((i = 0; i < n; i++)); do s+="$ch"; done
  printf '%s' "$s"
}
render_bar() {  # $1 = percent (int 0-100), $2 = label
  local pct=$1 label="${2:-}" filled empty
  (( pct > 100 )) && pct=100; (( pct < 0 )) && pct=0
  filled=$(( pct * BAR_WIDTH / 100 )); empty=$(( BAR_WIDTH - filled ))
  printf '\r  %s%s%s %3d%%  %s\033[K' \
    "$GREEN" "$(_blocks '█' "$filled")" "${DIM}$(_blocks '░' "$empty")${RESET}" \
    "$pct" "$label" >&"$TTY_FD"
}

#──────────────────────────────── helpers ──────────────────────────────────────
have() { command -v "$1" >/dev/null 2>&1; }
pkg_installed() {
  if [[ "$PKG_MGR" == "apt-get" ]]; then
    dpkg-query -W -f='${Status}' "$1" 2>/dev/null | grep -q '^install ok installed'
  else
    rpm -q "$1" >/dev/null 2>&1
  fi
}
human() {  # KiB -> human
  awk -v k="$1" 'BEGIN{ v=k; u="Ki"; for(i=0;i<4;i++){ if(v>=1024){v/=1024;u=(u=="Ki"?"Mi":"Gi")} } printf "%.1f %s", v, u }'
}

#── interactive question helpers ───────────────────────────────────────────────
SET_FLAGS=()                 # names of options given explicitly on the CLI
has_set() { local s; for s in "${SET_FLAGS[@]:-}"; do [[ "$s" == "$1" ]] && return 0; done; return 1; }
mark_set() { SET_FLAGS+=("$1"); }

ANSWER=""
ask_var() {  # $1=question  $2=suggestion (may be empty) -> sets ANSWER
  local q="$1" sugg="${2:-}" ans
  printf '  %s' "$q" >&"$TTY_FD"
  [[ -n "$sugg" ]] && printf ' %s[%s]%s' "${DIM}" "$sugg" "${RESET}" >&"$TTY_FD"
  printf ': ' >&"$TTY_FD"
  if ( : >"/dev/tty" ) 2>/dev/null; then IFS= read -r ans </dev/tty || ans=""; else IFS= read -r ans || ans=""; fi
  printf '\n' >&"$TTY_FD"
  ANSWER="${ans:-$sugg}"
}

ask_choice() {  # $1=question  $2=default key ; then "key|label" pairs -> sets ANSWER (key)
  local q="$1" def="$2"; shift 2
  local opt key n=0
  printf '\n  %s%s%s\n' "$BOLD" "$q" "$RESET" >&"$TTY_FD"
  for opt in "$@"; do
    n=$((n+1)); key="${opt%%|*}"
    printf '    %s%d)%s %s\n' "${CYAN}" "$n" "$RESET" "${opt#*|}" >&"$TTY_FD"
  done
  ask_var "Selection (number or key)" "$def"
  local mapped="" n2=0
  for opt in "$@"; do
    n2=$((n2+1)); key="${opt%%|*}"
    if [[ "$ANSWER" == "$n2" || "$ANSWER" == "$key" ]]; then mapped="$key"; fi
  done
  [[ -z "$mapped" ]] && { warn "unrecognized choice '$ANSWER' — using '$def'"; mapped="$def"; }
  ANSWER="$mapped"
}

ask_flag() {  # $1=question (yes/no) -> sets ANSWER to y/n
  ask_var "$1 ${DIM}[y/N]${RESET}" ""
  ANSWER="${ANSWER,,}"
  [[ "$ANSWER" == y* ]] && ANSWER="y" || ANSWER="n"
}

recompute_paths() {
  DEPS_DIR="$(dirname "$SOURCE_DIR")/deps"
  DEPS_SRC_DIR="$WORK_DIR/deps-src"
  ARTIFACTS_DIR="$WORK_DIR/artifacts"
  LOGS_DIR="$WORK_DIR/logs"
  # build dirs follow the workspace unless pinned explicitly via flags
  # (the wizard can change WORK_DIR after parse_args already ran)
  if ! has_set build_dirs; then
    BUILD_LINUX_DIR="$WORK_DIR/build-linux"
    BUILD_WINDOWS_DIR="$WORK_DIR/build-windows"
  fi
  # debian-family mingw paths live under deps/ (toolchain file is generated there)
  if [[ "$OS_FAMILY" == "debian" ]]; then
    MINGW_DEPS_PREFIX="$DEPS_DIR/mingw64"
    MINGW_TOOLCHAIN="$DEPS_DIR/toolchain-mingw64.cmake"
  fi
}

#──────────────────────────────── distro abstraction ───────────────────────────
# Sets OS_FAMILY (fedora|debian), PKG_MGR (dnf|apt-get), the PKGS_* groups and
# the mingw sysroot/toolchain locations. Safe to call repeatedly.
set_distro() {
  local id="" like=""
  if [[ -r /etc/os-release ]]; then
    id="$(. /etc/os-release; echo "${ID:-}")"
    like="$(. /etc/os-release; echo "${ID_LIKE:-}")"
  fi
  OS_FAMILY=""
  case "$id" in
    fedora)       OS_FAMILY="fedora" ;;
    debian|ubuntu) OS_FAMILY="debian" ;;
    *) case " $like " in
         *" fedora "*) OS_FAMILY="fedora" ;;
         *" debian "*) OS_FAMILY="debian" ;;
       esac ;;
  esac
  case "$OS_FAMILY" in
    fedora)
      PKG_MGR="dnf"
      PKGS_BASE=(gcc-c++ make cmake git python3 file diffutils cpio curl unzip)
      PKGS_LINUX=(sdl2-compat-devel SDL2_image-devel SDL2_net-devel SDL2_ttf-devel
                  libpng-devel zlib-ng-compat-devel physfs-devel rapidjson-devel
                  mesa-libGL-devel)
      PKGS_MINGW=(mingw64-gcc-c++ mingw64-binutils mingw64-sdl2-compat
                  mingw64-SDL2_image mingw64-SDL2_ttf mingw64-physfs mingw64-glew
                  mingw64-zlib)
      PKGS_VALIDATION=(wine xorg-x11-server-Xvfb xwininfo)
      MINGW_SYSROOT="/usr/x86_64-w64-mingw32/sys-root/mingw"
      MINGW_TOOLCHAIN="/usr/share/mingw/toolchain-mingw64.cmake"
      MINGW_DEPS_PREFIX=""
      ;;
    debian)
      PKG_MGR="apt-get"
      PKGS_BASE=(build-essential cmake git python3 file diffutils cpio curl unzip)
      # libglu1-mesa-dev: main.hpp includes <GL/glu.h> unconditionally on
      # linux+windows (no glu* calls — header only); libgl1-mesa-dev lacks it
      PKGS_LINUX=(libsdl2-dev libsdl2-image-dev libsdl2-net-dev libsdl2-ttf-dev
                  libpng-dev zlib1g-dev libphysfs-dev rapidjson-dev
                  libgl1-mesa-dev libglu1-mesa-dev)
      # toolchain only — Debian ships no mingw builds of the SDL2 family,
      # physfs or glew; those are cross-built into $MINGW_DEPS_PREFIX
      PKGS_MINGW=(gcc-mingw-w64-x86-64 g++-mingw-w64-x86-64
                  binutils-mingw-w64-x86-64 libz-mingw-w64-dev)
      PKGS_VALIDATION=(wine xvfb x11-utils)
      MINGW_SYSROOT="/usr/x86_64-w64-mingw32"
      MINGW_DEPS_PREFIX="$DEPS_DIR/mingw64"
      MINGW_TOOLCHAIN="$DEPS_DIR/toolchain-mingw64.cmake"
      ;;
  esac
}
ask_yn() {  # $1 = question
  local ans="y"
  if [[ $ASSUME_YES -eq 1 || $DRY_RUN -eq 1 ]]; then return 0; fi
  printf '  %s%s%s ' "${BOLD}${YELLOW}" "$1 [y/N]" "${RESET}" >&"$TTY_FD"
  if ( : >"/dev/tty" ) 2>/dev/null; then read -r ans </dev/tty || ans="n"; else read -r ans || ans="n"; fi
  [[ "$ans" == [yY]* ]]
}
run_sudo() { if [[ "$(id -u)" -eq 0 ]]; then "$@"; else sudo "$@"; fi; }

ensure_sudo() {
  [[ $DRY_RUN -eq 1 ]] && return 0
  [[ "$(id -u)" -eq 0 ]] && return 0
  sudo -nv >/dev/null 2>&1 && return 0
  info "sudo authorization required for package installation"
  # interactive/pty: sudo prompts on the terminal
  if sudo -v >/dev/null 2>&1; then return 0; fi
  # piped stdin (no tty): read the password from stdin
  if sudo -S -v >/dev/null 2>&1; then return 0; fi
  die_env "sudo needs a password but no terminal/stdin is available.
     Run with a TTY (ssh -t), as root, or pre-authenticate with 'sudo -v'."
}

#──────────────────────────────── arg parsing ──────────────────────────────────
# require a value for the current option; exit 2 (usage error) if missing
optval() { [[ $# -ge 2 ]] || { printf '%s' "${RED}Option $1 needs a value${RESET}\n\n" >&2; usage >&2; exit 2; }; }

parse_args() {
  local cmd=""
  while [[ $# -gt 0 ]]; do
    case "$1" in
      doctor|plan|install|build|all|verify) cmd="$1"; shift ;;
      --target)           optval "$@"; TARGET="$2"; mark_set target; shift 2 ;;
      --work-dir)         optval "$@"; WORK_DIR="$2"; mark_set work_dir; shift 2 ;;
      --source)           optval "$@"; SOURCE_DIR="$2"; mark_set source; shift 2 ;;
      --source-zip)       optval "$@"; SOURCE_ZIP="$2"; mark_set source_zip; shift 2 ;;
      --jobs)             optval "$@"; JOBS="$2"; mark_set jobs; shift 2 ;;
      --with-fmod)        optval "$@"; WITH_FMOD="$2"; mark_set fmod; shift 2 ;;
      --fmod-dir)         optval "$@"; FMOD_DIR="$2"; WITH_FMOD="on"; mark_set fmod; shift 2 ;;
      --fmod-tools-dir)   optval "$@"; FMOD_TOOLS_DIR="$2"; mark_set fmod_tools; shift 2 ;;
      --with-validation)  WITH_VALIDATION=1; mark_set validation; shift ;;
      --build-linux-dir)   optval "$@"; BUILD_LINUX_DIR="$2"; mark_set build_dirs; shift 2 ;;
      --build-windows-dir) optval "$@"; BUILD_WINDOWS_DIR="$2"; mark_set build_dirs; shift 2 ;;
      --dry-run)          DRY_RUN=1; mark_set dry_run; shift ;;
      --yes|-y)           ASSUME_YES=1; mark_set yes; shift ;;
      --log-file)         optval "$@"; LOG_FILE="$2"; mark_set log_file; shift 2 ;;
      --no-color)         NO_COLOR_FLAG=1; shift ;;
      -i|--interactive|--wizard) FORCE_WIZARD=1; shift ;;
      -h|--help)          setup_colors; usage; exit 0 ;;
      -V|--version)       setup_colors; echo "${SCRIPT_NAME} ${VERSION}"; exit 0 ;;
      *) printf '%s' "${RED}Unknown option:${RESET} $1\n\n" >&2; usage >&2; exit 2 ;;
    esac
  done
  COMMAND="$cmd"   # may be empty -> interactive wizard
  if [[ -n "$JOBS" && ! "$JOBS" =~ ^[1-9][0-9]*$ ]]; then bad "invalid --jobs: $JOBS"; exit 2; fi
  case "$WITH_FMOD" in auto|on|off) ;; *) bad "invalid --with-fmod: $WITH_FMOD"; exit 2 ;; esac
  [[ -z "$SOURCE_DIR" ]] && SOURCE_DIR="$WORK_DIR/source/Barony-master"
  recompute_paths
  case "$TARGET" in linux|windows|both) ;; *) bad "invalid --target: $TARGET"; exit 2 ;; esac
}

#──────────────────────────────── setup wizard ─────────────────────────────────
wizard() {
  hdr "Barony setup wizard"
  info "Every setting is asked. Press ${BOLD}Enter${RESET} to accept a ${DIM}[suggestion]${RESET}."
  info "Settings already passed as flags are kept and marked ${DIM}(flag)${RESET}."

  #── 1. command ───────────────────────────────────────────────────────────────
  if [[ -z "$COMMAND" ]]; then
    ask_choice "What do you want to do?" doctor \
      "doctor|detect environment + verify dependencies (no changes)" \
      "all|full configure and install (provision dependencies, build, verify)"
    COMMAND="$ANSWER"
  fi

  #── 2. workspace ─────────────────────────────────────────────────────────────
  if has_set work_dir; then
    info "workspace: $WORK_DIR (flag)"
  else
    local ws_sugg="/work"
    [[ -d /work && -w /work ]] || ws_sugg="$HOME/barony-work"
    ask_var "Workspace directory" "$ws_sugg"
    WORK_DIR="$ANSWER"
  fi
  # re-derive the default source location from the (possibly new) workspace
  has_set source || SOURCE_DIR="$WORK_DIR/source/Barony-master"

  # doctor is read-only and only uses the workspace: it anchors the source/deps
  # provisioning probes and the log file. Everything below (source zip, target,
  # jobs, FMOD, extras, dry-run/yes) feeds install/build only — skip it.
  if [[ "$COMMAND" == "doctor" ]]; then
    hdr "Configuration"
    kv "command"    "doctor"
    kv "workspace"  "$WORK_DIR"
    kv "source"     "$SOURCE_DIR"
    return 0
  fi

  #── 3. source ────────────────────────────────────────────────────────────────
  if has_set source || has_set source_zip; then
    info "source: $SOURCE_DIR$([[ -n "$SOURCE_ZIP" ]] && echo " (zip: $SOURCE_ZIP)") (flag)"
  else
    local zip_sugg=""
    if [[ ! -f "$WORK_DIR/source/Barony-master/CMakeLists.txt" ]]; then
      zip_sugg=$(ls "$HOME/Barony-master.zip" "$WORK_DIR"/incoming/*.zip 2>/dev/null | head -1 || true)
    fi
    ask_var "Barony source ZIP to extract (blank if the source tree already exists)" "$zip_sugg"
    [[ -n "$ANSWER" ]] && SOURCE_ZIP="$ANSWER"
    ask_var "Source tree directory" "$WORK_DIR/source/Barony-master"
    SOURCE_DIR="$ANSWER"
    recompute_paths
  fi

  #── 4. target ────────────────────────────────────────────────────────────────
  if has_set target; then
    info "target: $TARGET (flag)"
  else
    ask_choice "Build target?" both \
      "linux|native Linux binary" \
      "windows|Windows x86-64 (MinGW-w64 cross-compilation)" \
      "both|both (Linux first, then Windows)"
    TARGET="$ANSWER"
  fi

  #── 5. jobs ──────────────────────────────────────────────────────────────────
  if has_set jobs; then
    info "jobs: $JOBS (flag)"
  else
    local ram_i sugg_jobs
    ram_i=$(awk '/^MemTotal:/{printf "%d", $2/1048576}' /proc/meminfo)
    sugg_jobs=$(( ram_i < 4 ? ram_i : 4 )); (( sugg_jobs < 1 )) && sugg_jobs=1
    (( sugg_jobs > $(nproc) )) && sugg_jobs=$(nproc)
    ask_var "Parallel make jobs" "$sugg_jobs"
    JOBS="$ANSWER"
  fi

  #── 6. FMOD ──────────────────────────────────────────────────────────────────
  if has_set fmod; then
    info "FMOD: $WITH_FMOD${FMOD_DIR:+ ($FMOD_DIR)} (flag)"
  else
    ask_choice "FMOD sound engine? (no distro package; needs an fmod.com account download)" off \
      "off|disabled (-DFMOD_ENABLED=OFF)" \
      "dir|provide an FMOD Studio API directory"
    if [[ "$ANSWER" == "dir" ]]; then
      while :; do
        ask_var "FMOD Studio API root (contains api/core/...)" "${FMOD_DIR:-}"
        FMOD_DIR="$ANSWER"
        if [[ -f "$FMOD_DIR/api/core/inc/fmod.hpp" ]]; then WITH_FMOD="on"; break; fi
        bad "no api/core/inc/fmod.hpp under that directory"
        ask_flag "Try another directory?"
        [[ "$ANSWER" == "y" ]] || { WITH_FMOD="off"; FMOD_DIR=""; break; }
      done
      if [[ "$WITH_FMOD" == "on" && "$TARGET" != "linux" ]]; then
        printf '\n' >&"$TTY_FD"
        info "Windows FMOD additionally needs tools/fmod64_def.py + tools/fmod_compat.cpp,"
        info "which are missing from the current source snapshot."
        if [[ ! -f "$SOURCE_DIR/tools/fmod64_def.py" ]]; then
          if has_set fmod_tools; then
            info "fmod tools dir: $FMOD_TOOLS_DIR (flag)"
          else
            ask_var "Directory with fmod64_def.py + fmod_compat.cpp (blank to skip; Windows FMOD then falls back to OFF)" "${FMOD_TOOLS_DIR:-}"
            FMOD_TOOLS_DIR="$ANSWER"
          fi
        fi
      fi
    else
      WITH_FMOD="off"
    fi
  fi

  #── 7. validation extras ─────────────────────────────────────────────────────
  if has_set validation; then
    info "validation extras: $([[ $WITH_VALIDATION -eq 1 ]] && echo yes || echo no) (flag)"
  else
    ask_flag "Also install validation extras (wine, Xvfb, xwininfo)?"
    [[ "$ANSWER" == "y" ]] && WITH_VALIDATION=1
  fi

  #── 8. mode ──────────────────────────────────────────────────────────────────
  if has_set dry_run; then
    info "dry run: yes (flag)"
  else
    ask_flag "Dry run (show plan/commands, change nothing)?"
    [[ "$ANSWER" == "y" ]] && DRY_RUN=1
  fi
  if has_set yes; then
    info "skip confirmations: yes (flag)"
  else
    ask_flag "Skip further confirmations (--yes)?"
    [[ "$ANSWER" == "y" ]] && ASSUME_YES=1
  fi

  #── summary ──────────────────────────────────────────────────────────────────
  hdr "Configuration"
  kv "command"    "$COMMAND"
  kv "workspace"  "$WORK_DIR"
  kv "source"     "$SOURCE_DIR"
  [[ -n "$SOURCE_ZIP" ]] && kv "source zip" "$SOURCE_ZIP"
  kv "target"     "$TARGET"
  kv "jobs"       "$JOBS"
  kv "fmod"       "$WITH_FMOD${FMOD_DIR:+ ($FMOD_DIR)}${FMOD_TOOLS_DIR:+ tools:$FMOD_TOOLS_DIR}"
  kv "validation" "$([[ $WITH_VALIDATION -eq 1 ]] && echo yes || echo no)"
  kv "dry run"    "$([[ $DRY_RUN -eq 1 ]] && echo yes || echo no)"
  kv "auto-yes"   "$([[ $ASSUME_YES -eq 1 ]] && echo yes || echo no)"

  if [[ $DRY_RUN -eq 1 || $ASSUME_YES -eq 1 ]]; then
    printf '\n' >&"$TTY_FD"; info "proceeding (dry-run/auto-yes)"
  else
    printf '\n' >&"$TTY_FD"
    ask_yn "Proceed with '$COMMAND'?" || { info "aborted"; exit 0; }
  fi
}

#──────────────────────────────── detection ────────────────────────────────────
# globals filled: OS_ID OS_NAME OS_VER ARCH RAM_GIB RAM_KIB DISK_FREE_KIB
#                 NPROC SUDO_OK KERNEL
declare -a ENV_WARNINGS=()

detect_env() {
  CURRENT_STEP="environment detection"
  OS_ID=""; OS_NAME="unknown"; OS_VER="0"; ARCH="$(uname -m)"; KERNEL="$(uname -r)"
  if [[ -r /etc/os-release ]]; then
    . /etc/os-release
    OS_ID="${ID:-}"; OS_NAME="${PRETTY_NAME:-$ID}"; OS_VER="${VERSION_ID:-0}"
  fi
  RAM_KIB=$(awk '/^MemTotal:/{print $2}' /proc/meminfo)
  RAM_GIB=$(awk '/^MemTotal:/{printf "%.1f", $2/1048576}' /proc/meminfo)
  DISK_FREE_KIB=$(df -Pk "$WORK_DIR" 2>/dev/null | awk 'NR==2{print $4}' || df -Pk / | awk 'NR==2{print $4}')
  NPROC=$(nproc)
  if [[ "$(id -u)" -eq 0 ]]; then SUDO_OK="root"; elif sudo -nv >/dev/null 2>&1; then SUDO_OK="cached"; else SUDO_OK="password"; fi

  subhdr "Environment"
  kv "Distribution"  "$OS_NAME"
  kv "Kernel"        "$KERNEL"
  kv "Architecture"  "$ARCH"
  kv "CPUs"          "$NPROC"
  kv "Memory"        "$(human "$RAM_KIB") RAM"
  kv "Disk free"     "$(human "$DISK_FREE_KIB") ($WORK_DIR or /)"
  kv "User"          "$(id -un) (uid $(id -u))"
  kv "sudo"          "$SUDO_OK"
  kv "Workspace"     "$WORK_DIR"

  # workspace writability
  if [[ ! -d "$WORK_DIR" ]]; then
    ENV_WARNINGS+=("workspace $WORK_DIR does not exist yet (will be created)")
  elif [[ ! -w "$WORK_DIR" ]]; then
    ENV_WARNINGS+=("workspace $WORK_DIR not writable by $(id -un)")
  fi

  # RAM / disk sanity
  local ram_i=${RAM_GIB%.*}
  if (( ram_i < 2 )); then ENV_WARNINGS+=("less than 2 GiB RAM — reduce --jobs")
  elif (( ram_i < 4 )); then ENV_WARNINGS+=("under 4 GiB RAM — parallel jobs capped conservatively")
  fi
  local disk_gib=$(( DISK_FREE_KIB / 1048576 ))
  (( disk_gib < 6 )) && ENV_WARNINGS+=("less than 6 GiB free disk — builds may not fit")

  # existing toolchain snapshot
  subhdr "Existing toolchain"
  local t
  for t in gcc g++ cmake make git pkg-config python3 x86_64-w64-mingw32-gcc \
           x86_64-w64-mingw32-windres x86_64-w64-mingw32-dlltool wine; do
    if have "$t"; then
      kv "$t" "$("${t}" --version 2>/dev/null | head -1 | cut -c1-60)"
    else
      kv "$t" "${DIM}not found${RESET}"
    fi
  done

  [[ -n "${SOURCE_DIR:-}" ]] && {
    subhdr "Source tree"
    if [[ -f "$SOURCE_DIR/CMakeLists.txt" ]]; then
      ok "$SOURCE_DIR present"
      kv "cmake_minimum_required" "$(grep -m1 'cmake_minimum_required' "$SOURCE_DIR/CMakeLists.txt" | tr -d '\t')"
    else
      warn "$SOURCE_DIR/CMakeLists.txt not found"
      if [[ -n "$SOURCE_ZIP" && -f "$SOURCE_ZIP" ]]; then
        info "source ZIP supplied via --source-zip"
      elif [[ -f "$HOME/Barony-master.zip" ]]; then
        info "found $HOME/Barony-master.zip (will be offered for extraction)"
        SOURCE_ZIP="${SOURCE_ZIP:-$HOME/Barony-master.zip}"
      fi
    fi
  }

  if [[ ${#ENV_WARNINGS[@]} -gt 0 ]]; then
    subhdr "Warnings"
    local w; for w in "${ENV_WARNINGS[@]}"; do warn "$w"; done
  fi

  #────────── distribution gate ──────────
  set_distro
  if [[ -z "$OS_FAMILY" ]]; then
    bad "Unsupported distribution: ${OS_ID:-unknown} ($OS_NAME)"
    cat >&"$TTY_FD" <<EOF

  This script's package names and third-party retrieval steps were verified
  on ${BOLD}Fedora Linux 45 (x86_64)${RESET} and ${BOLD}Debian GNU/Linux 13 (x86_64)${RESET}
  (Ubuntu 22.04+ via the debian family; see BUILD_INVESTIGATION_REPORT.md §C).

  What to do:
    * Fedora: re-run here (tested on 45; 43/44 likely fine, untested).
    * Debian/Ubuntu: re-run here (tested on Debian 13 trixie).
    * Other distros: map the package groups manually —
        base    : C++ compiler, make, cmake, git, python3, file, diffutils, cpio
        linux   : SDL2(+image,net,ttf) -devel, physfs -devel, rapidjson -devel,
                  libpng -devel, zlib -devel, OpenGL/GL dev
        windows : mingw-w64 gcc/binutils, mingw SDL2(+image,ttf), mingw physfs,
                  mingw glew, mingw zlib   (SDL2_net must be cross-built)
      Debian/Ubuntu starting point (from the project's INSTALL.md):
        libsdl2-dev libsdl2-image-dev libsdl2-net-dev libsdl2-ttf-dev
        libpng-dev libz-dev libphysfs-dev rapidjson-dev
      then cross-build the mingw64 deps exactly as the install step does.
EOF
    [[ $DRY_RUN -eq 1 ]] || exit 3
  fi
  if [[ "$ARCH" != "x86_64" ]]; then
    warn "architecture is $ARCH — only x86_64 was investigated (mingw32 untested)"
  fi
  # VERSION_ID may carry a decimal (Ubuntu "22.04") — compare on the major only
  local ver_major="${OS_VER%%.*}"
  [[ "$ver_major" =~ ^[0-9]+$ ]] || ver_major=0
  if [[ "$OS_FAMILY" == "fedora" ]] && (( ver_major < 43 )); then
    warn "Fedora $OS_VER < 43 — package names (sdl2-compat etc.) may differ; verified on 45"
  fi
  if [[ "$OS_FAMILY" == "debian" ]] && (( ver_major < 12 )); then
    warn "Debian/Ubuntu $OS_VER is old — package names may differ; verified on Debian 13"
  fi
}

#──────────────────────────────── package planning ─────────────────────────────
declare -a PKGS_MISSING=() PKGS_PRESENT=()

plan_packages() {
  CURRENT_STEP="package planning"
  local -a wanted=()
  local p
  for p in "${PKGS_BASE[@]}"; do wanted+=("$p"); done
  if [[ "$TARGET" == "linux" || "$TARGET" == "both" ]]; then
    for p in "${PKGS_LINUX[@]}"; do wanted+=("$p"); done
  fi
  if [[ "$TARGET" == "windows" || "$TARGET" == "both" ]]; then
    for p in "${PKGS_MINGW[@]}"; do wanted+=("$p"); done
  fi
  if [[ $WITH_VALIDATION -eq 1 ]]; then
    for p in "${PKGS_VALIDATION[@]}"; do wanted+=("$p"); done
  fi
  PKGS_MISSING=(); PKGS_PRESENT=()
  for p in "${wanted[@]}"; do
    if pkg_installed "$p"; then PKGS_PRESENT+=("$p"); else PKGS_MISSING+=("$p"); fi
  done
}

#──────────────────────────────── dependency verification ──────────────────────
declare -a DEP_CHECKS=()   # "PASS|FAIL|WARN|label"

dep_probe() {  # label, command...
  local label="$1"; shift
  if "$@" >/dev/null 2>&1; then DEP_CHECKS+=("PASS|$label"); else DEP_CHECKS+=("FAIL|$label"); fi
}

mingw_lib_have() {  # $1 = lib filename; system sysroot or cross-built deps prefix
  local n="$1"
  [[ -e "$MINGW_SYSROOT/lib/$n" ]] && return 0
  [[ -n "$MINGW_DEPS_PREFIX" && -e "$MINGW_DEPS_PREFIX/lib/$n" ]] && return 0
  return 1
}

verify_dependencies() {
  CURRENT_STEP="dependency verification"
  DEP_CHECKS=()
  # native tools
  dep_probe "g++ (C++ compiler)"        g++ --version
  dep_probe "cmake"                     cmake --version
  dep_probe "make"                      make --version
  # native dev libs via pkg-config
  local m
  for m in sdl2 SDL2_image SDL2_net SDL2_ttf physfs libpng zlib; do
    if pkg-config --exists "$m" 2>/dev/null; then
      DEP_CHECKS+=("PASS|pkg-config $m ($(pkg-config --modversion "$m"))")
    else
      DEP_CHECKS+=("FAIL|pkg-config $m")
    fi
  done
  dep_probe "header SDL2/SDL.h"         test -e /usr/include/SDL2/SDL.h
  dep_probe "header physfs.h"           test -e /usr/include/physfs.h
  dep_probe "header rapidjson"          test -e /usr/include/rapidjson/rapidjson.h
  dep_probe "GL dev (libOpenGL.so)"     bash -c 'ls /usr/lib64/libOpenGL.so.0 /usr/lib/x86_64-linux-gnu/libOpenGL.so.0 >/dev/null 2>&1'
  # mingw — system packages (fedora) or the cross-built deps prefix (debian)
  dep_probe "mingw g++"                 x86_64-w64-mingw32-g++ --version
  dep_probe "mingw windres"             test -x /usr/bin/x86_64-w64-mingw32-windres
  dep_probe "mingw dlltool"             test -x /usr/bin/x86_64-w64-mingw32-dlltool
  dep_probe "mingw toolchain file"      test -f "$MINGW_TOOLCHAIN"
  dep_probe "mingw SDL2 (dll.a+header)" mingw_lib_have libSDL2.dll.a
  dep_probe "mingw SDL2_image"          mingw_lib_have libSDL2_image.dll.a
  dep_probe "mingw SDL2_ttf"            mingw_lib_have libSDL2_ttf.dll.a
  dep_probe "mingw physfs"              mingw_lib_have libphysfs.dll.a
  dep_probe "mingw glew"                mingw_lib_have libglew32.dll.a
  dep_probe "mingw zlib"                mingw_lib_have libz.dll.a
  # third-party provisioning
  dep_probe "deps SDL2_net import lib"  test -e "$DEPS_DIR/SDL2_net-mingw64/lib/libSDL2_net.dll.a"
  dep_probe "deps SDL2_net header"      test -e "$DEPS_DIR/SDL2_net-mingw64/include/SDL2/SDL_net.h"
  dep_probe "deps rapidjson-include"    test -e "$DEPS_DIR/rapidjson-include/rapidjson/rapidjson.h"
  # FMOD (informational)
  if [[ -e "$DEPS_DIR/include/fmod.hpp" ]]; then
    DEP_CHECKS+=("PASS|FMOD headers (deps/include/fmod.hpp)")
  else
    DEP_CHECKS+=("WARN|FMOD headers — building with -DFMOD_ENABLED=OFF")
  fi
  # source
  dep_probe "source CMakeLists.txt"     test -f "$SOURCE_DIR/CMakeLists.txt"

  local f=0 w=0 line state label
  for line in "${DEP_CHECKS[@]}"; do
    state="${line%%|*}"; label="${line#*|}"
    case "$state" in
      PASS) printf '  %s✔%s %s\n' "$GREEN" "$RESET" "$label" >&"$TTY_FD" ;;
      FAIL) printf '  %s✖%s %s\n' "$RED" "$RESET" "$label" >&"$TTY_FD"; f=$((f+1)) ;;
      WARN) printf '  %s⚠%s %s\n' "$YELLOW" "$RESET" "$label" >&"$TTY_FD"; w=$((w+1)) ;;
    esac
  done
  [[ $f -eq 0 && $w -eq 0 ]] && ok "all dependency probes pass"
  return 0
}

#──────────────────────────────── plan display ─────────────────────────────────
show_plan() {
  CURRENT_STEP="plan"
  hdr "Installation plan  (target: ${BOLD}$TARGET${RESET})"
  subhdr "1. $PKG_MGR packages"
  if [[ ${#PKGS_MISSING[@]} -eq 0 ]]; then
    ok "all ${#PKGS_PRESENT[@]} packages already installed"
  else
    printf '  %s%s missing%s (%d present, will install %d):\n' "$DIM" "" "$RESET" "${#PKGS_PRESENT[@]}" "${#PKGS_MISSING[@]}" >&"$TTY_FD"
    local p
    for p in "${PKGS_MISSING[@]}"; do printf '    %s+%s %s\n' "$GREEN" "$RESET" "$p" >&"$TTY_FD"; done
  fi
  subhdr "2. Source extraction"
  if [[ -f "$SOURCE_DIR/CMakeLists.txt" ]]; then
    ok "already extracted at $SOURCE_DIR"
  elif [[ -n "$SOURCE_ZIP" && -f "$SOURCE_ZIP" ]]; then
    printf '  %s+%s extract %s -> %s/source/\n' "$GREEN" "$RESET" "$SOURCE_ZIP" "$WORK_DIR" >&"$TTY_FD"
  else
    warn "no source ZIP located — provide --source-zip or extract manually"
  fi
  subhdr "3. mingw64 cross-builds"
  if [[ -e "$DEPS_DIR/SDL2_net-mingw64/lib/libSDL2_net.dll.a" ]] \
     && { [[ "$OS_FAMILY" != "debian" ]] || [[ -e "$MINGW_DEPS_PREFIX/lib/libSDL2.dll.a" ]]; }; then
    ok "already provisioned"
  else
    if [[ "$OS_FAMILY" == "debian" ]]; then
      printf '  %s+%s cross-build mingw64 dep chain (freetype libpng SDL2 SDL2_image SDL2_ttf physfs glew) -> %s/\n' \
        "$GREEN" "$RESET" "$MINGW_DEPS_PREFIX" >&"$TTY_FD"
    fi
    printf '  %s+%s upstream tarball, cross-build SDL2_net %s -> %s/SDL2_net-mingw64/\n' \
      "$GREEN" "$RESET" "$SDL2NET_VERSION" "$DEPS_DIR" >&"$TTY_FD"
  fi
  subhdr "4. RapidJSON isolation"
  if [[ -e "$DEPS_DIR/rapidjson-include/rapidjson/rapidjson.h" ]]; then
    ok "already provisioned"
  else
    printf '  %s+%s copy /usr/include/rapidjson -> %s/rapidjson-include/\n' \
      "$GREEN" "$RESET" "$DEPS_DIR" >&"$TTY_FD"
  fi
  subhdr "5. FMOD (optional)"
  fmod_plan_line
  if [[ $WITH_VALIDATION -eq 1 ]]; then
    subhdr "6. Validation extras"
    printf '  wine, Xvfb, xwininfo %s\n' "$([ $WITH_VALIDATION -eq 1 ] && echo '(included in step 1)')" >&"$TTY_FD"
  fi
  subhdr "Then"
  printf '  %sbuild%s %s target(s), validate artifacts, bundle Windows DLLs\n' "$BOLD" "$RESET" "$TARGET" >&"$TTY_FD"
}

fmod_plan_line() {  # $1 = effective mode (defaults to $WITH_FMOD)
  local mode="${1:-$WITH_FMOD}"
  case "$mode" in
    off) ok "disabled (-DFMOD_ENABLED=OFF)" ;;
    on)
      if [[ -n "$FMOD_DIR" && -f "$FMOD_DIR/api/core/inc/fmod.hpp" ]]; then
        printf '  %s+%s provision FMOD from %s -> deps/{include,lib}\n' "$GREEN" "$RESET" "$FMOD_DIR" >&"$TTY_FD"
      elif [[ -e "$DEPS_DIR/include/fmod.hpp" ]]; then
        ok "FMOD headers already in deps/"
      else
        printf '  %s⚠%s FMOD enabled but --fmod-dir not given/valid\n' "$YELLOW" "$RESET" >&"$TTY_FD"
      fi
      [[ ! -f "$SOURCE_DIR/tools/fmod64_def.py" ]] && {
        if [[ -n "$FMOD_TOOLS_DIR" && -f "$FMOD_TOOLS_DIR/fmod64_def.py" ]]; then
          printf '  %s+%s copy fmod64_def.py + fmod_compat.cpp into source tools/\n' "$GREEN" "$RESET" >&"$TTY_FD"
        else
          printf '  %s⚠%s Windows FMOD needs tools/fmod64_def.py + tools/fmod_compat.cpp (missing upstream); supply --fmod-tools-dir or accept FMOD-off fallback for Windows\n' "$YELLOW" "$RESET" >&"$TTY_FD"
        fi
      }
      ;;
    auto)
      if [[ -n "$FMOD_DIR" ]]; then fmod_plan_line on
      else ok "auto — no --fmod-dir given → FMOD_ENABLED=OFF"; fi ;;
  esac
}

#──────────────────────────────── install steps ────────────────────────────────
TOTAL_STEPS=0; STEP_NO=0
step() { STEP_NO=$((STEP_NO+1)); printf '\n  %s%s[%d/%d]%s %s\n' "${BOLD}${BLUE}" "" "$STEP_NO" "$TOTAL_STEPS" "${RESET}" "$*" >&"$TTY_FD"; CURRENT_STEP="$*"; }

do_install() {
  detect_env
  plan_packages
  subhdr "Dependency verification (current state)"
  verify_dependencies

  # FMOD auto-resolution
  if [[ "$WITH_FMOD" == "auto" && -n "$FMOD_DIR" ]]; then WITH_FMOD="on"; fi
  FMOD_ACTIVE=0
  if [[ "$WITH_FMOD" == "on" ]]; then
    if [[ -e "$DEPS_DIR/include/fmod.hpp" || ( -n "$FMOD_DIR" && -f "$FMOD_DIR/api/core/inc/fmod.hpp" ) ]]; then
      FMOD_ACTIVE=1
    else
      warn "--with-fmod requested but no usable FMOD source found; falling back to OFF"
    fi
  fi

  show_plan

  # which steps are actually needed — shared by the counter and the execution
  # so the [n/m] display can never drift from what really runs
  NEED_PKGS=0;  [[ ${#PKGS_MISSING[@]} -gt 0 ]] && NEED_PKGS=1
  NEED_SRC=0;   [[ ! -f "$SOURCE_DIR/CMakeLists.txt" ]] && NEED_SRC=1
  NEED_MINGW=0
  if [[ "$TARGET" != "linux" ]]; then
    if [[ ! -e "$DEPS_DIR/SDL2_net-mingw64/lib/libSDL2_net.dll.a" ]] \
       || { [[ "$OS_FAMILY" == "debian" ]] && ! mingw_lib_have libSDL2.dll.a; }; then
      NEED_MINGW=1
    fi
  fi
  NEED_RJSON=0; [[ ! -e "$DEPS_DIR/rapidjson-include/rapidjson/rapidjson.h" ]] && NEED_RJSON=1
  NEED_FMOD=$FMOD_ACTIVE
  TOTAL_STEPS=$(( NEED_PKGS + NEED_SRC + NEED_MINGW + NEED_RJSON + NEED_FMOD ))
  STEP_NO=0

  if [[ $DRY_RUN -eq 1 ]]; then
    printf '\n  %sDRY RUN%s — nothing executed\n' "${BOLD}${YELLOW}" "${RESET}" >&"$TTY_FD"
    return 0
  fi

  printf '\n' >&"$TTY_FD"
  if ! ask_yn "Proceed with $TOTAL_STEPS step(s) of system/workspace modification?"; then
    info "aborted by user"; exit 0
  fi

  ensure_sudo

  run_sudo mkdir -p "$WORK_DIR"/{incoming,source,deps-src,logs,scripts,reports} \
                    "$ARTIFACTS_DIR"/{linux,windows} 2>/dev/null || \
    mkdir -p "$WORK_DIR"/{incoming,source,deps-src,logs,scripts,reports} "$ARTIFACTS_DIR"/{linux,windows}
  # sudo mkdir -p can create root-owned subdirectories even when $WORK_DIR itself
  # is user-writable (pre-existing dirs keep their owner, new ones become root:root).
  # Chown the whole tree unconditionally so unzip/cmake/make can run without sudo.
  if [[ "$(id -u)" -ne 0 ]]; then
    run_sudo chown -R "$(id -un)":"$(id -gn)" "$WORK_DIR"
  fi

  # 1. packages
  if [[ $NEED_PKGS -eq 1 ]]; then
    step "Installing ${#PKGS_MISSING[@]} $PKG_MGR package(s)"
    log "$PKG_MGR install: ${PKGS_MISSING[*]}"
    spinner_start "$PKG_MGR install (${#PKGS_MISSING[@]} packages) — details in log"
    if [[ "$PKG_MGR" == "apt-get" ]]; then
      run_sudo apt-get update >>"$LOG_FILE" 2>&1 \
        || warn "apt-get update failed — continuing with cached indexes"
    fi
    run_sudo "$PKG_MGR" -y install "${PKGS_MISSING[@]}" >>"$LOG_FILE" 2>&1
    spinner_stop "${GREEN}✔${RESET} packages installed"
  fi

  # 2. source extraction
  if [[ $NEED_SRC -eq 1 ]]; then
    step "Extracting source archive"
    local zip="$SOURCE_ZIP"
    if [[ -z "$zip" || ! -f "$zip" ]]; then
      zip=$(ls "$HOME"/Barony-master.zip "$WORK_DIR"/incoming/*.zip 2>/dev/null | head -1 || true)
    fi
    [[ -n "$zip" && -f "$zip" ]] || die "no source ZIP found (use --source-zip)"
    info "archive: $zip ($(stat -c%s "$zip") bytes)"
    log "sha256: $(sha256sum "$zip")"
    info "sha256: $(sha256sum "$zip" | cut -d' ' -f1)"
    mkdir -p "$WORK_DIR/incoming" "$WORK_DIR/source"
    cp -n "$zip" "$WORK_DIR/incoming/" 2>/dev/null || true
    spinner_start "unzip (original archive untouched)"
    local urc=0
    ( cd "$WORK_DIR/source" && unzip -qo "$zip" ) >>"$LOG_FILE" 2>&1 || urc=$?
    if (( urc != 0 )); then
      spinner_stop ""
      die "unzip failed (exit $urc) — check the tail of $LOG_FILE"
    fi
    spinner_stop "${GREEN}✔${RESET} extracted to $WORK_DIR/source/"
  fi

  # 3. mingw64 cross-builds (SDL2_net everywhere; full dep chain on debian)
  if [[ $NEED_MINGW -eq 1 ]]; then
    step "Cross-building mingw64 deps for the Windows target"
    mkdir -p "$DEPS_SRC_DIR"
    ensure_mingw_toolchain
    if [[ "$OS_FAMILY" == "debian" ]]; then
      provision_mingw_chain
    fi
    build_sdl2net_mingw
  fi

  # 4. rapidjson isolation
  if [[ $NEED_RJSON -eq 1 ]]; then
    step "Isolating header-only RapidJSON"
    [[ -d /usr/include/rapidjson ]] || die "/usr/include/rapidjson missing (rapidjson-devel not installed?)"
    mkdir -p "$DEPS_DIR/rapidjson-include"
    cp -r /usr/include/rapidjson "$DEPS_DIR/rapidjson-include/"
    ok "deps/rapidjson-include/ ready (prevents host-header leakage into MinGW)"
  fi

  # 5. FMOD provisioning
  if [[ $NEED_FMOD -eq 1 ]]; then
    step "Provisioning FMOD Studio API into deps/"
    provision_fmod
  fi

  hdr "Install complete"
  ok "$TOTAL_STEPS step(s) executed; workspace ready"
}

#──────────────────────────────── mingw64 provisioning ─────────────────────────
fetch_tarball() {  # $1 = url; cached in $DEPS_SRC_DIR under its basename
  local url="$1" out
  out="$DEPS_SRC_DIR/$(basename "${url%%\?*}")"
  [[ -s "$out" ]] && return 0
  mkdir -p "$DEPS_SRC_DIR"
  if command -v curl >/dev/null 2>&1; then
    curl -fSL --retry 2 -o "$out.part" "$url" || { rm -f "$out.part"; return 1; }
  elif command -v wget >/dev/null 2>&1; then
    wget -q -O "$out.part" "$url" || { rm -f "$out.part"; return 1; }
  else
    warn "neither curl nor wget is installed — cannot fetch $url"
    return 1
  fi
  mv "$out.part" "$out"
}

ensure_mingw_toolchain() {
  [[ -f "$MINGW_TOOLCHAIN" ]] && return 0
  local dest="$MINGW_TOOLCHAIN"
  if ! mkdir -p "$(dirname "$dest")" 2>/dev/null || [[ ! -w "$(dirname "$dest")" ]]; then
    dest="$DEPS_DIR/toolchain-mingw64.cmake"   # unprivileged fallback
    mkdir -p "$DEPS_DIR"
  fi
  cat >"$dest" <<'EOF'
# generated by barony.sh — minimal MinGW-w64 x86_64 CMake toolchain file
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(_barony_tp x86_64-w64-mingw32)
set(CMAKE_C_COMPILER   ${_barony_tp}-gcc)
set(CMAKE_CXX_COMPILER ${_barony_tp}-g++)
set(CMAKE_RC_COMPILER  ${_barony_tp}-windres)
set(CMAKE_FIND_ROOT_PATH /usr/${_barony_tp})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY BOTH)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
EOF
  MINGW_TOOLCHAIN="$dest"
  info "generated toolchain file $MINGW_TOOLCHAIN"
}

# $1 label  $2 url  $3 src dir  $4 marker file  $5.. extra configure args
cross_build_autotools() {
  local label="$1" url="$2" src="$3" marker="$4"; shift 4
  if [[ -e "$marker" ]]; then ok "$label — already built"; return 0; fi
  info "$label — cross-building for mingw64 (details in log)"
  log "cross-build autotools: $label"
  fetch_tarball "$url" || die "$label: download failed"
  [[ -d "$DEPS_SRC_DIR/$src" ]] || tar xf "$DEPS_SRC_DIR/$(basename "${url%%\?*}")" -C "$DEPS_SRC_DIR"
  rm -rf "$DEPS_SRC_DIR/$src-mingw-build"   # stale dirs from a failed run must not be reused
  mkdir -p "$DEPS_SRC_DIR/$src-mingw-build"
  (
    cd "$DEPS_SRC_DIR/$src-mingw-build"
    export PATH="$MINGW_DEPS_PREFIX/bin:$MINGW_SYSROOT/bin:$PATH"
    export PKG_CONFIG_PATH="$MINGW_DEPS_PREFIX/lib/pkgconfig:/usr/x86_64-w64-mingw32/lib/pkgconfig"
    "../$src/configure" --host=x86_64-w64-mingw32 \
      --prefix="$MINGW_DEPS_PREFIX" --disable-static "$@" >>"$LOG_FILE" 2>&1
  ) || { bad "$label: configure failed — see $LOG_FILE"; return 1; }
  ( cd "$DEPS_SRC_DIR/$src-mingw-build" \
      && make -j"${JOBS:-4}" >>"$LOG_FILE" 2>&1 \
      && make install >>"$LOG_FILE" 2>&1 ) \
    || { bad "$label: build/install failed — see $LOG_FILE"; return 1; }
  [[ -e "$marker" ]] || { bad "$label: $marker missing after install"; return 1; }
  ok "$label"
}

# $1 label  $2 url  $3 src dir  $4 marker file  $5.. extra cmake args
cross_build_cmake() {
  local label="$1" url="$2" src="$3" marker="$4"; shift 4
  if [[ -e "$marker" ]]; then ok "$label — already built"; return 0; fi
  info "$label — cross-building for mingw64 (details in log)"
  log "cross-build cmake: $label"
  fetch_tarball "$url" || die "$label: download failed"
  [[ -d "$DEPS_SRC_DIR/$src" ]] || tar xf "$DEPS_SRC_DIR/$(basename "${url%%\?*}")" -C "$DEPS_SRC_DIR"
  rm -rf "$DEPS_SRC_DIR/$src-mingw-build"
  mkdir -p "$DEPS_SRC_DIR/$src-mingw-build"
  (
    cd "$DEPS_SRC_DIR/$src-mingw-build"
    export PATH="$MINGW_DEPS_PREFIX/bin:$MINGW_SYSROOT/bin:$PATH"
    cmake "$DEPS_SRC_DIR/$src" \
      -DCMAKE_TOOLCHAIN_FILE="$MINGW_TOOLCHAIN" \
      -DCMAKE_INSTALL_PREFIX="$MINGW_DEPS_PREFIX" \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_POLICY_VERSION_MINIMUM=3.5 "$@" >>"$LOG_FILE" 2>&1
  ) || { bad "$label: configure failed — see $LOG_FILE"; return 1; }
  ( cd "$DEPS_SRC_DIR/$src-mingw-build" \
      && cmake --build . -j"${JOBS:-4}" --target install >>"$LOG_FILE" 2>&1 ) \
    || { bad "$label: build/install failed — see $LOG_FILE"; return 1; }
  [[ -e "$marker" ]] || { bad "$label: $marker missing after install"; return 1; }
  ok "$label"
}

# Debian/Ubuntu ship no mingw builds of the SDL2 family, physfs or glew —
# cross-build the whole chain from upstream tarballs into $MINGW_DEPS_PREFIX.
provision_mingw_chain() {
  local P="$MINGW_DEPS_PREFIX" sdl="https://github.com/libsdl-org"
  cross_build_autotools "freetype $FREETYPE_VERSION" \
    "https://download.savannah.gnu.org/releases/freetype/freetype-$FREETYPE_VERSION.tar.gz" \
    "freetype-$FREETYPE_VERSION" "$P/lib/libfreetype.dll.a" \
    --without-png --without-bzip2 --without-zlib || die "freetype cross-build failed"
  cross_build_autotools "libpng $LIBPNG_VERSION" \
    "https://downloads.sourceforge.net/libpng/libpng-$LIBPNG_VERSION.tar.xz" \
    "libpng-$LIBPNG_VERSION" "$P/lib/libpng16.dll.a" || die "libpng cross-build failed"
  cross_build_autotools "SDL2 $SDL2_VERSION" \
    "$sdl/SDL/releases/download/release-$SDL2_VERSION/SDL2-$SDL2_VERSION.tar.gz" \
    "SDL2-$SDL2_VERSION" "$P/lib/libSDL2.dll.a" || die "SDL2 cross-build failed"
  cross_build_autotools "SDL2_image $SDL2IMAGE_VERSION" \
    "$sdl/SDL_image/releases/download/release-$SDL2IMAGE_VERSION/SDL2_image-$SDL2IMAGE_VERSION.tar.gz" \
    "SDL2_image-$SDL2IMAGE_VERSION" "$P/lib/libSDL2_image.dll.a" || die "SDL2_image cross-build failed"
  cross_build_autotools "SDL2_ttf $SDL2TTF_VERSION" \
    "$sdl/SDL_ttf/releases/download/release-$SDL2TTF_VERSION/SDL2_ttf-$SDL2TTF_VERSION.tar.gz" \
    "SDL2_ttf-$SDL2TTF_VERSION" "$P/lib/libSDL2_ttf.dll.a" || die "SDL2_ttf cross-build failed"
  cross_build_cmake "physfs $PHYSFS_VERSION" \
    "https://github.com/icculus/physfs/archive/refs/tags/release-$PHYSFS_VERSION.tar.gz" \
    "physfs-release-$PHYSFS_VERSION" "$P/lib/libphysfs.dll.a" \
    -DPHYSFS_BUILD_SHARED=ON -DPHYSFS_BUILD_STATIC=OFF \
    -DPHYSFS_BUILD_TEST=OFF -DPHYSFS_BUILD_WINKLIB=OFF || die "physfs cross-build failed"
  cross_build_cmake "GLEW $GLEW_VERSION" \
    "https://github.com/nigels-com/glew/releases/download/glew-$GLEW_VERSION/glew-$GLEW_VERSION.tgz" \
    "glew-$GLEW_VERSION" "$P/lib/libglew32.dll.a" \
    -DBUILD_SHARED_LIBS=ON || die "GLEW cross-build failed"
}

build_sdl2net_mingw() {
  local v="$SDL2NET_VERSION" prefix="$DEPS_DIR/SDL2_net-mingw64"
  if [[ -e "$prefix/lib/libSDL2_net.dll.a" ]]; then
    ok "SDL2_net $v — already built"; return 0
  fi
  info "SDL2_net $v — cross-building for mingw64 (details in log)"
  log "cross-build autotools: SDL2_net $v"
  fetch_tarball "https://github.com/libsdl-org/SDL_net/releases/download/release-$v/SDL2_net-$v.tar.gz" \
    || die "SDL2_net download failed"
  [[ -d "$DEPS_SRC_DIR/SDL2_net-$v" ]] || tar xf "$DEPS_SRC_DIR/SDL2_net-$v.tar.gz" -C "$DEPS_SRC_DIR"
  mkdir -p "$DEPS_SRC_DIR/SDL2_net-$v-mingw-build"
  (
    cd "$DEPS_SRC_DIR/SDL2_net-$v-mingw-build"
    export PATH="$MINGW_DEPS_PREFIX/bin:$MINGW_SYSROOT/bin:$PATH"
    export PKG_CONFIG_PATH="$MINGW_DEPS_PREFIX/lib/pkgconfig"
    if [[ ! -f config.status ]]; then
      ../SDL2_net-$v/configure --host=x86_64-w64-mingw32 --prefix="$prefix" \
        --disable-static --disable-gui >>"$LOG_FILE" 2>&1
    fi
  ) || die "SDL2_net configure failed — see $LOG_FILE"
  ( cd "$DEPS_SRC_DIR/SDL2_net-$v-mingw-build" \
      && make -j"${JOBS:-4}" >>"$LOG_FILE" 2>&1 \
      && make install >>"$LOG_FILE" 2>&1 ) || die "SDL2_net build/install failed — see $LOG_FILE"
  [[ -e "$prefix/lib/libSDL2_net.dll.a" ]] || die "SDL2_net install failed — see $LOG_FILE"
  ok "SDL2_net installed -> $prefix/"
}

provision_fmod() {
  local fmod_root="$FMOD_DIR"
  if [[ ! -f "$fmod_root/api/core/inc/fmod.hpp" && -e "$DEPS_DIR/include/fmod.hpp" ]]; then
    fmod_root=""
  fi
  mkdir -p "$DEPS_DIR/include" "$DEPS_DIR/lib"
  if [[ -n "$fmod_root" ]]; then
    if [[ ! -e "$DEPS_DIR/include/fmod.hpp" ]]; then
      cp -a "$fmod_root/api/core/inc/." "$DEPS_DIR/include/"
      ok "headers -> deps/include/"
    fi
    # Linux shared libs — standard fmod.com API layout is api/lib/<arch>/,
    # not api/core/lib/; probe both so either layout works
    local libdir=""
    for libdir in "$fmod_root/api/lib/x86_64" "$fmod_root/api/core/lib/x86_64" \
                  "$fmod_root/api/lib" "$fmod_root/api/core/lib"; do
      [[ -d "$libdir" ]] && break
      libdir=""
    done
    if [[ -d "$libdir" ]]; then
      local f
      for f in "$libdir"/libfmod*.so*; do
        [[ -e "$f" ]] || continue
        cp -a "$f" "$DEPS_DIR/lib/"
      done
      # FindFMOD (Linux) looks for libfmod.so / libfmodL.so specifically
      if [[ ! -e "$DEPS_DIR/lib/libfmod.so" && -e "$DEPS_DIR/lib/libfmod.so.2" ]]; then
        ln -sf libfmod.so.2 "$DEPS_DIR/lib/libfmod.so"
      fi
      [[ ! -e "$DEPS_DIR/lib/libfmod.so" && -e "$DEPS_DIR/lib/libfmodL.so.2" ]] && \
        ln -sf libfmodL.so.2 "$DEPS_DIR/lib/libfmod.so"
      ok "linux libraries -> deps/lib/"
    fi
    # Windows DLL
    if [[ -f "$libdir/fmod64.dll" && ! -e "$DEPS_DIR/lib/fmod64.dll" ]]; then
      cp -a "$libdir/fmod64.dll" "$DEPS_DIR/lib/"
      ok "fmod64.dll -> deps/lib/"
    fi
  fi
  # Windows tools shim files (missing upstream)
  if [[ ! -f "$SOURCE_DIR/tools/fmod64_def.py" || ! -f "$SOURCE_DIR/tools/fmod_compat.cpp" ]]; then
    if [[ -n "$FMOD_TOOLS_DIR" && -f "$FMOD_TOOLS_DIR/fmod64_def.py" && -f "$FMOD_TOOLS_DIR/fmod_compat.cpp" ]]; then
      mkdir -p "$SOURCE_DIR/tools"
      cp -a "$FMOD_TOOLS_DIR/fmod64_def.py" "$FMOD_TOOLS_DIR/fmod_compat.cpp" "$SOURCE_DIR/tools/"
      ok "copied fmod64_def.py + fmod_compat.cpp into source tools/ (sanctioned addition)"
    else
      warn "Windows FMOD path needs tools/fmod64_def.py + tools/fmod_compat.cpp"
      warn "(missing from the source snapshot). Windows builds will fall back to"
      warn "-DFMOD_ENABLED=OFF unless --fmod-tools-dir is provided."
    fi
  fi
}

#──────────────────────────────── build ────────────────────────────────────────
fmod_flag_for() {  # echoes ON/OFF for target
  if [[ $FMOD_ACTIVE -eq 1 ]]; then
    if [[ "$1" == "windows" && ! -f "$SOURCE_DIR/tools/fmod64_def.py" ]]; then
      echo "OFF"
    else
      echo "ON"
    fi
  else
    echo "OFF"
  fi
}

cmake_configure() {  # $1=builddir, rest=extra cmake args
  local bdir="$1"; shift
  mkdir -p "$bdir"
  local cfglog
  cfglog="$LOGS_DIR/cmake-$(basename "$bdir").log"
  log "cmake $* $bdir"
  ( cd "$bdir" && cmake "$@" ) >"$cfglog" 2>&1 || {
    spinner_stop
    bad "cmake configure failed — tail of $cfglog:"
    tail -25 "$cfglog" >&"$TTY_FD"
    exit 1
  }
}

make_with_progress() {  # $1=builddir  $2=label
  local bdir="$1" label="$2"
  local mklog="$LOGS_DIR/$3"
  log "make -j$JOBS (dir=$bdir)"
  ( cd "$bdir" && make -j"$JOBS" ) >"$mklog" 2>&1 &
  local pid=$!
  local last=-1 pct
  while kill -0 "$pid" 2>/dev/null; do
    pct=$(grep -aoE '\[ *[0-9]+%\]' "$mklog" 2>/dev/null | tail -1 | grep -oE '[0-9]+') || pct=""
    if [[ -n "$pct" ]]; then
      (( pct != last )) && { render_bar "$pct" "$label"; last=$pct; }
    else
      render_bar 0 "$label (working…)"
    fi
    sleep 1
  done
  local rc=0
  wait "$pid" || rc=$?
  printf '\r\033[K' >&"$TTY_FD"
  if [[ $rc -ne 0 ]]; then
    bad "make failed (rc=$rc) — tail of $mklog:"
    grep -aE 'error:|Error [0-9]|fatal' "$mklog" | head -15 >&"$TTY_FD" || tail -15 "$mklog" >&"$TTY_FD"
    return $rc
  fi
  return 0
}

build_linux() {
  CURRENT_STEP="linux build"
  subhdr "Native Linux build"
  local fmod; fmod=$(fmod_flag_for linux)
  kv "build dir"    "$BUILD_LINUX_DIR"
  kv "FMOD_ENABLED" "$fmod"
  kv "jobs"         "$JOBS"
  [[ $DRY_RUN -eq 1 ]] && {
    info "DRY RUN — would execute:"
    printf '    cmake -DCMAKE_BUILD_TYPE=Release -DFMOD_ENABLED=%s -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -G "Unix Makefiles" %s\n' "$fmod" "$SOURCE_DIR" >&"$TTY_FD"
    printf '    make -j%s\n' "$JOBS" >&"$TTY_FD"
    return 0
  }
  spinner_start "cmake configure (Release, FMOD=$fmod)"
  cmake_configure "$BUILD_LINUX_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DFMOD_ENABLED="$fmod" \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    -G "Unix Makefiles" "$SOURCE_DIR"
  spinner_stop "${GREEN}✔${RESET} configured"
  make_with_progress "$BUILD_LINUX_DIR" "linux build" "linux-make.log" || return 1
  ok "built"
  # validate
  local bin="$BUILD_LINUX_DIR/barony"
  file "$bin" | grep -q 'ELF 64-bit.*x86-64' || { bad "barony is not ELF x86-64"; return 1; }
  local nf; nf=$(ldd "$bin" | grep -c 'not found' || true)
  [[ "$nf" == "0" ]] || { bad "$nf unresolved shared libraries"; ldd "$bin" | grep 'not found' >&"$TTY_FD"; return 1; }
  ok "barony: ELF x86-64, ldd closure complete"
  file "$BUILD_LINUX_DIR/editor" | grep -q 'ELF 64-bit' && ok "editor: ELF x86-64"
  mkdir -p "$ARTIFACTS_DIR/linux"
  cp -f "$BUILD_LINUX_DIR/barony" "$BUILD_LINUX_DIR/editor" "$ARTIFACTS_DIR/linux/"
  ok "artifacts -> $ARTIFACTS_DIR/linux/"
  sha256sum "$ARTIFACTS_DIR"/linux/{barony,editor} | sed 's/^/    /' >&"$TTY_FD"
}

build_windows() {
  CURRENT_STEP="windows build"
  subhdr "Windows cross-build (MinGW-w64 x86_64)"
  local fmod; fmod=$(fmod_flag_for windows)
  kv "build dir"     "$BUILD_WINDOWS_DIR"
  kv "toolchain"     "$MINGW_TOOLCHAIN"
  kv "FMOD_ENABLED"  "$fmod"
  kv "jobs"          "$JOBS"
  if [[ "$fmod" == "ON" && ! -f "$SOURCE_DIR/tools/fmod64_def.py" ]]; then
    warn "Windows FMOD tools missing — forcing FMOD_ENABLED=OFF for this build"
    fmod=OFF
  fi
  [[ $DRY_RUN -eq 1 ]] && {
    info "DRY RUN — would execute:"
    printf '    PATH=%s/bin:$PATH cmake -DCMAKE_TOOLCHAIN_FILE=%s \\\n' "$MINGW_SYSROOT" "$MINGW_TOOLCHAIN" >&"$TTY_FD"
    printf '      -DCMAKE_BUILD_TYPE=Release -DFMOD_ENABLED=%s -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \\\n' "$fmod" >&"$TTY_FD"
    printf '      -DRAPID_JSON_INCLUDE_DIR=%s/rapidjson-include \\\n' "$DEPS_DIR" >&"$TTY_FD"
    printf '      -DCMAKE_EXE_LINKER_FLAGS="-Wl,--allow-multiple-definition" \\\n' >&"$TTY_FD"
    printf '      -G "Unix Makefiles" %s\n' "$SOURCE_DIR" >&"$TTY_FD"
    printf '    make -j%s\n' "$JOBS" >&"$TTY_FD"
    return 0
  }
  [[ -e "$DEPS_DIR/SDL2_net-mingw64/lib/libSDL2_net.dll.a" ]] \
    || die "missing $DEPS_DIR/SDL2_net-mingw64 — run the install step first"
  [[ -e "$DEPS_DIR/rapidjson-include/rapidjson/rapidjson.h" ]] \
    || die "missing $DEPS_DIR/rapidjson-include — run the install step first"
  ensure_mingw_toolchain
  local mw_path="$MINGW_SYSROOT/bin"
  local -a xprefix=()
  if [[ -n "$MINGW_DEPS_PREFIX" && -d "$MINGW_DEPS_PREFIX" ]]; then
    mw_path="$MINGW_DEPS_PREFIX/bin:$mw_path"
    xprefix+=( "-DCMAKE_PREFIX_PATH=$MINGW_DEPS_PREFIX;$DEPS_DIR/SDL2_net-mingw64" )
  fi

  spinner_start "cmake configure (mingw64, FMOD=$fmod)"
  ( export PATH="$mw_path:$PATH"
    cmake_configure "$BUILD_WINDOWS_DIR" \
      -DCMAKE_TOOLCHAIN_FILE="$MINGW_TOOLCHAIN" \
      -DCMAKE_BUILD_TYPE=Release \
      -DFMOD_ENABLED="$fmod" \
      -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
      -DRAPID_JSON_INCLUDE_DIR="$DEPS_DIR/rapidjson-include" \
      -DCMAKE_EXE_LINKER_FLAGS="-Wl,--allow-multiple-definition" \
      "${xprefix[@]}" \
      -G "Unix Makefiles" "$SOURCE_DIR" )
  spinner_stop "${GREEN}✔${RESET} configured"
  make_with_progress "$BUILD_WINDOWS_DIR" "windows build" "windows-make.log" || return 1
  ok "built"

  local exe="$BUILD_WINDOWS_DIR/barony.exe"
  file "$exe" | grep -q 'PE32+' || { bad "barony.exe is not PE32+"; return 1; }
  ok "barony.exe: PE32+ x86-64"
  file "$BUILD_WINDOWS_DIR/editor.exe" | grep -q 'PE32+' && ok "editor.exe: PE32+ x86-64"

  mkdir -p "$ARTIFACTS_DIR/windows"
  cp -f "$BUILD_WINDOWS_DIR"/{barony.exe,editor.exe} "$ARTIFACTS_DIR/windows/"
  bundle_windows_dlls
  ok "artifacts -> $ARTIFACTS_DIR/windows/"
  sha256sum "$ARTIFACTS_DIR"/windows/{barony.exe,editor.exe} | sed 's/^/    /' >&"$TTY_FD"
}

# transitive DLL bundling (iterative closure over mingw sysroot + SDL2_net)
bundle_windows_dlls() {
  CURRENT_STEP="dll bundling"
  local A="$ARTIFACTS_DIR/windows"
  local -a MDIRS=("$MINGW_SYSROOT/bin")
  [[ -n "$MINGW_DEPS_PREFIX" ]] && MDIRS+=("$MINGW_DEPS_PREFIX/bin")
  local netdll="$DEPS_DIR/SDL2_net-mingw64/bin/SDL2_net.dll"
  [[ -f "$netdll" ]] && cp -n "$netdll" "$A/" 2>/dev/null || true
  local round copied i dep base found low
  # shellcheck disable=SC2034
  for round in 1 2 3 4 5 6; do
    copied=0
    for f in "$A"/*.dll; do
      [[ -e "$f" ]] || continue
      while IFS= read -r dep; do
        base=$(basename "$dep")
        low="${base,,}"
        [[ "$low" =~ $SYSTEM_DLLS_RE ]] && continue
        # already present (case-insensitive)?
        local present=0 p lb
        for p in "$A"/*.dll; do
          [[ -e "$p" ]] || continue
          lb="${p##*/}"; lb="${lb,,}"
          [[ "$lb" == "$low" ]] && { present=1; break; }
        done
        (( present )) && continue
        # shellcheck disable=SC2010
        local d f="" fdir=""
        for d in "${MDIRS[@]}"; do
          f=$(ls "$d" 2>/dev/null | grep -ixF "$base" | head -1) || true
          [[ -n "$f" ]] && { fdir="$d"; break; }
        done
        if [[ -n "$fdir" && ! -e "$A/$base" ]]; then cp "$fdir/$f" "$A/"; copied=$((copied+1)); fi
      done < <(x86_64-w64-mingw32-objdump -p "$f" 2>/dev/null | grep 'DLL Name' | sed 's/.*DLL Name: //')
    done
    (( copied == 0 )) && break
  done
  local ndll; ndll=$(ls "$A"/*.dll 2>/dev/null | wc -l)
  info "bundled $ndll runtime DLLs (transitive closure)"
  # final closure check
  local unsat=0
  for f in "$A"/*.dll "$A"/*.exe; do
    [[ -e "$f" ]] || continue
    while IFS= read -r dep; do
      base=$(basename "$dep"); low="${base,,}"
      [[ "$low" =~ $SYSTEM_DLLS_RE ]] && continue
      # shellcheck disable=SC2010
      ls "$A" | grep -ixFq "$base" || { bad "unresolved: $(basename "$f") -> $base"; unsat=$((unsat+1)); }
    done < <(x86_64-w64-mingw32-objdump -p "$f" 2>/dev/null | grep 'DLL Name' | sed 's/.*DLL Name: //')
  done
  (( unsat == 0 )) && ok "DLL import closure complete"
}

do_build() {
  detect_env_quiet
  [[ -f "$SOURCE_DIR/CMakeLists.txt" ]] || die "source tree missing at $SOURCE_DIR (run: $SCRIPT_NAME install)"
  # jobs default
  if [[ -z "$JOBS" ]]; then
    local ram_i=${RAM_GIB%.*}
    JOBS=$(( ram_i < 4 ? ram_i : 4 )); (( JOBS < 1 )) && JOBS=1
    (( JOBS > NPROC )) && JOBS=$NPROC
  fi
  # FMOD resolution for build phase
  FMOD_ACTIVE=0
  if [[ "$WITH_FMOD" == "on" ]]; then
    if [[ -e "$DEPS_DIR/include/fmod.hpp" ]]; then FMOD_ACTIVE=1
    else warn "FMOD requested but deps/include/fmod.hpp missing → OFF"; fi
  fi
  local rc=0
  if [[ "$TARGET" == "linux" || "$TARGET" == "both" ]]; then
    build_linux || rc=1
  fi
  if [[ "$TARGET" == "windows" || "$TARGET" == "both" ]]; then
    build_windows || rc=1
  fi
  return $rc
}

detect_env_quiet() {
  OS_ID=""; OS_NAME="unknown"; OS_VER="0"; ARCH="$(uname -m)"
  [[ -r /etc/os-release ]] && { . /etc/os-release; OS_ID="${ID:-}"; OS_NAME="${PRETTY_NAME:-}"; OS_VER="${VERSION_ID:-0}"; }
  set_distro
  RAM_KIB=$(awk '/^MemTotal:/{print $2}' /proc/meminfo)
  RAM_GIB=$(awk '/^MemTotal:/{printf "%.1f", $2/1048576}' /proc/meminfo)
  NPROC=$(nproc)
}

#──────────────────────────────── verify ───────────────────────────────────────
do_verify() {
  CURRENT_STEP="verify"
  hdr "Artifact verification"
  local rc=0
  if [[ "$TARGET" == "linux" || "$TARGET" == "both" ]]; then
    subhdr "Linux artifacts"
    for b in barony editor; do
      local f="$ARTIFACTS_DIR/linux/$b"
      if [[ -f "$f" ]]; then
        file "$f" | grep -q 'ELF 64-bit.*x86-64' && ok "$b: $(file -b "$f" | cut -d, -f1-3)" || { bad "$b: wrong format"; rc=1; }
        local nf; nf=$(ldd "$f" | grep -c 'not found' || true)
        (( nf == 0 )) && ok "$b: all shared libraries resolve" || { bad "$b: $nf unresolved"; rc=1; }
      else bad "$b missing"; rc=1; fi
    done
  fi
  if [[ "$TARGET" == "windows" || "$TARGET" == "both" ]]; then
    subhdr "Windows artifacts"
    for b in barony.exe editor.exe; do
      local f="$ARTIFACTS_DIR/windows/$b"
      if [[ -f "$f" ]]; then
        file "$f" | grep -q 'PE32+' && ok "$b: $(file -b "$f" | cut -d, -f1-3)" || { bad "$b: wrong format"; rc=1; }
        x86_64-w64-mingw32-objdump -h "$f" 2>/dev/null | grep -q '\.rsrc' && ok "$b: icon/resource section present"
      else bad "$b missing"; rc=1; fi
    done
    local ndll; ndll=$(ls "$ARTIFACTS_DIR"/windows/*.dll 2>/dev/null | wc -l)
    info "$ndll bundled DLLs"
    if have wine; then
      info "wine available — optional runtime check:"
      info "  Xvfb :99 & DISPLAY=:99 wine $ARTIFACTS_DIR/windows/barony.exe"
      info "  (expect the 224x84 'Error' dialog: missing game assets)"
    fi
  fi
  subhdr "Reports & logs"
  [[ -f "$WORK_DIR/reports/BUILD_INVESTIGATION_REPORT.md" ]] && ok "BUILD_INVESTIGATION_REPORT.md"
  [[ -f "$WORK_DIR/reports/META_PROMPT_BUILD_DEPENDENCY_INSTALLER.md" ]] && ok "META_PROMPT_BUILD_DEPENDENCY_INSTALLER.md"
  local nl; nl=$(ls "$LOGS_DIR" 2>/dev/null | wc -l)
  kv "log files in $LOGS_DIR" "$nl"
  [[ $rc -eq 0 ]] && hdr "Verification passed" || hdr "Verification found problems"
  return $rc
}

#──────────────────────────────── main ─────────────────────────────────────────
main() {
  parse_args "$@"
  set_distro
  setup_colors
  open_tty
  # no command given (or -i): interactive wizard asks for everything
  if [[ -z "$COMMAND" || $FORCE_WIZARD -eq 1 ]]; then
    wizard
    recompute_paths
  fi
  mkdir -p "$LOGS_DIR" 2>/dev/null || true
  [[ -z "$LOG_FILE" ]] && LOG_FILE="$LOGS_DIR/${COMMAND}-$(date +%Y%m%d-%H%M%S).log"
  log "=== $SCRIPT_NAME $VERSION | command=$COMMAND target=$TARGET work=$WORK_DIR ==="

  trap 'rc=$?; spinner_stop ""; printf "\n"; bad "Failed (exit $rc) during: $CURRENT_STEP"; bad "command: $BASH_COMMAND"; log "FAILED rc=$rc step=$CURRENT_STEP cmd=$BASH_COMMAND"; exit "$rc"' ERR

  case "$COMMAND" in
    doctor)  detect_env; subhdr "Dependency verification"; verify_dependencies ;;
    # verify output goes to TTY_FD (3) when a tty is open — silence both fds
    plan)    DRY_RUN=1; detect_env; plan_packages; verify_dependencies >/dev/null 3>/dev/null; show_plan ;;
    install) do_install ;;
    build)   do_build ;;
    all)     do_install; do_build; do_verify ;;
    verify)  do_verify ;;
    *)       usage >&"$TTY_FD"; exit 2 ;;
  esac
}

main "$@"