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
  $tipos = @{}
  foreach ($el in $all) {
    $ct = $el.Current.ControlType.ProgrammaticName -replace 'ControlType\.', ''
    $n = $el.Current.Name
    if (-not $tipos.ContainsKey($ct)) { $tipos[$ct] = 0 }
    $tipos[$ct] = $tipos[$ct] + 1
    if ($ct -ne 'Text' -and $ct -ne 'Pane' -and $ct -ne 'Custom') {
      if ([string]::IsNullOrWhiteSpace($n)) { $lines.Add("SIN NOMBRE: $ct"); $problems++ }
      else { $lines.Add("OK $ct : $n") }
    }
  }
  $lines.Add("Tipos: " + (($tipos.GetEnumerator() | Sort-Object Name | ForEach-Object { "$($_.Key)=$($_.Value)" }) -join ", "))

  $esperados = @{
    'Tree' = 'lista de carpetas'; 'List' = 'lista de mensajes'; 'DataGrid' = 'lista de mensajes';
    'Table' = 'lista de mensajes'; 'Edit' = 'cuerpo del mensaje'; 'Document' = 'cuerpo del mensaje'
  }
  $hallados = @{}
  foreach ($el in $all) {
    $ct = $el.Current.ControlType.ProgrammaticName -replace 'ControlType\.', ''
    $hallados[$ct] = $true
  }
  $faltan = @()
  if (-not ($hallados.ContainsKey('Tree'))) { $faltan += 'lista de carpetas (Tree)' }
  if (-not ($hallados.ContainsKey('List') -or $hallados.ContainsKey('DataGrid') -or $hallados.ContainsKey('Table'))) { $faltan += 'lista de mensajes (List)' }
  if (-not ($hallados.ContainsKey('Edit') -or $hallados.ContainsKey('Document'))) { $faltan += 'cuerpo del mensaje (Edit)' }
  if (-not ($hallados.ContainsKey('Button'))) { $faltan += 'botones (Button)' }
  foreach ($f in $faltan) { $lines.Add("FALTA $f"); $problems++ }
}

Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
$lines | Out-File -FilePath $Out -Encoding utf8
$lines | Write-Output
if ($problems -gt 0) { Write-Output "PROBLEMAS DE ACCESIBILIDAD: $problems"; exit 1 }
Write-Output "Sin problemas de accesibilidad."
exit 0
