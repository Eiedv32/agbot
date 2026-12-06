#!/bin/sh
# Usage: sudo ./install.sh   (needs g++ and make; apt install -y g++ make)
set -e
[ "$(id -u)" = 0 ] || { echo "run as root (sudo)"; exit 1; }
cd "$(dirname "$0")"
make
id agbot >/dev/null 2>&1 || useradd --system --no-create-home --shell /usr/sbin/nologin agbot
mkdir -p /opt/agbot /etc/agbot
install -m 755 agbot /opt/agbot/agbot
[ -f /etc/agbot/agbot.conf ] || install -m 640 -o root -g agbot agbot.conf.example /etc/agbot/agbot.conf
install -m 644 agbot.service /etc/systemd/system/agbot.service
systemctl daemon-reload
systemctl enable agbot
echo "Edit /etc/agbot/agbot.conf, then run: systemctl restart agbot"
echo "Live log: /opt/agbot/agbot --watch /etc/agbot/agbot.conf"
