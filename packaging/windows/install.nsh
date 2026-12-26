; Offers the app for magnet links and .torrent files. Windows asks the user which app to use when
; there is more than one.
SetRegView 64

WriteRegStr HKLM "Software\Classes\Torrent.File" "" "Torrent file"
WriteRegStr HKLM "Software\Classes\Torrent.File\shell\open\command" "" '"$INSTDIR\bin\torrent-desktop.exe" "%1"'
WriteRegStr HKLM "Software\Classes\.torrent\OpenWithProgids" "Torrent.File" ""

WriteRegStr HKLM "Software\Classes\Torrent.Magnet" "" "Magnet link"
WriteRegStr HKLM "Software\Classes\Torrent.Magnet" "URL Protocol" ""
WriteRegStr HKLM "Software\Classes\Torrent.Magnet\shell\open\command" "" '"$INSTDIR\bin\torrent-desktop.exe" "%1"'

WriteRegStr HKLM "Software\Torrent\Capabilities" "ApplicationName" "Fors Torrent"
WriteRegStr HKLM "Software\Torrent\Capabilities" "ApplicationIcon" "$INSTDIR\bin\torrent-desktop.exe,0"
WriteRegStr HKLM "Software\Torrent\Capabilities" "ApplicationDescription" "Downloads torrents"
WriteRegStr HKLM "Software\Torrent\Capabilities\FileAssociations" ".torrent" "Torrent.File"
WriteRegStr HKLM "Software\Torrent\Capabilities\UrlAssociations" "magnet" "Torrent.Magnet"
WriteRegStr HKLM "Software\RegisteredApplications" "Torrent" "Software\Torrent\Capabilities"

; The scheme itself has to exist too. Leaves the entry of another app alone.
ReadRegStr $0 HKLM "Software\Classes\magnet\shell\open\command" ""
StrCmp $0 "" 0 magnet_taken
WriteRegStr HKLM "Software\Classes\magnet" "" "URL:Magnet link"
WriteRegStr HKLM "Software\Classes\magnet" "URL Protocol" ""
WriteRegStr HKLM "Software\Classes\magnet\shell\open\command" "" '"$INSTDIR\bin\torrent-desktop.exe" "%1"'
magnet_taken:

SetRegView lastused
; SHCNE_ASSOCCHANGED
System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
