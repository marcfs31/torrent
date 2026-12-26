; Windows cannot delete programs that are running. An update also comes through here.
nsExec::Exec '"$INSTDIR\bin\torrent-desktop.exe" --quit'
Pop $0
nsExec::Exec '"$INSTDIR\bin\torrent.exe" service stop'
Pop $0

SetRegView 64
ReadRegStr $0 HKLM "Software\Classes\magnet\shell\open\command" ""
StrCmp $0 '"$INSTDIR\bin\torrent-desktop.exe" "%1"' 0 magnet_not_ours
DeleteRegKey HKLM "Software\Classes\magnet"
magnet_not_ours:
DeleteRegKey HKLM "Software\Classes\Torrent.File"
DeleteRegKey HKLM "Software\Classes\Torrent.Magnet"
DeleteRegValue HKLM "Software\Classes\.torrent\OpenWithProgids" "Torrent.File"
DeleteRegValue HKLM "Software\RegisteredApplications" "Torrent"
DeleteRegKey HKLM "Software\Torrent"
; An update runs silently, and has to keep the choice to start at login.
IfSilent keep_login_item
DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "Torrent"
keep_login_item:
SetRegView lastused
