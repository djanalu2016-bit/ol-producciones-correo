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

function RevisarVistaPrevia {
  # Ventana principal en modo demostracion: barra de botones, carpetas en
  # espanol y vista previa al moverse por la lista.
  $proc = Start-Process -FilePath $Exe -ArgumentList @("--demo-ui") -PassThru
  Start-Sleep -Seconds $WaitSeconds

  $lineas = New-Object System.Collections.Generic.List[string]
  $problemas = 0
  $root = [System.Windows.Automation.AutomationElement]::RootElement
  $cond = New-Object System.Windows.Automation.PropertyCondition([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $proc.Id)
  $win = $null
  for ($i = 0; $i -lt 20; $i++) {
    Start-Sleep -Milliseconds 500
    $ventanas = $root.FindAll([System.Windows.Automation.TreeScope]::Children, $cond)
    if ($ventanas -and $ventanas.Count -gt 0) { $win = $ventanas[0]; break }
  }
  if (-not $win) {
    $lineas.Add("FALLO [vista previa] no se encontro la ventana")
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    return @{ lineas = $lineas; problemas = 1 }
  }

  $lineas.Add("== vista previa y barra de botones")

  $todos = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
  $nombres = @{}
  foreach ($el in $todos) { $n = $el.Current.Name; if ($n) { $nombres[$n] = $true } }

  foreach ($b in @('Nuevo', 'Responder', 'Reenviar', 'Eliminar', 'Actualizar')) {
    if ($nombres.ContainsKey($b)) { $lineas.Add("OK el boton '$b' existe y tiene nombre") }
    else { $lineas.Add("FALTA el boton '$b' de la barra"); $problemas++ }
  }

  $bandeja = $false
  foreach ($n in $nombres.Keys) { if ($n -like 'Bandeja de entrada*') { $bandeja = $true } }
  if ($bandeja) { $lineas.Add("OK la carpeta de entrada se muestra en espanol") }
  else { $lineas.Add("FALLO la carpeta de entrada no aparece como 'Bandeja de entrada'"); $problemas++ }

  # panel de lectura antes de moverse
  $antes = LeerPanelLectura -Ventana $win
  if (-not $antes) {
    $lineas.Add("FALLO no se encontro el panel de lectura o esta vacio")
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    return @{ lineas = $lineas; problemas = ($problemas + 1) }
  }

  # moverse a otro mensaje de la lista (equivale a bajar con la flecha)
  $items = @()
  foreach ($el in $todos) {
    if ($el.Current.ControlType.ProgrammaticName -like '*DataItem') { $items += $el }
  }
  if ($items.Count -lt 2) {
    $lineas.Add("FALLO la lista no tiene mensajes para probar la vista previa")
    $problemas++
  } else {
    $objetivo = $items[$items.Count - 1]
    $objetivo.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select()
    Start-Sleep -Milliseconds 2500
    $despues = LeerPanelLectura -Ventana $win
    if ($despues -and $despues -ne $antes) {
      $lineas.Add("OK al moverse por la lista cambia el panel de lectura sin abrir el mensaje")
      $corto = $despues.Substring(0, [Math]::Min(90, $despues.Length)) -replace "`r`n", ' / '
      $lineas.Add("  lectura: '$corto'")
    } else {
      $lineas.Add("FALLO el panel de lectura no cambio al moverse por la lista")
      $problemas++
    }

    # y el mensaje no leido tiene que seguir sin leer
    $estado = ""
    foreach ($el in $objetivo.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)) {
      $n = $el.Current.Name
      if ($n -like '*Sin leer*' -or $n -like '*Le*do*') { $estado = $n }
    }
    if ($estado -like '*Sin leer*') {
      $lineas.Add("OK moverse por la lista no marca el mensaje como leido")
    } elseif ($estado) {
      $lineas.Add("AVISO el mensaje quedo como '$estado' solo con mirarlo")
    } else {
      $lineas.Add("AVISO no se pudo leer el estado del mensaje seleccionado")
    }
  }

  # F6 y Tab: informativo, depende de que Windows le de el foco a la ventana
  try {
    $arbol = $null
    foreach ($el in $todos) {
      if ($el.Current.ControlType.ProgrammaticName -like '*Tree') { $arbol = $el; break }
    }
    if ($arbol) {
      $arbol.SetFocus()
      Start-Sleep -Milliseconds 400
      [System.Windows.Forms.SendKeys]::SendWait("{F6}")
      Start-Sleep -Milliseconds 800
      $foco = [System.Windows.Automation.AutomationElement]::FocusedElement
      $tipo = $foco.Current.ControlType.ProgrammaticName -replace 'ControlType\.', ''
      $lineas.Add("AVISO despues de F6 el foco esta en: $tipo '$($foco.Current.Name)'")
    }
  } catch {
    $lineas.Add("AVISO no se pudo probar F6: $($_.Exception.Message)")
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

$vista = RevisarVistaPrevia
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
