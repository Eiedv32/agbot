#!/bin/sh
# agbot installer for Termux / Linux - by Arsakia Gems Team (creator: GodMoor)
# Usage: curl -fsSL https://raw.githubusercontent.com/Eiedv32/agbot/main/get.sh | sh
REPO="Eiedv32/agbot"
DIR="${AGBOT_DIR:-$HOME/agbot}"
case "$(uname -m)" in
  x86_64|amd64) A=x86_64 ;;
  aarch64|arm64|armv8l) A=aarch64 ;;
  armv7l|armv7|arm) A=armv7 ;;
  i386|i686) A=x86 ;;
  riscv64) A=riscv64 ;;
  *) echo "Unsupported CPU: $(uname -m)"; exit 1 ;;
esac
command -v curl >/dev/null 2>&1 || { echo "curl is missing. Termux: pkg install curl   Debian/Ubuntu: sudo apt install curl"; exit 1; }
mkdir -p "$DIR" || exit 1
echo "Downloading agbot-linux-$A ..."
curl -fL --progress-bar -o "$DIR/agbot.new" "https://github.com/$REPO/releases/latest/download/agbot-linux-$A" || { echo "Download failed. Is the repo public and is there a release?"; exit 1; }
chmod +x "$DIR/agbot.new" && mv -f "$DIR/agbot.new" "$DIR/agbot"
if [ ! -f "$DIR/agbot.conf" ]; then
  [ -r /dev/tty ] || { echo "No terminal for questions. Create $DIR/agbot.conf by hand."; exit 1; }
  ask() { printf "%s [%s]: " "$1" "$2" >/dev/tty; read -r v </dev/tty; [ -n "$v" ] && echo "$v" || echo "$2"; }
  echo; echo "--- Setup ---"
  S=$(ask "Server IP" "")
  P=$(ask "Port" "7777")
  U=$(ask "Username" "")
  printf "Password (hidden): " >/dev/tty; stty -echo </dev/tty 2>/dev/null; read -r W </dev/tty; stty echo </dev/tty 2>/dev/null; echo >/dev/tty
  H1=$(ask "Start hour (0-23)" "0")
  H2=$(ask "End hour (0-24)" "10")
  O=$(ask "UTC offset in minutes (Iran=210)" "210")
  umask 077
  cat > "$DIR/agbot.conf" <<CONF
server = $S
port = $P
username = $U
password = $W
class_id = 19
start_hour = $H1
end_hour = $H2
utc_offset_minutes = $O
max_backoff = 300
log_port = 7788
CONF
fi
echo
echo "Installed in $DIR"
echo "Run now:      cd $DIR && ./agbot -f"
echo "Live log:     $DIR/agbot --watch $DIR/agbot.conf"
echo "Edit config:  nano $DIR/agbot.conf"
command -v termux-wake-lock >/dev/null 2>&1 && termux-wake-lock
cd "$DIR" && exec ./agbot -f </dev/tty
