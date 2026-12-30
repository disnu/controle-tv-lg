#!/bin/sh
# Instala o programa do controle na TV. Rode na TV, como root: sh tv/instalar.sh NUMERO_DO_HDMI
N=$1; D=/var/lib/webosbrew/init.d; O=$D/controle-pc
case "$N" in [1-4]) ;; *) echo "Diga em qual HDMI o PC esta: sh tv/instalar.sh 3"; exit 1 ;; esac
[ "$(id -u)" = 0 ] && [ -d "$D" ] || { echo "Precisa de root e do Homebrew Channel."; exit 1; }
command -v python3 >/dev/null || { echo "Esta TV nao tem python3."; exit 1; }
grep -q 'M-RCU - Builtin \[0\]' /proc/bus/input/devices || { echo "Nao achei o controle por movimento desta TV. Modelo ainda nao suportado."; exit 1; }
sed "s/^ENTRADA=[0-9]*/ENTRADA=$N/" "$(dirname "$0")/controle-pc" > /tmp/controle-pc.novo && sh -n /tmp/controle-pc.novo || { echo "Arquivo com defeito."; exit 1; }
for p in /proc/[0-9]*; do  # encerra a versao anterior
  [ "$(tr '\0' ' ' <$p/cmdline 2>/dev/null)" = "/bin/sh $O vigia " ] || continue
  g=$(cut -d' ' -f5 $p/stat 2>/dev/null); [ "${g:-0}" -gt 1 ] && kill -- -$g 2>/dev/null
done
sleep 1
mv /tmp/controle-pc.novo $O && chmod 755 $O && $O
echo "Pronto. O controle funciona no PC quando a TV estiver no HDMI $N."
