# Installe la voiture et le chargeur dans le dossier du jeu choisi. Aucun fichier d'origine du jeu n'est change.
# Installs the car and the loader into the chosen game folder. No original file of the game is changed.
param([ValidateSet('fr', 'en')][string]$Langue = 'en', [string]$Jeu, [switch]$Eleve)
$ErrorActionPreference = 'Stop'; $ProgressPreference = 'SilentlyContinue'
function T($fr, $en) { if ($Langue -eq 'fr') { $fr } else { $en } }
function Write-Ligne($t, $c = 'Gray') { Write-Host "  $t" -ForegroundColor $c }
function Stop-Tout($t) { Write-Host ''; Write-Ligne ((T 'ARRÊT : ' 'STOPPED: ') + $t) 'Red'; if ($Eleve) { Read-Host (T '  Appuyez sur Entrée pour fermer' '  Press Enter to close') | Out-Null }; exit 1 }
trap { Stop-Tout $_.Exception.Message }
# Notre porte cite le chemin du chargeur, en caracteres de deux octets. | Our door names the loader path, in two-byte characters.
function Test-Porte($f) { [Text.Encoding]::Unicode.GetString([IO.File]::ReadAllBytes($f)).Contains('_chargeur\chargeur.dll') }
function Test-Tenu($f) { if (-not (Test-Path -LiteralPath $f)) { return $false }; try { [IO.File]::Open($f, 'Open', 'Read', 'None').Close(); $false } catch [IO.IOException] { $true } catch { $false } }
function Test-Ouvert { [bool]@(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -eq 'game_scarlett_master' -or ($_.Path -and $_.Path.StartsWith("$Jeu\", [StringComparison]::OrdinalIgnoreCase)) }) -or (Test-Tenu "$Jeu\rpcrt4.dll") -or (Test-Tenu "$Jeu\mods\_chargeur\chargeur.dll") }
function Wait-Ferme {
    while (Test-Ouvert) {
        Write-Ligne (T 'Le jeu ou son lanceur est ouvert. Fermez-le.' 'The game or its launcher is open. Close it.') 'Yellow'
        $r = Read-Host (T '  Puis appuyez sur Entrée (0 = annuler)' '  Then press Enter (0 = cancel)'); if ($r -eq $null -or $r.Trim() -eq '0') { Stop-Tout (T 'annulé. Rien n''a été changé.' 'cancelled. Nothing was changed.') }
    }
}
# Efface un dossier. Un lien vers un autre dossier est refuse. | Deletes a folder. A link to another folder is refused.
function Remove-Dossier($d) {
    if (-not (Test-Path -LiteralPath $d)) { return }
    foreach ($x in @(Get-Item -LiteralPath $d -Force) + @(Get-ChildItem -LiteralPath $d -Recurse -Force -Directory)) { if ($x.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw ((T 'ce dossier contient un lien, retirez-le à la main : ' 'this folder contains a link, remove it by hand: ') + $d) } }
    Remove-Item -LiteralPath $d -Recurse -Force
}
# Dossier protege (Program Files) : Windows demande l'accord, et le script repart. | Protected folder: Windows asks, and the script starts again.
function Start-Droits {
    try { $e = "$Jeu\_essai_$PID.tmp"; [IO.File]::WriteAllText($e, ''); Remove-Item -LiteralPath $e -Force; return } catch { }
    if ($Eleve) { Stop-Tout (T 'Windows interdit d''écrire dans ce dossier.' 'Windows does not allow writing in this folder.') }
    Write-Ligne (T 'Ce dossier est protégé. Windows va demander votre accord.' 'This folder is protected. Windows will ask for your permission.') 'Yellow'
    try { $p = Start-Process powershell.exe -Verb RunAs -Wait -PassThru -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Langue $Langue -Jeu `"$Jeu`" -Eleve" } catch { Stop-Tout (T 'accord refusé. Rien n''a été changé.' 'permission refused. Nothing was changed.') }
    exit $p.ExitCode
}
$EXE = 'game_scarlett_master.exe'; $TAILLE = 120181760; $src = "$PSScriptRoot\game"      # 1.0.2.1
# Accepte le dossier du jeu, un dossier au-dessus, ou un dossier a l'interieur. | Accepts the game folder, one above it, or one inside it.
function Find-Jeu($p) {
    if (-not $p) { return }; $p = $p.Trim().Trim('"').Trim(); if (-not $p -or -not (Test-Path -LiteralPath $p)) { return }
    $p = (Get-Item -LiteralPath $p -Force).FullName; if (Test-Path -LiteralPath $p -PathType Leaf) { $p = Split-Path $p }
    for ($d = $p; $d; $d = Split-Path $d) { if (Test-Path -LiteralPath (Join-Path $d $EXE)) { return $d.TrimEnd('\') } }
    $n = @(Get-ChildItem -LiteralPath $p -Directory -ErrorAction SilentlyContinue); $n += @($n | ForEach-Object { Get-ChildItem -LiteralPath $_.FullName -Directory -ErrorAction SilentlyContinue })
    $t = @($n | Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName $EXE) }); if ($t.Count -eq 1) { return $t[0].FullName }
}
function Select-Jeu {
    try {
        Add-Type -AssemblyName System.Windows.Forms; $f = New-Object Windows.Forms.Form -Property @{ TopMost = $true; ShowInTaskbar = $false }; $b = New-Object Windows.Forms.FolderBrowserDialog
        $b.Description = T "Choisissez le dossier du jeu. Il contient $EXE." "Choose the game folder. It contains $EXE."; $b.ShowNewFolderButton = $false; $r = $b.ShowDialog($f); $f.Dispose()
        if ($r -eq 'OK') { return $b.SelectedPath }
    } catch { }
    Write-Ligne (T 'Aucun dossier choisi. Vous pouvez aussi glisser le dossier du jeu dans cette fenêtre.' 'No folder chosen. You can also drag the game folder into this window.') 'Yellow'
    $r = Read-Host (T '  Puis appuyez sur Entrée (Entrée seule = annuler)' '  Then press Enter (Enter alone = cancel)'); if (-not $r) { Stop-Tout (T 'annulé. Rien n''a été changé.' 'cancelled. Nothing was changed.') }; $r
}
function Get-Numero($d) { $f = "$d\README_LISEZMOI.txt"; if ((Test-Path -LiteralPath $f) -and (Get-Content -LiteralPath $f -TotalCount 1 -Encoding UTF8) -match '(\d+\.\d+\.\d+)') { [version]$Matches[1] } else { [version]'0.0.0' } }

Write-Host ''; Write-Ligne (T 'BMW M5 E60 POUR GTA VI : INSTALLATION' 'BMW M5 E60 FOR GTA VI: INSTALLATION') 'White'; Write-Host ''
foreach ($f in "$src\rpcrt4.dll", "$src\mods\_chargeur\chargeur.dll", "$PSScriptRoot\desinstaller.ps1") { if (-not (Test-Path -LiteralPath $f)) { Stop-Tout (T 'des fichiers manquent. Décompressez tout le zip, puis recommencez.' 'some files are missing. Extract the whole zip, then try again.') } }
if ($Jeu) { $choix = Find-Jeu $Jeu; if (-not $choix) { Stop-Tout (T "le jeu n'est pas dans ce dossier : $Jeu" "the game is not in this folder: $Jeu") } }
else {
    Write-Ligne (T 'Une fenêtre s''ouvre. Choisissez le dossier du jeu.' 'A window opens. Choose the game folder.')
    while (-not ($choix = Find-Jeu (Select-Jeu))) { Write-Ligne (T "Le jeu n'est pas dans ce dossier. Cherchez le dossier qui contient $EXE." "The game is not in this folder. Look for the folder that contains $EXE.") 'Yellow' }
}
$Jeu = $choix; Write-Ligne ((T 'Dossier du jeu : ' 'Game folder: ') + $Jeu) 'White'
if ((Get-Item -LiteralPath "$Jeu\$EXE").Length -ne $TAILLE) { Stop-Tout (T 'cette version du jeu n''est pas la 1.0.2.1. Rien n''a été changé.' 'this version of the game is not 1.0.2.1. Nothing was changed.') }
$porte = "$Jeu\rpcrt4.dll"; if ((Test-Path -LiteralPath $porte) -and -not (Test-Porte $porte)) { Stop-Tout (T 'un autre mod utilise déjà le fichier rpcrt4.dll. Rien n''a été changé.' 'another mod already uses the file rpcrt4.dll. Nothing was changed.') }
Wait-Ferme; Start-Droits
$tous = @(Get-ChildItem -LiteralPath $src -Recurse -File); $somme = ($tous | Measure-Object Length -Sum).Sum
if ((New-Object IO.DriveInfo ([IO.Path]::GetPathRoot("$Jeu\"))).AvailableFreeSpace -lt $somme + 200MB) { Stop-Tout (T 'pas assez de place sur le disque.' 'not enough space on the disk.') }

# 1. Copie a part et controle. 2. Mise en place. | 1. Separate copy and check. 2. Put in place.
$attente = "$Jeu\mods\_installation"; Remove-Dossier $attente; New-Item -ItemType Directory -Force $attente | Out-Null; $dossiers = @(Get-ChildItem -LiteralPath "$src\mods" -Directory)
if ((Get-Numero "$Jeu\mods\_chargeur") -gt (Get-Numero "$src\mods\_chargeur") -and (Test-Path -LiteralPath $porte)) { $dossiers = @($dossiers | Where-Object Name -ne '_chargeur'); $plus = $true; Write-Ligne (T 'Un chargeur plus récent est déjà là : il est gardé.' 'A newer loader is already there: it is kept.') } else { $plus = $false }
foreach ($d in $dossiers) { if ($d.Name -ne '_chargeur' -and (Test-Path -LiteralPath "$Jeu\mods\$($d.Name)") -and -not (Test-Path -LiteralPath "$Jeu\mods\$($d.Name)\vehicule.ini")) { Remove-Dossier $attente; Stop-Tout (T "le dossier mods\$($d.Name) existe déjà et n'est pas une voiture." "the folder mods\$($d.Name) already exists and is not a car.") } }
Write-Ligne (T 'Copie en cours...' 'Copying...'); $n = 0
foreach ($d in $dossiers) {
    foreach ($f in Get-ChildItem -LiteralPath $d.FullName -Recurse -File) {
        $v = "$attente\$($d.Name)" + $f.FullName.Substring($d.FullName.Length); New-Item -ItemType Directory -Force (Split-Path $v) | Out-Null; [IO.File]::Copy($f.FullName, $v, $true)
        if ((Get-FileHash -LiteralPath $f.FullName).Hash -ne (Get-FileHash -LiteralPath $v).Hash) { Remove-Dossier $attente; Stop-Tout (T "copie fausse : $($f.Name). Recommencez." "wrong copy: $($f.Name). Try again.") }; $n++
    }
}
foreach ($d in $dossiers) {
    $but = "$Jeu\mods\$($d.Name)"; $neuf = "$attente\$($d.Name)"
    if (Test-Path -LiteralPath $but) {      # garde les reglages de l'utilisateur | keeps the user's settings
        foreach ($r in Get-ChildItem -LiteralPath $but -Recurse -File -Filter *.ini | Where-Object Name -ne 'vehicule.ini') { $v = $neuf + $r.FullName.Substring($but.Length); if (Test-Path -LiteralPath (Split-Path $v)) { [IO.File]::Copy($r.FullName, $v, $true) } }
        Remove-Dossier $but
    }
    [IO.Directory]::Move($neuf, $but)
}
Remove-Dossier $attente
if (-not $plus) { if (Test-Path -LiteralPath $porte) { Remove-Item -LiteralPath $porte -Force }; [IO.File]::Copy("$src\rpcrt4.dll", $porte); if ((Get-FileHash -LiteralPath "$src\rpcrt4.dll").Hash -ne (Get-FileHash -LiteralPath $porte).Hash) { Stop-Tout (T 'copie fausse : rpcrt4.dll. Recommencez.' 'wrong copy: rpcrt4.dll. Try again.') }; $n++ }
New-Item -ItemType Directory -Force "$Jeu\mods\_desinstallation" | Out-Null
foreach ($x in @(@('desinstaller.ps1', 'mods\_desinstallation\desinstaller.ps1'), @('UNINSTALL_EN.bat', 'UNINSTALL_EN.bat'), @('DESINSTALLER_FR.bat', 'DESINSTALLER_FR.bat'))) { [IO.File]::Copy("$PSScriptRoot\$($x[0])", "$Jeu\$($x[1])", $true) }

Write-Host ''; Write-Ligne (T "INSTALLATION TERMINÉE. $n fichiers copiés et contrôlés." "INSTALLATION DONE. $n files copied and checked.") 'Green'; Write-Host ''
Write-Ligne (T '1. Lancez le jeu avec votre lanceur habituel.' '1. Start the game with your usual launcher.'); Write-Ligne (T '2. Entrez dans une partie, puis faites Maj+F12.' '2. Enter a game, then press Shift+F12.')
Write-Ligne (T 'Pour désinstaller : DESINSTALLER_FR.bat, dans le dossier du jeu.' 'To uninstall: UNINSTALL_EN.bat, in the game folder.')
if ($Eleve) { Write-Host ''; Read-Host (T '  Appuyez sur Entrée pour fermer' '  Press Enter to close') | Out-Null }
exit 0