#!/bin/sh
# Tira o programa do controle da TV.
O=/var/lib/webosbrew/init.d/controle-pc
for p in /proc/[0-9]*; do
  [ "$(tr '\0' ' ' <$p/cmdline 2>/dev/null)" = "/bin/sh $O vigia " ] || continue
  g=$(cut -d' ' -f5 $p/stat 2>/dev/null); [ "${g:-0}" -gt 1 ] && kill -- -$g 2>/dev/null
done
rm -f $O /tmp/controle-pc.py /tmp/mouse-pc
echo "Pronto. A TV voltou a cuidar do controle sozinha."
