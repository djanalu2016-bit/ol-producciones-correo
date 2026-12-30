param(
  [Parameter(Mandatory=$true)][string]$Exe,
  [string]$Out = "a11y.txt",
  [int]$WaitSeconds = 8
)
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type -AssemblyName System.Windows.Forms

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


function BuscarPorId {
  param($Elementos, [string]$Id, [string]$NombreParcial)
  foreach ($el in $Elementos) { if ($el.Current.AutomationId -eq $Id) { return $el } }
  if ($NombreParcial) {
    foreach ($el in $Elementos) {
      if ($el.Current.ControlType.ProgrammaticName -like '*Edit' -and $el.Current.Name -like "*$NombreParcial*") { return $el }
    }
  }
  return $null
}

function RevisarCuentas {
  # Sin cuentas guardadas la app abre sola el dialogo de cuentas al arrancar,
  # que es exactamente lo que ve alguien en una maquina recien instalada.
  $proc = Start-Process -FilePath $Exe -PassThru
  Start-Sleep -Seconds $WaitSeconds

  $lineas = New-Object System.Collections.Generic.List[string]
  $problemas = 0
  $root = [System.Windows.Automation.AutomationElement]::RootElement
  $cond = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $proc.Id)
  $ventanas = $null
  for ($i = 0; $i -lt 20; $i++) {
    Start-Sleep -Milliseconds 500
    $ventanas = $root.FindAll([System.Windows.Automation.TreeScope]::Children, $cond)
    if ($ventanas -and $ventanas.Count -gt 0) { break }
  }

  # El cuadro de cuentas puede colgar de la ventana principal o de la raiz,
  # asi que se busca en todo el arbol del proceso.
  $dlg = $null
  if ($ventanas) {
    foreach ($w in $ventanas) {
      if ($w.Current.Name -like 'Cuentas de correo*') { $dlg = $w; break }
      $dentro = $w.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
      foreach ($el in $dentro) {
        if ($el.Current.Name -like 'Cuentas de correo*' -and $el.Current.ControlType.ProgrammaticName -like '*Window') { $dlg = $el; break }
      }
      if ($dlg) { break }
    }
  }
  if (-not $dlg) {
    $lineas.Add("FALLO [dialogo de cuentas] no se encontro la ventana de cuentas")
    foreach ($w in $ventanas) {
      $lineas.Add("  ventana del proceso: '$($w.Current.Name)'")
      $dentro = $w.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
      $vistos = @{}
      foreach ($el in $dentro) {
        $n = $el.Current.Name
        if ($n -and -not $vistos.ContainsKey($n)) { $vistos[$n] = $true; $lineas.Add("    elemento: '$n'") }
      }
    }
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    return @{ lineas = $lineas; problemas = 1 }
  }

  $lineas.Add("== dialogo de cuentas : 1 ventana(s) de la app")
  $lineas.Add("Ventana principal: '$($dlg.Current.Name)'")
  $all = $dlg.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
  $lineas.Add("Elementos encontrados: $($all.Count)")
  foreach ($el in $all) {
    $ct = $el.Current.ControlType.ProgrammaticName -replace 'ControlType\.', ''
    $lineas.Add("  $ct : '$($el.Current.Name)'")
  }

  # la ayuda de Gmail tiene que ser texto que el lector alcanza
  $ayuda = $false
  foreach ($el in $all) { if ($el.Current.Name -like '*contraseña de aplicación*') { $ayuda = $true } }
  if ($ayuda) { $lineas.Add("OK la ayuda de Gmail aparece como texto alcanzable") }
  else { $lineas.Add("FALTA la ayuda de Gmail como texto alcanzable"); $problemas++ }

  # escribir la direccion y comprobar que el usuario llega completo
  $correo = BuscarPorId -Elementos $all -Id '3103' -NombreParcial 'Correo'
  $usuario = BuscarPorId -Elementos $all -Id '3111' -NombreParcial 'Usuario'
  if (-not $correo) { $lineas.Add("FALLO no se encontro el campo Correo"); $problemas++ }
  elseif (-not $usuario) { $lineas.Add("FALLO no se encontro el campo Usuario"); $problemas++ }
  else {
    $vp = $correo.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern)
    $vp.SetValue('contacto@olproducciones.com')
    Start-Sleep -Milliseconds 1200
    $u = $usuario.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value
    if ($u -eq 'contacto@olproducciones.com') { $lineas.Add("OK el usuario queda completo: '$u'") }
    else { $lineas.Add("FALLO el usuario quedo incompleto: '$u'"); $problemas++ }
    $entrada = BuscarPorId -Elementos $all -Id '3104' -NombreParcial $null
    if ($entrada) {
      $h = $entrada.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value
      if ($h -eq 'mail.olproducciones.com') { $lineas.Add("OK el servidor de entrada se lleno solo: '$h'") }
      else { $lineas.Add("FALLO el servidor de entrada quedo en '$h'"); $problemas++ }
    }
  }

  # el resultado de la prueba tiene que quedar como texto que el lector alcanza
  $all2 = $dlg.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
  $estadoOk = $false
  foreach ($el in $all2) {
    if ($el.Current.Name -like '*Servidores completados*') { $estadoOk = $true; $lineas.Add("Estado del dialogo: '$($el.Current.Name)'") }
  }
  if ($estadoOk) { $lineas.Add("OK el estado cambia y queda como texto alcanzable") }
  else { $lineas.Add("FALLO el estado no cambio al escribir la direccion"); $problemas++ }

  # El boton para entrar con Google tiene que existir, tener nombre y alcanzarse.
  $google = $false
  foreach ($el in $all2) {
    if ($el.Current.ControlType.ProgrammaticName -like '*Button' -and $el.Current.Name -like '*Google*') {
      $google = $true
      $lineas.Add("OK el boton de entrar con Google existe y tiene nombre: '$($el.Current.Name)'")
    }
  }
  if (-not $google) { $lineas.Add("FALTA el boton de entrar con Google"); $problemas++ }

  Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
  return @{ lineas = $lineas; problemas = $problemas }
}



function LeerPanelLectura {
  # El panel de lectura es un control de solo lectura: Windows lo expone como
  # Document o como Edit segun la version, asi que se prueban los dos y se lee
  # con TextPattern, que es lo que usa el lector de pantalla.
  param($Ventana)
  if (-not $Ventana) { return "" }
  $els = $Ventana.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
  foreach ($el in $els) {
    $ct = $el.Current.ControlType.ProgrammaticName
    $n = $el.Current.Name
    if ($n -like '*Lectura del mensaje*' -and ($ct -like '*Document*' -or $ct -like '*Edit*')) {
      try {
        $tp = $el.GetCurrentPattern([System.Windows.Automation.TextPattern]::Pattern)
        return $tp.DocumentRange.GetText(-1)
      } catch { }
      try {
        return $el.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value
      } catch { }
    }
  }
  return ""
}

function VentanasDelProceso {
  # Busca todas las ventanas del proceso, cuelguen de donde cuelguen.
  param($Raiz, $Cond)
  $todas = $Raiz.FindAll([System.Windows.Automation.TreeScope]::Descendants, $Cond)
  $ventanas = @()
  foreach ($el in $todas) {
    if ($el.Current.ControlType.ProgrammaticName -like '*Window*') { $ventanas += $el }
  }
  return $ventanas
}

function TextoDeVentana {
  # Lee el texto visible de una ventana (el cuerpo del mensaje).
  param($Ventana)
  if (-not $Ventana) { return "" }
  $els = $Ventana.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
  foreach ($el in $els) {
    $ct = $el.Current.ControlType.ProgrammaticName
    if ($ct -like '*Document*' -or $ct -like '*Edit') {
      try { return $el.GetCurrentPattern([System.Windows.Automation.TextPattern]::Pattern).DocumentRange.GetText(-1) } catch { }
      try { return $el.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value } catch { }
    }
  }
  return ""
}

function RevisarApertura {
  # Ventana principal en modo demostracion: barra de botones, carpetas en
  # espanol, y el mensaje se abre SOLO cuando se pide con Enter.
  $proc = Start-Process -FilePath $Exe -ArgumentList @("--demo-ui") -PassThru
  Start-Sleep -Seconds $WaitSeconds

  $lineas = New-Object System.Collections.Generic.List[string]
  $problemas = 0
  $root = [System.Windows.Automation.AutomationElement]::RootElement
  $cond = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $proc.Id)
  $win = $null
  for ($i = 0; $i -lt 20; $i++) {
    Start-Sleep -Milliseconds 500
    $ventanas = VentanasDelProceso -Raiz $root -Cond $cond
    if ($ventanas.Count -gt 0) { $win = $ventanas[0]; break }
  }
  if (-not $win) {
    $lineas.Add("FALLO [apertura] no se encontro la ventana")
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    return @{ lineas = $lineas; problemas = 1 }
  }

  $lineas.Add("== apertura de mensajes y barra de botones")

  $todos = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
  $nombres = @{}
  foreach ($el in $todos) { $n = $el.Current.Name; if ($n) { $nombres[$n] = $true } }

  foreach ($b in @('Abrir', 'Nuevo', 'Responder', 'Reenviar', 'Eliminar', 'Actualizar')) {
    if ($nombres.ContainsKey($b)) { $lineas.Add("OK el boton '$b' existe y tiene nombre") }
    else { $lineas.Add("FALTA el boton '$b' de la barra"); $problemas++ }
  }

  $bandeja = $false
  foreach ($n in $nombres.Keys) { if ($n -like 'Bandeja de entrada*') { $bandeja = $true } }
  if ($bandeja) { $lineas.Add("OK la carpeta de entrada se muestra en espanol") }
  else { $lineas.Add("FALLO la carpeta de entrada no aparece como 'Bandeja de entrada'"); $problemas++ }

  # No tiene que existir panel de lectura en la ventana principal.
  $panel = LeerPanelLectura -Ventana $win
  if ($panel) {
    $lineas.Add("FALLO la ventana principal todavia tiene un panel de lectura con texto")
    $problemas++
  } else {
    $lineas.Add("OK la ventana principal no tiene panel de lectura")
  }

  $items = @()
  foreach ($el in $todos) {
    if ($el.Current.ControlType.ProgrammaticName -like '*DataItem') { $items += $el }
  }
  if ($items.Count -lt 2) {
    $lineas.Add("FALLO la lista no tiene mensajes para probar")
    $problemas++
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    return @{ lineas = $lineas; problemas = $problemas }
  }

  # Moverse por la lista no abre ni lee nada.
  $objetivo = $items[$items.Count - 1]
  try {
    $objetivo.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select()
    Start-Sleep -Milliseconds 1500
    $hayMensaje = $false
    foreach ($v in (VentanasDelProceso -Raiz $root -Cond $cond)) {
      if ($v.Current.Name -like 'Mensaje*') { $hayMensaje = $true }
    }
    $panelDespues = LeerPanelLectura -Ventana $win
    if (-not $hayMensaje -and -not $panelDespues) {
      $lineas.Add("OK moverse por la lista no abre el mensaje ni lee el cuerpo")
    } else {
      $lineas.Add("FALLO al moverse por la lista se abrio o se leyo el mensaje solo")
      $problemas++
    }
  } catch {
    $lineas.Add("FALLO no se pudo mover por la lista: $($_.Exception.Message)")
    $problemas++
  }

  # El boton Abrir abre el mensaje en su propia ventana (lo mismo que Enter).
  try {
    $abrir = $null
    foreach ($el in $todos) {
      if ($el.Current.Name -eq 'Abrir' -and $el.Current.ControlType.ProgrammaticName -like '*Button') { $abrir = $el; break }
    }
    if (-not $abrir) { throw "no se encontro el boton Abrir" }
    $abrir.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 2500
    $texto = ""
    $titulo = ""
    foreach ($v in (VentanasDelProceso -Raiz $root -Cond $cond)) {
      if ($v.Current.Name -like 'Mensaje*') { $titulo = $v.Current.Name; $texto = TextoDeVentana -Ventana $v }
    }
    if ($titulo -and $texto -match 'De:') {
      $lineas.Add("OK el boton Abrir abre el mensaje en su propia ventana: '$titulo'")
      $corto = $texto.Substring(0, [Math]::Min(90, $texto.Length)) -replace "`r`n", ' / '
      $lineas.Add("  lectura: '$corto'")
      [System.Windows.Forms.SendKeys]::SendWait("{ESC}")
      Start-Sleep -Milliseconds 800
      $quedan = 0
      foreach ($v in (VentanasDelProceso -Raiz $root -Cond $cond)) { if ($v.Current.Name -like 'Mensaje*') { $quedan++ } }
      if ($quedan -eq 0) { $lineas.Add("OK Escape cierra la ventana del mensaje") }
      else { $lineas.Add("AVISO la ventana del mensaje sigue abierta despues de Escape") }
    } else {
      $lineas.Add("FALLO el boton Abrir no abrio la ventana del mensaje")
      $problemas++
    }
  } catch {
    $lineas.Add("FALLO no se pudo probar el boton Abrir: $($_.Exception.Message)")
    $problemas++
  }

  Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
  return @{ lineas = $lineas; problemas = $problemas }
}

$lineas = New-Object System.Collections.Generic.List[string]
$problemas = 0

$principal = RevisarProceso -Argumentos "--demo-ui" -Etiqueta "ventana principal" `
  -NombresEsperados @('Carpetas', 'Mensajes') -TextosEsperados @()
foreach ($l in $principal.lineas) { $lineas.Add($l) }
$problemas += $principal.problemas

$dialogo = RevisarProceso -Argumentos "--demo-ui --update-dialog-test" -Etiqueta "dialogo de actualizacion" `
  -NombresEsperados @('Instalar ahora', 'Más tarde') -TextosEsperados @('Versión nueva', 'Instalar ahora')
foreach ($l in $dialogo.lineas) { $lineas.Add($l) }
$problemas += $dialogo.problemas

$vista = RevisarApertura
foreach ($l in $vista.lineas) { $lineas.Add($l) }
$problemas += $vista.problemas

$cuentas = RevisarCuentas
foreach ($l in $cuentas.lineas) { $lineas.Add($l) }
$problemas += $cuentas.problemas

$lineas | Out-File -FilePath $Out -Encoding utf8
$lineas | Write-Output
if ($problemas -gt 0) { Write-Output "PROBLEMAS DE ACCESIBILIDAD: $problemas"; exit 1 }
Write-Output "Sin problemas de accesibilidad."
exit 0
