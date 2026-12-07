# Narzędzia do projektu PCB (dom-mint). Użycie: source pcb/narzedzia.sh
# KiCad 10 z Flatpaka (pcbnew + kicad-cli), Freerouting 2.5 na lokalnej Javie 25.
kpy()  { flatpak run --command=python3 --filesystem=home org.kicad.KiCad "$@"; }
kcli() { flatpak run --command=kicad-cli --filesystem=home org.kicad.KiCad "$@"; }
freeroute() { "$HOME/.local/opt/jre25/bin/java" -jar "$HOME/.local/opt/freerouting.jar" "$@"; }
