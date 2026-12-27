# Starts pc_heartbeat.py when this user signs in to Windows, without a window.
# Turn it off: delete "Pogo heartbeat" from the Startup folder (Win+R, shell:startup).
$pythonw = (Get-Command pythonw.exe -ErrorAction Stop).Source
$script = Join-Path $PSScriptRoot 'pc_heartbeat.py'
$link = (New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path ([Environment]::GetFolderPath('Startup')) 'Pogo heartbeat.lnk'))
$link.TargetPath = $pythonw
$link.Arguments = "`"$script`""
$link.WorkingDirectory = $PSScriptRoot
$link.Description = 'Tells Pogo that the PC is on'
$link.Save()
explorer.exe $link.FullName   # start it now too
"Saved: $($link.FullName)"
