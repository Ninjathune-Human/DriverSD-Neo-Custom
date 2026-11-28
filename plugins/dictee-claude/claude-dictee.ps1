# claude-dictee.ps1
# 1er appui : clique "Dicter" dans Claude Desktop (la dictee demarre).
# 2e appui  : clique le bouton d'arret de la dictee, attend la transcription,
#             puis clique "Envoyer le message".
# Le bouton d'arret n'est pas connu par son nom : au 1er appui, le script note
# les boutons visibles ; au 2e, le bouton apparu dans la zone de saisie est
# celui de l'arret.
#   claude-dictee.ps1          -> action normale
#   claude-dictee.ps1 -Liste   -> affiche les boutons visibles (diagnostic)
# Derniere ligne de sortie : ETAT:REC (dictee en cours) ou ETAT:IDLE.
# Journal du dernier appui : %TEMP%\claude-dictee.log
param([switch]$Liste)

$NOM_DICTER  = 'Dicter'
$NOM_ENVOYER = 'Envoyer le message'
$ANNULER     = '(?i)annul|cancel|ignor|supprim|effac|fermer|close|discard'
$etatFichier = Join-Path $env:TEMP 'claude-dictee.json'
$journal     = Join-Path $env:TEMP 'claude-dictee.log'
Set-Content -Path $journal -Value (Get-Date -Format s) -Encoding UTF8
function Log($m) { Add-Content -Path $journal -Value $m -Encoding UTF8 }
function Fin($etat, $code, $msg) { if ($msg) { Log $msg; Write-Host $msg }; "ETAT:$etat"; exit $code }

Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Windows.Forms
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class W32 {
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, IntPtr pid);
  [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
  [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a, uint b, bool attach);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint x, uint y, uint d, UIntPtr e);
}
'@
[void][W32]::SetProcessDPIAware()

# Fenetre principale de Claude Desktop, mise au premier plan
$proc = Get-Process claude -ErrorAction SilentlyContinue |
  Where-Object { $_.MainWindowHandle -ne [IntPtr]::Zero } | Select-Object -First 1
if (-not $proc) { Fin 'IDLE' 1 'Fenetre Claude Desktop introuvable.' }
$h = $proc.MainWindowHandle
if ([W32]::IsIconic($h)) { [void][W32]::ShowWindow($h, 9) }
$fg  = [W32]::GetWindowThreadProcessId([W32]::GetForegroundWindow(), [IntPtr]::Zero)
$moi = [W32]::GetCurrentThreadId()
[void][W32]::AttachThreadInput($moi, $fg, $true)
[void][W32]::SetForegroundWindow($h)
[void][W32]::AttachThreadInput($moi, $fg, $false)

$A = [System.Windows.Automation.AutomationElement]
$racine = $A::FromHandle($h)
$cond = New-Object System.Windows.Automation.PropertyCondition($A::ControlTypeProperty, [System.Windows.Automation.ControlType]::Button)

function Boutons {
  @($racine.FindAll([System.Windows.Automation.TreeScope]::Descendants, $cond) |
    Where-Object { $_.Current.Name -and -not $_.Current.BoundingRectangle.IsEmpty })
}
function Nomme($liste, $nom) { $liste | Where-Object { $_.Current.Name -eq $nom } | Select-Object -First 1 }
function Cliquer($el) {
  $avant = [System.Windows.Forms.Cursor]::Position
  $r = $el.Current.BoundingRectangle
  [void][W32]::SetCursorPos([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2))
  [W32]::mouse_event(0x2, 0, 0, 0, [UIntPtr]::Zero)
  [W32]::mouse_event(0x4, 0, 0, 0, [UIntPtr]::Zero)
  Start-Sleep -Milliseconds 50
  [void][W32]::SetCursorPos($avant.X, $avant.Y)
}

# L'arbre d'accessibilite de Chromium peut mettre un instant a se remplir
$boutons = @(); $dicter = $null
for ($i = 0; $i -lt 10; $i++) {
  if ($i) { Start-Sleep -Milliseconds 200 }
  $boutons = Boutons
  $dicter = Nomme $boutons $NOM_DICTER
  if ($dicter -or ($boutons.Count -gt 0 -and $i -ge 2)) { break }
}

if ($Liste) {
  Write-Host "Boutons trouves : $($boutons.Count)"
  $boutons | Sort-Object { $_.Current.BoundingRectangle.Y } -Descending | Select-Object -First 20 |
    ForEach-Object { '{0,6} {1,6}  {2}' -f [int]$_.Current.BoundingRectangle.X, [int]$_.Current.BoundingRectangle.Y, $_.Current.Name }
  exit 0
}

if ($dicter) {
  # ---- 1er appui : demarrer la dictee ----
  $r = $dicter.Current.BoundingRectangle
  @{ noms = @($boutons | ForEach-Object { $_.Current.Name }); y = [int]$r.Y } |
    ConvertTo-Json | Set-Content -Path $etatFichier -Encoding UTF8
  Cliquer $dicter
  Log 'Clic sur Dicter.'
  for ($i = 0; $i -lt 15; $i++) {
    Start-Sleep -Milliseconds 200
    if (-not (Nomme (Boutons) $NOM_DICTER)) { Fin 'REC' 0 'Dictee demarree.' }
  }
  Fin 'REC' 0 'Clic fait, mais "Dicter" est reste visible.'
}

# ---- 2e appui : arreter, attendre la transcription, envoyer ----
if (-not (Test-Path $etatFichier)) {
  Log ($boutons | ForEach-Object { $_.Current.Name } | Out-String)
  Fin 'IDLE' 4 'Pas d''etat du 1er appui : la dictee a-t-elle ete lancee depuis la touche ?'
}
$base = Get-Content $etatFichier -Raw -Encoding UTF8 | ConvertFrom-Json
$candidats = @($boutons | Where-Object {
  ($base.noms -notcontains $_.Current.Name) -and
  [math]::Abs($_.Current.BoundingRectangle.Y - $base.y) -lt 250
})
Log ('Boutons apparus : ' + (($candidats | ForEach-Object { $_.Current.Name }) -join ' | '))
if ($candidats.Count -gt 1) { $candidats = @($candidats | Where-Object { $_.Current.Name -notmatch $ANNULER }) }
if ($candidats.Count -ne 1) {
  Log ($boutons | ForEach-Object { '{0,6} {1,6}  {2}' -f [int]$_.Current.BoundingRectangle.X, [int]$_.Current.BoundingRectangle.Y, $_.Current.Name } | Out-String)
  Fin 'REC' 5 "Bouton d'arret non identifie ($($candidats.Count) candidats)."
}
Cliquer $candidats[0]
Log "Clic sur : $($candidats[0].Current.Name)"

# Transcription terminee quand "Dicter" revient et que l'envoi est actif
for ($i = 0; $i -lt 150; $i++) {
  Start-Sleep -Milliseconds 200
  $b = Boutons
  $envoyer = Nomme $b $NOM_ENVOYER
  if ((Nomme $b $NOM_DICTER) -and $envoyer -and $envoyer.Current.IsEnabled) {
    Start-Sleep -Milliseconds 400
    $envoyer = Nomme (Boutons) $NOM_ENVOYER
    if ($envoyer -and $envoyer.Current.IsEnabled) {
      Cliquer $envoyer
      Remove-Item $etatFichier -ErrorAction SilentlyContinue
      Fin 'IDLE' 0 'Message envoye.'
    }
  }
}
if (Nomme (Boutons) $NOM_DICTER) {
  Remove-Item $etatFichier -ErrorAction SilentlyContinue
  Fin 'IDLE' 6 'Dictee arretee, mais rien a envoyer (zone de saisie vide).'
}
Fin 'REC' 7 'La dictee ne s''est pas arretee dans les 30 s.'
