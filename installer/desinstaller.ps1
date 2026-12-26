# Retire une voiture, le chargeur, ou tout. Demande toujours une confirmation. Aucun fichier d'origine du jeu n'est touche.
# Removes one car, the loader, or everything. Always asks for a confirmation. No original file of the game is touched.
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
if (-not $Jeu) { $Jeu = Split-Path (Split-Path $PSScriptRoot) }; $Jeu = $Jeu.TrimEnd('\'); $mods = "$Jeu\mods"; $porte = "$Jeu\rpcrt4.dll"; $charg = "$mods\_chargeur"
if (-not (Test-Path -LiteralPath "$Jeu\game_scarlett_master.exe")) { Stop-Tout (T 'ce fichier doit rester dans le dossier du jeu.' 'this file must stay in the game folder.') }
function Get-Voitures { @(Get-ChildItem -LiteralPath $mods -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -notin '_chargeur', '_desinstallation', '_installation' -and (Test-Path -LiteralPath "$($_.FullName)\vehicule.ini") } | Sort-Object Name) }
function Get-Nom($d) { $l = Get-Content -LiteralPath "$($d.FullName)\vehicule.ini" -Encoding UTF8 | Where-Object { $_ -match '^\s*nom\s*=\s*(.+?)\s*$' } | Select-Object -First 1; if ($l -and $l -match '=\s*(.+?)\s*$') { $Matches[1] } else { $d.Name } }
function Remove-Chargeur {
    if (Test-Path -LiteralPath $porte) { if (Test-Porte $porte) { Remove-Item -LiteralPath $porte -Force } else { Write-Ligne (T 'gardé : rpcrt4.dll vient d''un autre mod.' 'kept: rpcrt4.dll comes from another mod.') 'Yellow' } }
    Remove-Dossier $charg; Write-Ligne (T 'Retiré : le chargeur' 'Removed: the loader') 'Green'
}
Start-Droits
Write-Host ''; Write-Ligne (T 'VOITURES AJOUTÉES : DÉSINSTALLATION' 'ADDED CARS: UNINSTALL') 'White'; Write-Ligne $Jeu; Write-Host ''
$v = @(Get-Voitures); $n = $v.Count; $i = 0; $la = (Test-Path -LiteralPath $charg) -or ((Test-Path -LiteralPath $porte) -and (Test-Porte $porte))
if ($n -or $la) {
    foreach ($d in $v) { $i++; Write-Ligne ("$i = " + (T 'Désinstaller seulement : ' 'Uninstall only: ') + "$(Get-Nom $d)  (mods\$($d.Name))") 'White' }
    if ($la) { Write-Ligne ("$($n + 1) = " + (T 'Désinstaller seulement le chargeur. Les voitures restent sur le disque, mais ne sont plus dans le jeu.' 'Uninstall only the mod loader. The cars stay on the disk, but are not in the game any more.')) 'White' }
    Write-Ligne ("$($n + 2) = " + (T 'TOUT désinstaller : toutes ces voitures et le chargeur' 'Uninstall EVERYTHING: all these cars and the loader')) 'White'; Write-Ligne (T '0 = Annuler' '0 = Cancel') 'White'; Write-Host ''
    while ($true) { $r = Read-Host (T '  Votre choix' '  Your choice'); if ($r -eq $null -or $r.Trim() -eq '0') { Stop-Tout (T 'annulé. Rien n''a été changé.' 'cancelled. Nothing was changed.') }; $c = 0; if ([int]::TryParse($r.Trim(), [ref]$c) -and $c -ge 1 -and $c -le $n + 2 -and ($la -or $c -ne $n + 1)) { break }; Write-Ligne (T 'Écrivez un des numéros ci-dessus.' 'Type one of the numbers above.') 'Yellow' }
    Write-Host ''; Write-Ligne (T 'Avant de continuer : sortez les voitures ajoutées de vos garages, puis sauvegardez.' 'Before you continue: take the added cars out of your garages, then save.') 'Yellow'
    $quoi = if ($c -le $n) { Get-Nom $v[$c - 1] } elseif ($c -eq $n + 1) { T 'le chargeur' 'the mod loader' } else { T 'TOUT' 'EVERYTHING' }
    $r = Read-Host ((T "  Désinstaller {0} ? (O = oui, N = non)" "  Uninstall {0}? (Y = yes, N = no)") -f $quoi); if ($r -notmatch '^\s*(o|oui|y|yes)\s*$') { Stop-Tout (T 'annulé. Rien n''a été changé.' 'cancelled. Nothing was changed.') }
    Wait-Ferme
    if ($c -le $n) { Remove-Dossier $v[$c - 1].FullName; Write-Ligne ((T 'Retirée : ' 'Removed: ') + $quoi) 'Green' }
    if ($c -eq $n + 2) { foreach ($d in $v) { $nom = Get-Nom $d; Remove-Dossier $d.FullName; Write-Ligne ((T 'Retirée : ' 'Removed: ') + $nom) 'Green' } }
    if ($c -gt $n) { Remove-Chargeur }
} else { Write-Ligne (T 'Il n''y a plus de voiture ajoutée ni de chargeur.' 'There is no added car and no loader any more.') }

# Plus rien a retirer : les fichiers de desinstallation partent aussi. | Nothing left: the uninstall files go too.
$fin = 0
if (-not @(Get-Voitures).Count -and -not (Test-Path -LiteralPath $charg)) {
    Remove-Dossier "$mods\_installation"; Remove-Dossier "$mods\_desinstallation"; if ((Test-Path -LiteralPath $mods) -and -not @(Get-ChildItem -LiteralPath $mods -Force).Count) { Remove-Item -LiteralPath $mods -Force }
    $fin = 7      # le .bat efface alors les deux .bat | the .bat then deletes both .bat files
}
Write-Host ''; Write-Ligne (T 'TERMINÉ.' 'DONE.') 'Green'
if ($Eleve) { Read-Host (T '  Appuyez sur Entrée pour fermer' '  Press Enter to close') | Out-Null; if ($fin) { foreach ($b in 'UNINSTALL_EN.bat', 'DESINSTALLER_FR.bat') { Remove-Item -LiteralPath "$Jeu\$b" -Force -ErrorAction SilentlyContinue } } }
exit $fin