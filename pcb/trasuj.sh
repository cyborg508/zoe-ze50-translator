# Pełne trasowanie: buduj -> DSN -> Freerouting -> SES + strefy GND -> DRC. Użycie: bash pcb/trasuj.sh [przebiegi]
cd "$(dirname "$0")/.." && source pcb/narzedzia.sh
kpy pcb/zbuduj.py 2>&1 | grep -v Debug | tail -1
kpy pcb/trasuj.py dsn 2>&1 | grep -v Debug | tail -1
rm -f pcb/podglad/zoe.ses
timeout 1200 "$HOME/.local/opt/jre25/bin/java" -jar "$HOME/.local/opt/freerouting.jar" -de pcb/podglad/zoe.dsn \
  -do pcb/podglad/zoe.ses -mp "${1:-100}" --gui.enabled=false > pcb/podglad/freerouting.log 2>&1
grep -E "Auto-routing stage completed|Optimization stage completed" pcb/podglad/freerouting.log | sed 's/.*INFO//' | cut -c1-160
kpy pcb/trasuj.py ses 2>&1 | grep -v Debug | tail -1
bash pcb/drc.sh
