#!/usr/bin/env bash
# Install, update or remove wol-agent as a systemd service.
#
#   sudo ./install.sh              install or update (keeps an existing /etc/wol-agent.env and token)
#   sudo ./install.sh --uninstall  stop and remove the service (keeps /etc/wol-agent.env)
#
# On first install, the agent is bound to the IPv4 address of the interface that
# carries the default route. Check it is your WIRED interface; edit
# /etc/wol-agent.env (WOL_AGENT_BIND) and restart the service if not.
set -euo pipefail

if [[ $EUID -ne 0 ]]; then
  echo "Run with sudo: sudo $0 $*" >&2
  exit 1
fi

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ENV_FILE=/etc/wol-agent.env
UNIT=/etc/systemd/system/wol-agent.service

if [[ ${1:-} == "--uninstall" ]]; then
  systemctl disable --now wol-agent.service 2>/dev/null || true
  rm -f "$UNIT"
  rm -rf /opt/wol-agent
  systemctl daemon-reload
  echo "wol-agent removed. $ENV_FILE was kept (delete it yourself if no longer needed)."
  exit 0
fi

install -d -m 755 /opt/wol-agent
install -m 755 "$HERE/wol-agent.py" /opt/wol-agent/wol-agent.py
install -m 644 "$HERE/wol-agent.service" "$UNIT"

if [[ ! -f $ENV_FILE ]]; then
  token="$(openssl rand -hex 32)"
  route="$(ip -4 route get 1.1.1.1 2>/dev/null || true)"
  bind_ip="$(sed -n 's/.* src \([0-9.]*\).*/\1/p' <<<"$route")"
  bind_if="$(sed -n 's/.* dev \([^ ]*\).*/\1/p' <<<"$route")"
  bind_ip="${bind_ip:-127.0.0.1}"
  sed -e "s/^WOL_AGENT_TOKEN=.*/WOL_AGENT_TOKEN=${token}/" \
      -e "s/^WOL_AGENT_BIND=.*/WOL_AGENT_BIND=${bind_ip}/" \
      "$HERE/wol-agent.env.example" > "$ENV_FILE"
  chmod 600 "$ENV_FILE"
  echo "Created $ENV_FILE (DRY RUN mode is ON)."
  echo "Agent will listen on ${bind_ip} (interface ${bind_if:-unknown})."
  if [[ -n ${bind_if:-} && -d /sys/class/net/${bind_if}/wireless ]]; then
    echo "WARNING: ${bind_if} is a Wi-Fi interface. Set WOL_AGENT_BIND in $ENV_FILE to the"
    echo "         wired interface's IP (the one Wake-on-LAN uses), then restart the service."
  fi
else
  echo "Kept existing $ENV_FILE."
fi

systemctl daemon-reload
systemctl enable wol-agent.service >/dev/null
systemctl restart wol-agent.service
sleep 1
systemctl --no-pager --lines=5 status wol-agent.service || true

# shellcheck disable=SC1090
source "$ENV_FILE"
echo
echo "Token (copy into firmware/include/secrets.h as AGENT_TOKEN):"
echo "  ${WOL_AGENT_TOKEN}"
echo
if command -v ufw >/dev/null && ufw status | grep -q "Status: active"; then
  echo "ufw is ACTIVE: the remote cannot reach the agent until you allow it:"
  echo "  sudo ufw allow from <REMOTE-IP> to ${WOL_AGENT_BIND} port ${WOL_AGENT_PORT} proto tcp comment 'wol-remote'"
else
  echo "ufw is not active: no firewall rule needed."
fi
