param(
  [Parameter(Mandatory=$true)][string]$Exe,
  [string]$Out = "a11y.txt",
  [int]$WaitSeconds = 8
)
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

function RevisarProceso {
  param([string]$Argumentos, [string]$Etiqueta, [string[]]$NombresEsperados, [string[]]$TextosEsperados)

  $proc = Start-Process -FilePath $Exe -ArgumentList @($Argumentos.Split(' ')) -PassThru
  Start-Sleep -Seconds $WaitSeconds

  $lineas = New-Object System.Collections.Generic.List[string]
  $problemas = 0
  $nombres = @{}
  $root = [System.Windows.Automation.AutomationElement]::RootElement
  $cond = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $proc.Id)
  $ventanas = $null
  for ($i = 0; $i -lt 20; $i++) {
    Start-Sleep -Milliseconds 500
    $ventanas = $root.FindAll([System.Windows.Automation.TreeScope]::Children, $cond)
    if ($ventanas -and $ventanas.Count -gt 0) { break }
  }

  if (-not $ventanas -or $ventanas.Count -eq 0) {
    $lineas.Add("FALLO [$Etiqueta] no se encontro ninguna ventana")
    $problemas++
  } else {
    $lineas.Add("== $Etiqueta : $($ventanas.Count) ventana(s) de la app")
    foreach ($win in $ventanas) {
      $nombre = $win.Current.Name
      $lineas.Add("Ventana principal: '$nombre'")
      if ([string]::IsNullOrWhiteSpace($nombre)) { $lineas.Add("FALLO ventana sin nombre en $Etiqueta"); $problemas++ }
      $all = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
      $lineas.Add("Elementos encontrados: $($all.Count)")
      foreach ($el in $all) {
        $ct = $el.Current.ControlType.ProgrammaticName -replace 'ControlType\.', ''
        $n = $el.Current.Name
        $lineas.Add("  $ct : '$n'")
        if (-not [string]::IsNullOrWhiteSpace($n)) { $nombres[$n] = $true }
      }
    }
    foreach ($esperado in $NombresEsperados) {
      if (-not $nombres.ContainsKey($esperado)) {
        $lineas.Add("FALTA el control con nombre '$esperado' en $Etiqueta")
        $problemas++
      } else {
        $lineas.Add("OK el control '$esperado' existe y tiene nombre")
      }
    }
    foreach ($texto in $TextosEsperados) {
      $encontrado = $false
      foreach ($n in $nombres.Keys) { if ($n -like "*$texto*") { $encontrado = $true; break } }
      if (-not $encontrado) {
        $lineas.Add("FALTA un texto que contenga '$texto' en $Etiqueta")
        $problemas++
      } else {
        $lineas.Add("OK hay un texto que menciona '$texto'")
      }
    }
  }

  Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
  return @{ lineas = $lineas; problemas = $problemas }
}

$lineas = New-Object System.Collections.Generic.List[string]
$problemas = 0

$principal = RevisarProceso -Argumentos "--demo-ui" -Etiqueta "ventana principal" `
  -NombresEsperados @('Carpetas', 'Mensajes', 'Lectura del mensaje:') -TextosEsperados @()
foreach ($l in $principal.lineas) { $lineas.Add($l) }
$problemas += $principal.problemas

$dialogo = RevisarProceso -Argumentos "--demo-ui --update-dialog-test" -Etiqueta "dialogo de actualizacion" `
  -NombresEsperados @('Instalar ahora', 'Más tarde') -TextosEsperados @('Versión nueva', 'Instalar ahora')
foreach ($l in $dialogo.lineas) { $lineas.Add($l) }
$problemas += $dialogo.problemas

$lineas | Out-File -FilePath $Out -Encoding utf8
$lineas | Write-Output
if ($problemas -gt 0) { Write-Output "PROBLEMAS DE ACCESIBILIDAD: $problemas"; exit 1 }
Write-Output "Sin problemas de accesibilidad."
exit 0
