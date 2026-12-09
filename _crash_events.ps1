$ErrorActionPreference = 'SilentlyContinue'
$since = (Get-Date).AddDays(-1)
Get-WinEvent -FilterHashtable @{LogName='Application'; StartTime=$since} -MaxEvents 40 |
  Where-Object { $_.ProviderName -match 'Application Error|Windows Error Reporting|Application Hang' } |
  ForEach-Object {
    $m = ($_.Message -replace "`r?`n", ' | ')
    if ($m.Length -gt 260) { $m = $m.Substring(0, 260) }
    "$($_.TimeCreated) [$($_.Id)] $m"
  }
