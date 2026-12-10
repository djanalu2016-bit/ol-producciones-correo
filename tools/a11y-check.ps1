param(
  [Parameter(Mandatory=$true)][string]$Exe,
  [string]$Out = "a11y.txt",
  [int]$WaitSeconds = 8
)
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$proc = Start-Process -FilePath $Exe -ArgumentList @("--demo-ui") -PassThru
Start-Sleep -Seconds $WaitSeconds

$lines = New-Object System.Collections.Generic.List[string]
$problems = 0
$root = [System.Windows.Automation.AutomationElement]::RootElement
$cond = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $proc.Id)
$win = $null
for ($i = 0; $i -lt 20 -and $win -eq $null; $i++) {
  Start-Sleep -Milliseconds 500
  $win = $root.FindFirst([System.Windows.Automation.TreeScope]::Children, $cond)
}

if ($win -eq $null) {
  $lines.Add("FALLO no se encontro la ventana principal")
  $problems++
} else {
  $name = $win.Current.Name
  $lines.Add("Ventana principal: '$name'")
  if ([string]::IsNullOrWhiteSpace($name)) { $lines.Add("FALLO la ventana no tiene nombre"); $problems++ }

  $all = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
  $lines.Add("Elementos encontrados: $($all.Count)")
  $nombres = @{}
  $sinNombre = 0
  foreach ($el in $all) {
    $ct = $el.Current.ControlType.ProgrammaticName -replace 'ControlType\.', ''
    $n = $el.Current.Name
    $lines.Add("  $ct : '$n'")
    if (-not [string]::IsNullOrWhiteSpace($n)) { $nombres[$n] = $true }
    if ($ct -eq 'Pane' -and [string]::IsNullOrWhiteSpace($n)) { $sinNombre++ }
  }
  foreach ($esperado in @('Carpetas', 'Mensajes')) {
    if (-not $nombres.ContainsKey($esperado)) {
      $lines.Add("FALTA el control con nombre '$esperado'")
      $problems++
    } else {
      $lines.Add("OK el control '$esperado' existe y tiene nombre")
    }
  }
  $lines.Add("Paneles sin nombre: $sinNombre")
}

Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
$lines | Out-File -FilePath $Out -Encoding utf8
$lines | Write-Output
if ($problems -gt 0) { Write-Output "PROBLEMAS DE ACCESIBILIDAD: $problems"; exit 1 }
Write-Output "Sin problemas de accesibilidad."
exit 0
